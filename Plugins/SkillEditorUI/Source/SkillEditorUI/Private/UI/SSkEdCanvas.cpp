#include "UI/SSkEdCanvas.h"

#include "Brushes/SlateRoundedBoxBrush.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "InputCoreTypes.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"
#include "Styling/SlateBrush.h"

#include "Model/SkEdOps.h"
#include "Model/SkEdStyle.h"
#include "UI/SkEdDocument.h"

namespace
{
	FVector2f ToF(SkEd::Vec2 V) { return FVector2f(V.X, V.Y); }
	FString CanvasText(const std::string& S) { return SkEd::ToFString(S); }
}

FLinearColor SSkEdCanvas::ColorOf(uint32 Rgb, float Alpha)
{
	// 樣式表是 sRGB 的 0xRRGGBB；FLinearColor 需要線性空間，所以走 FColor → FLinearColor（會做 sRGB 轉換）
	return FLinearColor::FromSRGBColor(FColor((Rgb >> 16) & 0xFF, (Rgb >> 8) & 0xFF, Rgb & 0xFF, 255)).CopyWithNewOpacity(Alpha);
}

void SSkEdCanvas::Construct(const FArguments& InArgs)
{
	Doc = InArgs._Document;
	NodeBrush = FSlateRoundedBoxBrush(ColorOf(SkEd::Style::NodeFillBottom), 14.f, ColorOf(SkEd::Style::Gold), 2.f);
	NodeSelectedBrush = FSlateRoundedBoxBrush(ColorOf(SkEd::Style::NodeFillTop), 14.f, FLinearColor::White, 3.f);
	PortBrush = FSlateRoundedBoxBrush(ColorOf(SkEd::Style::NodeFillBottom), 15.f, ColorOf(SkEd::Style::Gold), 2.f);
	MagnetBrush = FSlateRoundedBoxBrush(FLinearColor(1.f, 1.f, 1.f, 0.08f), 14.f, ColorOf(SkEd::Style::GlowActive, 0.9f), 2.f);
	if (Doc.IsValid())
	{
		Doc->OnChanged.AddSP(this, &SSkEdCanvas::OnDocumentChanged);
	}
}

void SSkEdCanvas::OnDocumentChanged()
{
	Invalidate(EInvalidateWidgetReason::Paint);
}

void SSkEdCanvas::ResetView()
{
	Camera = SkEd::ResetCamera();
	Invalidate(EInvalidateWidgetReason::Paint);
}

