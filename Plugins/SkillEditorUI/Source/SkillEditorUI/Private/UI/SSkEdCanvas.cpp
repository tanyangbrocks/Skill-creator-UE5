#include "UI/SSkEdCanvas.h"

#include "Brushes/SlateRoundedBoxBrush.h"
#include "Fonts/FontMeasure.h"
#include "InputCoreTypes.h"
#include "Rendering/SlateRenderer.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Styling/SlateBrush.h"

#include "Model/SkEdStyle.h"

namespace
{
	constexpr float BackgroundAlpha = 1.f;

	FVector2f ToF(SkEd::Vec2 V) { return FVector2f(V.X, V.Y); }
}

FLinearColor SSkEdCanvas::ColorOf(uint32 Rgb, float Alpha)
{
	// 樣式表是 sRGB 的 0xRRGGBB；FLinearColor 需要線性空間，所以走 FColor → FLinearColor（會做 sRGB 轉換）
	return FLinearColor::FromSRGBColor(FColor((Rgb >> 16) & 0xFF, (Rgb >> 8) & 0xFF, Rgb & 0xFF, 255)).CopyWithNewOpacity(Alpha);
}

void SSkEdCanvas::Construct(const FArguments& InArgs)
{
	NodeBrush = FSlateRoundedBoxBrush(ColorOf(SkEd::Style::NodeFillBottom), 14.f, ColorOf(SkEd::Style::Gold), 2.f);
	NodeSelectedBrush = FSlateRoundedBoxBrush(ColorOf(SkEd::Style::NodeFillTop), 14.f, FLinearColor::White, 3.f);
	SetGraph(SkEd::MakeStarterGraph());
}

void SSkEdCanvas::SetGraph(const SkEd::Graph& InGraph)
{
	Graph = SkEd::CloneGraph(InGraph);
	Camera = SkEd::ResetCamera();
	SelectedNode = 0;
	Drag = EDrag::None;
	Invalidate(EInvalidateWidgetReason::Paint);
}

FVector2D SSkEdCanvas::ComputeDesiredSize(float) const
{
	return FVector2D(1280.0, 720.0);
}

SkEd::Vec2 SSkEdCanvas::CursorInView(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) const
{
	const FVector2D Local = MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition());
	return { static_cast<float>(Local.X), static_cast<float>(Local.Y) };
}

int32 SSkEdCanvas::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const FSlateBrush* White = FCoreStyle::Get().GetBrush("WhiteBrush");
	const bool bEnabled = ShouldBeEnabled(bParentEnabled);
	const ESlateDrawEffect Effect = bEnabled ? ESlateDrawEffect::None : ESlateDrawEffect::DisabledEffect;

	// 背景
	FSlateDrawElement::MakeBox(OutDrawElements, LayerId, AllottedGeometry.ToPaintGeometry(), White, Effect, FLinearColor(0.03f, 0.05f, 0.14f, BackgroundAlpha));
	++LayerId;

	// 連線（畫在節點下面）
	for (const SkEd::LinkGeom& Link : SkEd::AllLinks(Graph))
	{
		TArray<FVector2f> Points;
		for (const SkEd::Vec2& P : Link.Points)
		{
			Points.Add(ToF(SkEd::WorldToView(Camera, P)));
		}
		const uint32 Rgb = Link.Kind == SkEd::ELinkKind::Main ? SkEd::Style::LinkMain
			: Link.Kind == SkEd::ELinkKind::Gate ? SkEd::Style::LinkGate : SkEd::Style::LinkDetail;
		FSlateDrawElement::MakeLines(OutDrawElements, LayerId, AllottedGeometry.ToPaintGeometry(), Points, Effect, ColorOf(Rgb), true, 3.f * Camera.Zoom);
	}
	++LayerId;

	// 節點
	const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Regular", FMath::Max(8, FMath::RoundToInt(14.f * Camera.Zoom)));
	const TSharedRef<FSlateFontMeasure> Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
	for (const SkEd::Node& N : Graph.Nodes)
	{
		const SkEd::Vec2 TopLeft = SkEd::WorldToView(Camera, { N.X, N.Y });
		const FVector2D Size(N.W * Camera.Zoom, N.H * Camera.Zoom);
		const bool bSelected = N.Id == SelectedNode;
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId,
			AllottedGeometry.ToPaintGeometry(Size, FSlateLayoutTransform(FVector2D(TopLeft.X, TopLeft.Y))),
			bSelected ? static_cast<const FSlateBrush*>(&NodeSelectedBrush) : static_cast<const FSlateBrush*>(&NodeBrush), Effect, FLinearColor::White);

		const FString Title = UTF8_TO_TCHAR(SkEd::NodeTitle(N).c_str());
		const FVector2D TextSize = Measure->Measure(Title, Font);
		const FVector2D TextPos(TopLeft.X + (Size.X - TextSize.X) * 0.5, TopLeft.Y + 8.0 * Camera.Zoom);
		FSlateDrawElement::MakeText(OutDrawElements, LayerId + 1,
			AllottedGeometry.ToPaintGeometry(TextSize, FSlateLayoutTransform(TextPos)),
			Title, Font, Effect, ColorOf(SkEd::Style::GoldLight));
	}
	LayerId += 2;

	return LayerId;
}

FReply SSkEdCanvas::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton)
	{
		return FReply::Unhandled();
	}
	const SkEd::Vec2 Cursor = CursorInView(MyGeometry, MouseEvent);
	const SkEd::Vec2 World = SkEd::ViewToWorld(Camera, Cursor);
	const int32 Hit = SkEd::HitTestNode(Graph, World);
	DragStartCursor = Cursor;
	bDragMoved = false;
	if (Hit != 0)
	{
		SelectedNode = Hit;
		const SkEd::Node* N = Graph.FindNode(Hit);
		Drag = EDrag::Node;
		DragNodeOffset = { World.X - N->X, World.Y - N->Y };
	}
	else
	{
		SelectedNode = 0;
		Drag = EDrag::Pan;
		DragStartCamera = Camera;
	}
	Invalidate(EInvalidateWidgetReason::Paint);
	return FReply::Handled().CaptureMouse(SharedThis(this)).SetUserFocus(SharedThis(this), EFocusCause::Mouse);
}

FReply SSkEdCanvas::OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (Drag == EDrag::None || !HasMouseCapture())
	{
		return FReply::Unhandled();
	}
	const SkEd::Vec2 Cursor = CursorInView(MyGeometry, MouseEvent);
	const SkEd::Vec2 Delta{ Cursor.X - DragStartCursor.X, Cursor.Y - DragStartCursor.Y };
	bDragMoved = bDragMoved || (FMath::Abs(Delta.X) + FMath::Abs(Delta.Y) > 3.f);
	if (Drag == EDrag::Pan)
	{
		Camera = SkEd::PanFrom(DragStartCamera, Delta);
	}
	else if (Drag == EDrag::Node && bDragMoved)
	{
		if (SkEd::Node* N = Graph.FindNode(SelectedNode))
		{
			const SkEd::Vec2 World = SkEd::ViewToWorld(Camera, Cursor);
			N->X = World.X - DragNodeOffset.X;
			N->Y = World.Y - DragNodeOffset.Y;
		}
	}
	Invalidate(EInvalidateWidgetReason::Paint);
	return FReply::Handled();
}

FReply SSkEdCanvas::OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton || Drag == EDrag::None)
	{
		return FReply::Unhandled();
	}
	Drag = EDrag::None;
	return FReply::Handled().ReleaseMouseCapture();
}

FReply SSkEdCanvas::OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	const float Wheel = MouseEvent.GetWheelDelta();
	if (Wheel == 0.f)
	{
		return FReply::Unhandled();
	}
	Camera = SkEd::ZoomAt(Camera, CursorInView(MyGeometry, MouseEvent), Wheel > 0.f);
	Invalidate(EInvalidateWidgetReason::Paint);
	return FReply::Handled();
}