bool SSkEdCanvas::AddNodeAtCenter(const std::string& Kind, const std::string& Structure)
{
	if (!Doc.IsValid())
	{
		return false;
	}
	const SkEd::Vec2 Center = SkEd::ViewToWorld(Camera, { static_cast<float>(LastSize.X * 0.5), static_cast<float>(LastSize.Y * 0.5) });
	const SkEd::OpResult Result = SkEd::AddNode(Doc->Graph, Kind, Structure, Center.X - 120.f, Center.Y - 45.f);
	if (!Doc->Report(Result))
	{
		Doc->Touch();
		return false;
	}
	if (SkEd::Node* N = Doc->Graph.FindNode(Result.Id))
	{
		SkEd::DefaultMeasure(*N);
	}
	Doc->SelectedNode = Result.Id;
	Doc->Commit();
	return true;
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
	LastSize = AllottedGeometry.GetLocalSize();
	const FSlateBrush* White = FCoreStyle::Get().GetBrush("WhiteBrush");
	const bool bEnabled = ShouldBeEnabled(bParentEnabled);
	const ESlateDrawEffect Effect = bEnabled ? ESlateDrawEffect::None : ESlateDrawEffect::DisabledEffect;

	FSlateDrawElement::MakeBox(OutDrawElements, LayerId, AllottedGeometry.ToPaintGeometry(), White, Effect, FLinearColor(0.03f, 0.05f, 0.14f, 1.f));
	++LayerId;
	if (!Doc.IsValid())
	{
		return LayerId;
	}
	const SkEd::Graph& G = Doc->Graph;

	// 連線（畫在節點下面）
	for (const SkEd::LinkGeom& Link : SkEd::AllLinks(G))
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

	// 磁吸預覽：被拖的節點放開後會落在哪裡
	if (Drag == EDrag::Node && Magnet.bFound)
	{
		if (const SkEd::Node* Dragged = G.FindNode(DragRoot))
		{
			const SkEd::Vec2 TopLeft = SkEd::WorldToView(Camera, { Magnet.SnapX, Magnet.SnapY });
			FSlateDrawElement::MakeBox(OutDrawElements, LayerId,
				AllottedGeometry.ToPaintGeometry(FVector2D(Dragged->W * Camera.Zoom, Dragged->H * Camera.Zoom), FSlateLayoutTransform(FVector2D(TopLeft.X, TopLeft.Y))),
				&MagnetBrush, Effect, FLinearColor::White);
		}
	}
	++LayerId;

	// 節點
	const int32 TitleSize = FMath::Max(8, FMath::RoundToInt(14.f * Camera.Zoom));
	const int32 BodySize = FMath::Max(7, FMath::RoundToInt(12.f * Camera.Zoom));
	const FSlateFontInfo TitleFont = FCoreStyle::GetDefaultFontStyle("Bold", TitleSize);
	const FSlateFontInfo BodyFont = FCoreStyle::GetDefaultFontStyle("Regular", BodySize);
	const TSharedRef<FSlateFontMeasure> Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
	for (const SkEd::Node& N : G.Nodes)
	{
		const SkEd::Vec2 TopLeft = SkEd::WorldToView(Camera, { N.X, N.Y });
		const FVector2D Size(N.W * Camera.Zoom, N.H * Camera.Zoom);
		const bool bSelected = N.Id == Doc->SelectedNode;
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId,
			AllottedGeometry.ToPaintGeometry(Size, FSlateLayoutTransform(FVector2D(TopLeft.X, TopLeft.Y))),
			bSelected ? static_cast<const FSlateBrush*>(&NodeSelectedBrush) : static_cast<const FSlateBrush*>(&NodeBrush), Effect, FLinearColor::White);

		const FString Title = CanvasText(SkEd::NodeTitle(N));
		const FVector2D TitleSizePx = Measure->Measure(Title, TitleFont);
		FSlateDrawElement::MakeText(OutDrawElements, LayerId + 1,
			AllottedGeometry.ToPaintGeometry(TitleSizePx, FSlateLayoutTransform(FVector2D(TopLeft.X + (Size.X - TitleSizePx.X) * 0.5, TopLeft.Y + 6.0 * Camera.Zoom))),
			Title, TitleFont, Effect, ColorOf(SkEd::Style::GoldLight));

		float LineY = 30.f;
		for (const std::string& Line : SkEd::NodeBodyLines(G, N, Doc->Catalog))
		{
			const FString Text = CanvasText(Line);
			const FVector2D TextSize = Measure->Measure(Text, BodyFont);
			FSlateDrawElement::MakeText(OutDrawElements, LayerId + 1,
				AllottedGeometry.ToPaintGeometry(TextSize, FSlateLayoutTransform(FVector2D(TopLeft.X + 14.0 * Camera.Zoom, TopLeft.Y + LineY * Camera.Zoom))),
				Text, BodyFont, Effect, FLinearColor(0.85f, 0.9f, 1.f, 1.f));
			LineY += 18.f;
		}

		// 細節埠：右緣外側的圓孔與名稱
		for (const std::string& Port : SkEd::DetailPortsOf(N))
		{
			const float Cy = SkEd::PortRowCenter(N, Port);
			const SkEd::Vec2 Center = SkEd::WorldToView(Camera, { N.X + N.W + SkEd::PortOffsetX, N.Y + Cy });
			const float Radius = 15.f * Camera.Zoom;
			FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 1,
				AllottedGeometry.ToPaintGeometry(FVector2D(Radius * 2.f, Radius * 2.f), FSlateLayoutTransform(FVector2D(Center.X - Radius, Center.Y - Radius))),
				&PortBrush, Effect, FLinearColor::White);
			const FString Label = CanvasText(SkEd::PortLabel(Port));
			const FVector2D LabelSize = Measure->Measure(Label, BodyFont);
			FSlateDrawElement::MakeText(OutDrawElements, LayerId + 2,
				AllottedGeometry.ToPaintGeometry(LabelSize, FSlateLayoutTransform(FVector2D(Center.X - LabelSize.X * 0.5, Center.Y - LabelSize.Y * 0.5))),
				Label, BodyFont, Effect, ColorOf(Port == "Gate" ? SkEd::Style::LinkGate : SkEd::Style::GoldLight));
		}
	}
	LayerId += 3;
	return LayerId;
}

FReply SSkEdCanvas::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton || !Doc.IsValid())
	{
		return FReply::Unhandled();
	}
	const SkEd::Vec2 Cursor = CursorInView(MyGeometry, MouseEvent);
	const SkEd::Vec2 World = SkEd::ViewToWorld(Camera, Cursor);
	const int32 Hit = SkEd::HitTestNode(Doc->Graph, World);
	DragStartCursor = Cursor;
	DragStartWorld = World;
	bDragMoved = false;
	bDetached = false;
	Magnet = SkEd::MagnetResult();
	Doc->Message.Reset();
	if (Hit != 0)
	{
		Doc->SelectedNode = Hit;
		DragRoot = Hit;
		Drag = EDrag::Node;
	}
	else
	{
		Doc->SelectedNode = 0;
		Drag = EDrag::Pan;
		DragStartCamera = Camera;
	}
	Doc->Touch();
	return FReply::Handled().CaptureMouse(SharedThis(this)).SetUserFocus(SharedThis(this), EFocusCause::Mouse);
}

void SSkEdCanvas::BeginNodeMove()
{
	// 第一次真的拖動：先把節點從上游拆下來（連同下游一起搬），記下整串的起點位置
	SkEd::Graph& G = Doc->Graph;
	bDetached = SkEd::ParentOf(G, DragRoot) != nullptr;
	if (bDetached)
	{
		SkEd::DisconnectChild(G, DragRoot);
	}
	DragChain.clear();
	DragStartPositions.clear();
	for (int Id : SkEd::ChainOf(G, DragRoot))
	{
		DragChain.insert(Id);
		if (const SkEd::Node* N = G.FindNode(Id))
		{
			DragStartPositions[Id] = { N->X, N->Y };
		}
	}
}

FReply SSkEdCanvas::OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (Drag == EDrag::None || !HasMouseCapture() || !Doc.IsValid())
	{
		return FReply::Unhandled();
	}
	const SkEd::Vec2 Cursor = CursorInView(MyGeometry, MouseEvent);
	const SkEd::Vec2 Delta{ Cursor.X - DragStartCursor.X, Cursor.Y - DragStartCursor.Y };
	if (!bDragMoved && FMath::Abs(Delta.X) + FMath::Abs(Delta.Y) > 4.f)
	{
		bDragMoved = true;
		if (Drag == EDrag::Node)
		{
			BeginNodeMove();
		}
	}
	if (Drag == EDrag::Pan)
	{
		Camera = SkEd::PanFrom(DragStartCamera, Delta);
	}
	else if (Drag == EDrag::Node && bDragMoved)
	{
		const SkEd::Vec2 World = SkEd::ViewToWorld(Camera, Cursor);
		const float Dx = World.X - DragStartWorld.X;
		const float Dy = World.Y - DragStartWorld.Y;
		for (const auto& Entry : DragStartPositions)
		{
			if (SkEd::Node* N = Doc->Graph.FindNode(Entry.first))
			{
				N->X = Entry.second.X + Dx;
				N->Y = Entry.second.Y + Dy;
			}
		}
		if (const SkEd::Node* Root = Doc->Graph.FindNode(DragRoot))
		{
			Magnet = SkEd::FindMagnet(Doc->Graph, SkEd::DefaultMeasure, DragRoot, DragChain, Root->X, Root->Y);
		}
	}
	Invalidate(EInvalidateWidgetReason::Paint);
	return FReply::Handled();
}

void SSkEdCanvas::ApplyDrop()
{
	SkEd::Graph& G = Doc->Graph;
	if (Magnet.bFound)
	{
		const SkEd::OpResult Result = Magnet.bAsChild
			? SkEd::ConnectNodes(G, Magnet.TargetNode, Magnet.Port, DragRoot)
			: SkEd::ConnectNodes(G, DragRoot, Magnet.Port, Magnet.TargetNode);
		Doc->Report(Result);
		Doc->Relayout();
	}
	Doc->Commit();
}

FReply SSkEdCanvas::OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton || Drag == EDrag::None)
	{
		return FReply::Unhandled();
	}
	const EDrag Finished = Drag;
	Drag = EDrag::None;
	if (Finished == EDrag::Node && bDragMoved && Doc.IsValid())
	{
		ApplyDrop();
	}
	Magnet = SkEd::MagnetResult();
	Invalidate(EInvalidateWidgetReason::Paint);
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
