#include "UI/SSkEdCanvas.h"

#include <cmath>

#include "Brushes/SlateRoundedBoxBrush.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "InputCoreTypes.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"
#include "Styling/SlateBrush.h"

#include "Model/SkEdAnim.h"
#include "Model/SkEdOps.h"
#include "Model/SkEdStyle.h"
#include "UI/SkEdDocument.h"
#include "UI/SkEdDragDrop.h"

namespace
{
	FVector2f ToF(SkEd::Vec2 V) { return FVector2f(V.X, V.Y); }
	FString CanvasText(const std::string& S) { return SkEd::ToFString(S); }

	constexpr float TrashSizePx = 64.f;
	constexpr float TrashMarginPx = 12.f;
	constexpr float ChipWidth = 170.f;
	constexpr float ChipHeight = 26.f;
	constexpr int32 EmberCount = 70;

	// 沿折線取距離起點 Distance 的點
	SkEd::Vec2 PointAlong(const std::vector<SkEd::Vec2>& Points, float Distance)
	{
		for (size_t I = 0; I + 1 < Points.size(); ++I)
		{
			const float Dx = Points[I + 1].X - Points[I].X;
			const float Dy = Points[I + 1].Y - Points[I].Y;
			const float Len = std::sqrt(Dx * Dx + Dy * Dy);
			if (Distance <= Len || I + 2 == Points.size())
			{
				const float T = Len > 0.f ? FMath::Min(1.f, Distance / Len) : 0.f;
				return { Points[I].X + Dx * T, Points[I].Y + Dy * T };
			}
			Distance -= Len;
		}
		return Points.empty() ? SkEd::Vec2() : Points.back();
	}

	float PolylineLength(const std::vector<SkEd::Vec2>& Points)
	{
		float Total = 0.f;
		for (size_t I = 0; I + 1 < Points.size(); ++I)
		{
			Total += std::hypot(Points[I + 1].X - Points[I].X, Points[I + 1].Y - Points[I].Y);
		}
		return Total;
	}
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
	GlowBrush = FSlateRoundedBoxBrush(FLinearColor::White, 18.f);
	DotBrush = FSlateRoundedBoxBrush(FLinearColor::White, 6.f);
	ChipBrush = FSlateRoundedBoxBrush(FLinearColor(0.35f, 0.2f, 0.05f, 0.95f), 8.f, ColorOf(SkEd::Style::Gold), 1.5f);
	TrashBrush = FSlateRoundedBoxBrush(FLinearColor(0.14f, 0.1f, 0.1f, 0.9f), 12.f, FLinearColor(0.48f, 0.25f, 0.25f, 1.f), 2.f);
	if (Doc.IsValid())
	{
		Doc->OnChanged.AddSP(this, &SSkEdCanvas::OnDocumentChanged);
	}
	// 動畫（光點、火星、端點弧、出場）需要每一幀重畫
	RegisterActiveTimer(0.f, FWidgetActiveTimerDelegate::CreateSP(this, &SSkEdCanvas::AnimTick));
}

EActiveTimerReturnType SSkEdCanvas::AnimTick(double, float)
{
	Invalidate(EInvalidateWidgetReason::Paint);
	return EActiveTimerReturnType::Continue;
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

SkEd::Vec2 SSkEdCanvas::ToView(SkEd::Vec2 World) const
{
	return SkEd::WorldToView(Camera, World);
}

FSlateRect SSkEdCanvas::TrashRect() const
{
	const float Left = static_cast<float>(LastSize.X) - TrashSizePx - TrashMarginPx;
	const float Top = static_cast<float>(LastSize.Y) - TrashSizePx - TrashMarginPx;
	return FSlateRect(Left, Top, Left + TrashSizePx, Top + TrashSizePx);
}

bool SSkEdCanvas::IsOverTrash(SkEd::Vec2 View) const
{
	return TrashRect().ContainsPoint(FVector2D(View.X, View.Y));
}

int32 SSkEdCanvas::HitFloating(SkEd::Vec2 World) const
{
	if (!Doc.IsValid())
	{
		return 0;
	}
	for (size_t I = Doc->Graph.Floats.size(); I-- > 0;)
	{
		const SkEd::Floating& F = Doc->Graph.Floats[I];
		if (World.X >= F.X && World.X <= F.X + ChipWidth && World.Y >= F.Y && World.Y <= F.Y + ChipHeight)
		{
			return F.Id;
		}
	}
	return 0;
}

bool SSkEdCanvas::PlaceNode(const std::string& Kind, const std::string& Structure, SkEd::Vec2 TopLeftWorld)
{
	const SkEd::OpResult Result = SkEd::AddNode(Doc->Graph, Kind, Structure, TopLeftWorld.X, TopLeftWorld.Y);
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
	Doc->MarkSpawn(Result.Id);
	Doc->Commit();
	return true;
}

bool SSkEdCanvas::AddNodeNearCenter(const std::string& Kind, const std::string& Structure)
{
	if (!Doc.IsValid())
	{
		return false;
	}
	const int Cascade = static_cast<int>(Doc->Graph.Nodes.size() % 6);
	const SkEd::Vec2 Anchor = SkEd::ViewToWorld(Camera, { static_cast<float>(LastSize.X * 0.5) - (SkEd::NodeMinWidth + 40.f) * 0.5f * Camera.Zoom, static_cast<float>(LastSize.Y / 3.0) });
	return PlaceNode(Kind, Structure, { Anchor.X + 24.f * static_cast<float>(Cascade), Anchor.Y + 24.f * static_cast<float>(Cascade) });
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

// ── 繪製 ──────────────────────────────────────────────────────────

int32 SSkEdCanvas::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	LastSize = AllottedGeometry.GetLocalSize();
	const FSlateBrush* White = FCoreStyle::Get().GetBrush("WhiteBrush");
	const bool bEnabled = ShouldBeEnabled(bParentEnabled);
	const ESlateDrawEffect Effect = bEnabled ? ESlateDrawEffect::None : ESlateDrawEffect::DisabledEffect;
	const double Now = FSkEdDocument::Now();
	const float TimeSec = static_cast<float>(Now);

	FSlateDrawElement::MakeBox(OutDrawElements, LayerId, AllottedGeometry.ToPaintGeometry(), White, Effect, FLinearColor(0.03f, 0.05f, 0.14f, 1.f));
	++LayerId;
	if (!Doc.IsValid())
	{
		return LayerId;
	}
	const SkEd::Graph& G = Doc->Graph;
	const float W = static_cast<float>(LastSize.X);
	const float H = static_cast<float>(LastSize.Y);

	// 背景火星
	for (int32 I = 0; I < EmberCount; ++I)
	{
		const SkEd::EmberState E = SkEd::EmberAt(I, TimeSec, W, H);
		if (E.Alpha <= 0.02f || E.Y < -4.f || E.Y > H + 4.f)
		{
			continue;
		}
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId,
			AllottedGeometry.ToPaintGeometry(FVector2D(E.Size * 2.f, E.Size * 2.f), FSlateLayoutTransform(FVector2D(E.X, E.Y))),
			&DotBrush, Effect, ColorOf(0xFFB060, E.Alpha));
	}
	++LayerId;

	// 畫布震動：整個內容偏移
	float QuakeX = 0.f, QuakeY = 0.f;
	SkEd::QuakeOffset(static_cast<float>(Now - Doc->QuakeStart), QuakeX, QuakeY);
	auto V = [this, QuakeX, QuakeY](SkEd::Vec2 World)
	{
		const SkEd::Vec2 P = SkEd::WorldToView(Camera, World);
		return SkEd::Vec2{ P.X + QuakeX, P.Y + QuakeY };
	};

	// 格線（設定可開關）：每 24 個畫布單位一條
	if (Doc->bShowGrid)
	{
		const float Step = 24.f * Camera.Zoom;
		if (Step >= 8.f)
		{
			const float StartX = std::fmod(Camera.PanX, Step);
			const float StartY = std::fmod(Camera.PanY, Step);
			for (float X = StartX; X < W; X += Step)
			{
				TArray<FVector2f> Line = { FVector2f(X, 0.f), FVector2f(X, H) };
				FSlateDrawElement::MakeLines(OutDrawElements, LayerId, AllottedGeometry.ToPaintGeometry(), Line, Effect, FLinearColor(1.f, 1.f, 1.f, 0.06f), false, 1.f);
			}
			for (float Y = StartY; Y < H; Y += Step)
			{
				TArray<FVector2f> Line = { FVector2f(0.f, Y), FVector2f(W, Y) };
				FSlateDrawElement::MakeLines(OutDrawElements, LayerId, AllottedGeometry.ToPaintGeometry(), Line, Effect, FLinearColor(1.f, 1.f, 1.f, 0.06f), false, 1.f);
			}
		}
	}
	++LayerId;

	// 連線（畫在節點下面）：折線、流動光點、兩端轉動弧
	int LinkIndex = 0;
	for (const SkEd::LinkGeom& Link : SkEd::AllLinks(G))
	{
		const uint32 Rgb = Link.Kind == SkEd::ELinkKind::Main ? SkEd::Style::LinkMain
			: Link.Kind == SkEd::ELinkKind::Gate ? SkEd::Style::LinkGate : SkEd::Style::LinkDetail;
		TArray<FVector2f> Points;
		std::vector<SkEd::Vec2> ViewPoints;
		for (const SkEd::Vec2& P : Link.Points)
		{
			const SkEd::Vec2 Q = V(P);
			ViewPoints.push_back(Q);
			Points.Add(ToF(Q));
		}
		FSlateDrawElement::MakeLines(OutDrawElements, LayerId, AllottedGeometry.ToPaintGeometry(), Points, Effect, ColorOf(Rgb, 0.35f), true, 7.f * Camera.Zoom);
		FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 1, AllottedGeometry.ToPaintGeometry(), Points, Effect, ColorOf(Rgb), true, 2.5f * Camera.Zoom);
		const float Length = PolylineLength(ViewPoints);
		const SkEd::Vec2 Dot = PointAlong(ViewPoints, SkEd::FlowDistance(Length, TimeSec, 2.f, static_cast<float>(LinkIndex) * 0.37f));
		const float DotSize = 9.f * Camera.Zoom;
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 2,
			AllottedGeometry.ToPaintGeometry(FVector2D(DotSize, DotSize), FSlateLayoutTransform(FVector2D(Dot.X - DotSize * 0.5f, Dot.Y - DotSize * 0.5f))),
			&DotBrush, Effect, ColorOf(0xFFFFFF, 0.95f));
		// 兩端：2.2 秒一圈的短弧（約 83 度）
		for (int End = 0; End < 2 && !ViewPoints.empty(); ++End)
		{
			const SkEd::Vec2 C = End ? ViewPoints.back() : ViewPoints.front();
			const float A0 = TimeSec * 6.2831853f / 2.2f;
			TArray<FVector2f> Arc;
			for (int S = 0; S <= 10; ++S)
			{
				const float A = A0 + static_cast<float>(S) / 10.f * 1.45f;
				Arc.Add(FVector2f(C.X + 11.f * Camera.Zoom * std::cos(A), C.Y + 11.f * Camera.Zoom * std::sin(A)));
			}
			FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 2, AllottedGeometry.ToPaintGeometry(), Arc, Effect, ColorOf(Rgb, 0.95f), true, 2.6f * Camera.Zoom);
		}
		++LinkIndex;
	}
	LayerId += 3;

	// 正在拉的連線（虛線）
	if (Drag == EDrag::Link)
	{
		if (const SkEd::Node* From = G.FindNode(LinkFromNode))
		{
			const SkEd::Vec2 A = V(SkEd::PortAnchor(*From, LinkFromPort));
			const SkEd::Vec2 B = V(LinkCursorWorld);
			const float Len = std::hypot(B.X - A.X, B.Y - A.Y);
			const float Dash = 7.f, Gap = 5.f;
			for (float D = 0.f; D < Len; D += Dash + Gap)
			{
				const float T0 = D / Len, T1 = FMath::Min(Len, D + Dash) / Len;
				TArray<FVector2f> Seg = { FVector2f(A.X + (B.X - A.X) * T0, A.Y + (B.Y - A.Y) * T0), FVector2f(A.X + (B.X - A.X) * T1, A.Y + (B.Y - A.Y) * T1) };
				FSlateDrawElement::MakeLines(OutDrawElements, LayerId, AllottedGeometry.ToPaintGeometry(), Seg, Effect, ColorOf(0xE8C24C), true, 2.f);
			}
		}
	}
	++LayerId;

	// 磁吸預覽：被拖的節點放開後會落在哪裡
	if (Drag == EDrag::Node && Magnet.bFound)
	{
		if (const SkEd::Node* Dragged = G.FindNode(DragRoot))
		{
			const SkEd::Vec2 TopLeft = V({ Magnet.SnapX, Magnet.SnapY });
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
	const std::set<int> Active = SkEd::ActiveNodes(G);
	for (const SkEd::Node& N : G.Nodes)
	{
		// 出場動畫姿態
		SkEd::Pose Pose;
		float Pivot = 0.5f;
		float SpawnT = -1.f;
		if (const double* Started = Doc->SpawnTimes.Find(N.Id))
		{
			SpawnT = static_cast<float>((Now - *Started) / SkEd::SpawnDuration);
			if (SpawnT >= 0.f && SpawnT < 1.f)
			{
				Pose = SkEd::SpawnPose(N.Kind == "Structure" ? N.Structure : N.Kind, SpawnT, &Pivot);
			}
		}
		const SkEd::Vec2 TopLeft0 = V({ N.X, N.Y });
		const FVector2D Size0(N.W * Camera.Zoom, N.H * Camera.Zoom);
		const FVector2D PivotPoint(TopLeft0.X + Size0.X * 0.5, TopLeft0.Y + Size0.Y * Pivot);
		const FVector2D Size(Size0.X * Pose.Sx, Size0.Y * Pose.Sy);
		const FVector2D TopLeft(PivotPoint.X + (TopLeft0.X - PivotPoint.X) * Pose.Sx + Pose.Tx * Camera.Zoom, PivotPoint.Y + (TopLeft0.Y - PivotPoint.Y) * Pose.Sy + Pose.Ty * Camera.Zoom);
		const float Opacity = FMath::Clamp(Pose.Opacity, 0.f, 1.f);
		if (Opacity <= 0.01f || Size.X < 2.0 || Size.Y < 2.0)
		{
			continue;
		}
		const bool bSelected = N.Id == Doc->SelectedNode;
		const bool bActive = Active.count(N.Id) > 0 || N.Kind != "Structure";

		// 光暈：會執行的節點粉紅色三層，沒接上的藍色一層
		const int GlowLayers = bActive ? 3 : 1;
		for (int Layer = GlowLayers; Layer >= 1; --Layer)
		{
			const double Grow = static_cast<double>(Layer) * 5.0 * Camera.Zoom;
			FSlateDrawElement::MakeBox(OutDrawElements, LayerId,
				AllottedGeometry.ToPaintGeometry(FVector2D(Size.X + Grow * 2.0, Size.Y + Grow * 2.0), FSlateLayoutTransform(FVector2D(TopLeft.X - Grow, TopLeft.Y - Grow))),
				&GlowBrush, Effect, ColorOf(bActive ? SkEd::Style::GlowActive : SkEd::Style::GlowInactive, (bActive ? 0.16f : 0.12f) / static_cast<float>(Layer) * Opacity));
		}
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 1,
			AllottedGeometry.ToPaintGeometry(Size, FSlateLayoutTransform(TopLeft)),
			bSelected ? static_cast<const FSlateBrush*>(&NodeSelectedBrush) : static_cast<const FSlateBrush*>(&NodeBrush), Effect, FLinearColor(1.f, 1.f, 1.f, Opacity));

		// 出場擴散環：節點下緣兩圈橢圓
		if (SpawnT >= 0.f && SpawnT * SkEd::SpawnDuration < SkEd::RingDuration + SkEd::RingDelay + 0.05f)
		{
			for (int Ring = 0; Ring < 2; ++Ring)
			{
				const SkEd::RingState R = SkEd::RingAt(SpawnT * SkEd::SpawnDuration, Ring);
				if (!R.bVisible)
				{
					continue;
				}
				TArray<FVector2f> Oval;
				const float Rx = 130.f * R.Scale * Camera.Zoom, Ry = 26.f * R.Scale * Camera.Zoom;
				for (int S = 0; S <= 32; ++S)
				{
					const float A = static_cast<float>(S) / 32.f * 6.2831853f;
					Oval.Add(FVector2f(static_cast<float>(TopLeft0.X + Size0.X * 0.5) + Rx * std::cos(A), static_cast<float>(TopLeft0.Y + Size0.Y) + Ry * std::sin(A)));
				}
				FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 1, AllottedGeometry.ToPaintGeometry(), Oval, Effect, ColorOf(0xFFB0F0, R.Opacity * 0.8f), true, 2.f);
			}
		}

		// 文字：縮放還很小時先不畫，免得字比框大
		if (Pose.Sx >= 0.85f && Pose.Sy >= 0.85f && Opacity > 0.3f)
		{
			const FString Title = CanvasText(SkEd::NodeTitle(N));
			const FVector2D TitleSizePx = Measure->Measure(Title, TitleFont);
			FSlateDrawElement::MakeText(OutDrawElements, LayerId + 2,
				AllottedGeometry.ToPaintGeometry(TitleSizePx, FSlateLayoutTransform(FVector2D(TopLeft.X + (Size.X - TitleSizePx.X) * 0.5, TopLeft.Y + 6.0 * Camera.Zoom))),
				Title, TitleFont, Effect, ColorOf(SkEd::Style::GoldLight, Opacity));
			float LineY = 30.f;
			for (const std::string& Line : SkEd::NodeBodyLines(G, N, Doc->Catalog))
			{
				const FString Text = CanvasText(Line);
				const FVector2D TextSize = Measure->Measure(Text, BodyFont);
				FSlateDrawElement::MakeText(OutDrawElements, LayerId + 2,
					AllottedGeometry.ToPaintGeometry(TextSize, FSlateLayoutTransform(FVector2D(TopLeft.X + 14.0 * Camera.Zoom, TopLeft.Y + LineY * Camera.Zoom))),
					Text, BodyFont, Effect, FLinearColor(0.85f, 0.9f, 1.f, Opacity));
				LineY += 18.f;
			}
		}

		// 主流程接點：下緣（往下接）與上緣（被上游接）的小金點
		for (const std::string& Port : SkEd::PortsOf(N))
		{
			if (!SkEd::IsMainPort(N, Port))
			{
				continue;
			}
			const SkEd::Vec2 P = V(SkEd::PortAnchor(N, Port));
			const float R = 7.f * Camera.Zoom;
			FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 3,
				AllottedGeometry.ToPaintGeometry(FVector2D(R * 2.f, R * 2.f), FSlateLayoutTransform(FVector2D(P.X - R, P.Y - R))),
				&DotBrush, Effect, ColorOf(SkEd::Style::Gold, Opacity));
		}
		if (SkEd::ParentOf(G, N.Id))
		{
			const SkEd::Vec2 P = V({ N.X + SkEd::MainDotOffsetX, N.Y });
			const float R = 6.f * Camera.Zoom;
			FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 3,
				AllottedGeometry.ToPaintGeometry(FVector2D(R * 2.f, R * 2.f), FSlateLayoutTransform(FVector2D(P.X - R, P.Y - R))),
				&DotBrush, Effect, ColorOf(SkEd::Style::LinkMain, Opacity));
		}

		// 細節埠：右緣外側的圓孔與名稱
		for (const std::string& Port : SkEd::DetailPortsOf(N))
		{
			const SkEd::Vec2 Center = V(SkEd::PortAnchor(N, Port));
			const float Radius = 15.f * Camera.Zoom;
			FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 3,
				AllottedGeometry.ToPaintGeometry(FVector2D(Radius * 2.f, Radius * 2.f), FSlateLayoutTransform(FVector2D(Center.X - Radius, Center.Y - Radius))),
				&PortBrush, Effect, FLinearColor(1.f, 1.f, 1.f, Opacity));
			const FString Label = CanvasText(SkEd::PortLabel(Port));
			const FVector2D LabelSize = Measure->Measure(Label, BodyFont);
			const uint32 LabelRgb = Port == "Gate" ? SkEd::Style::LinkGate : Port == "Then" ? SkEd::Style::PortThen : Port == "Else" ? SkEd::Style::PortElse : SkEd::Style::GoldLight;
			FSlateDrawElement::MakeText(OutDrawElements, LayerId + 4,
				AllottedGeometry.ToPaintGeometry(LabelSize, FSlateLayoutTransform(FVector2D(Center.X - LabelSize.X * 0.5, Center.Y - LabelSize.Y * 0.5))),
				Label, BodyFont, Effect, ColorOf(LabelRgb, Opacity));
		}
	}
	LayerId += 5;

	// 懸空刻印
	for (const SkEd::Floating& F : G.Floats)
	{
		const SkEd::Vec2 P = V({ F.X, F.Y });
		const FVector2D Size(ChipWidth * Camera.Zoom, ChipHeight * Camera.Zoom);
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId, AllottedGeometry.ToPaintGeometry(Size, FSlateLayoutTransform(FVector2D(P.X, P.Y))), &ChipBrush, Effect, FLinearColor::White);
		std::string Name;
		if (F.Type == 'a')
		{
			const SkEd::CatalogAction* Def = Doc->Catalog.FindAction(F.Action.Id);
			Name = Def ? Def->Name : F.Action.Id;
		}
		else
		{
			const SkEd::CatalogMod* Def = Doc->Catalog.FindMod(F.Modifier.Id);
			Name = Def ? Def->Name : F.Modifier.Id;
		}
		const FString Text = CanvasText(SkEd::TruncateUtf8(Name, 11) + "（未放入）");
		FSlateDrawElement::MakeText(OutDrawElements, LayerId + 1,
			AllottedGeometry.ToPaintGeometry(Size, FSlateLayoutTransform(FVector2D(P.X + 8.0 * Camera.Zoom, P.Y + 4.0 * Camera.Zoom))),
			Text, BodyFont, Effect, FLinearColor(1.f, 0.9f, 0.7f, 1.f));
	}
	LayerId += 2;

	// 垃圾桶（右下角）與縮放比例
	{
		const FSlateRect T = TrashRect();
		const bool bHot = bTrashHot;
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId,
			AllottedGeometry.ToPaintGeometry(FVector2D(TrashSizePx, TrashSizePx), FSlateLayoutTransform(FVector2D(T.Left, T.Top))),
			&TrashBrush, Effect, bHot ? FLinearColor(1.f, 0.4f, 0.4f, 1.f) : FLinearColor::White);
		const FSlateFontInfo SmallFont = FCoreStyle::GetDefaultFontStyle("Regular", 11);
		const FString Label = bHot ? TEXT("放開刪除") : TEXT("垃圾桶");
		const FVector2D LabelSize = Measure->Measure(Label, SmallFont);
		FSlateDrawElement::MakeText(OutDrawElements, LayerId + 1,
			AllottedGeometry.ToPaintGeometry(LabelSize, FSlateLayoutTransform(FVector2D(T.Left + (TrashSizePx - LabelSize.X) * 0.5, T.Top + (TrashSizePx - LabelSize.Y) * 0.5))),
			Label, SmallFont, Effect, FLinearColor(0.9f, 0.6f, 0.6f, 1.f));
		const FString Zoom = FString::Printf(TEXT("%d%%"), FMath::RoundToInt(Camera.Zoom * 100.f));
		FSlateDrawElement::MakeText(OutDrawElements, LayerId + 1,
			AllottedGeometry.ToPaintGeometry(FVector2D(60.0, 16.0), FSlateLayoutTransform(FVector2D(10.0, H - 24.0))),
			Zoom, SmallFont, Effect, FLinearColor(0.7f, 0.76f, 0.9f, 1.f));
	}
	LayerId += 2;
	return LayerId;
}

// ── 滑鼠與拖放 ────────────────────────────────────────────────────

FReply SSkEdCanvas::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton || !Doc.IsValid())
	{
		return FReply::Unhandled();
	}
	const SkEd::Vec2 Cursor = CursorInView(MyGeometry, MouseEvent);
	const SkEd::Vec2 World = SkEd::ViewToWorld(Camera, Cursor);
	DragStartCursor = Cursor;
	DragStartWorld = World;
	bDragMoved = false;
	Magnet = SkEd::MagnetResult();
	Doc->Message.Reset();

	// 1. 垃圾桶：按住 0.8 秒再放開＝清空全部
	if (IsOverTrash(Cursor))
	{
		Drag = EDrag::Trash;
		TrashPressTime = FSkEdDocument::Now();
		return FReply::Handled().CaptureMouse(SharedThis(this));
	}
	// 2. 懸空刻印：開始拖放
	const int32 Float = HitFloating(World);
	if (Float != 0)
	{
		PressedFloat = Float;
		Drag = EDrag::FloatPress;
		return FReply::Handled().DetectDrag(SharedThis(this), EKeys::LeftMouseButton);
	}
	// 3. 接孔：已連接＝斷線；沒連接＝開始拉線
	const SkEd::PortHit PortAt = SkEd::HitTestPort(Doc->Graph, World, 14.f);
	if (PortAt.bFound)
	{
		SkEd::Node* Owner = Doc->Graph.FindNode(PortAt.NodeId);
		if (Owner && Owner->Ports.count(PortAt.Port) > 0)
		{
			SkEd::DisconnectPort(Doc->Graph, PortAt.NodeId, PortAt.Port);
			Doc->Relayout();
			Doc->Commit();
			Doc->PushToast(TEXT("已斷線"));
			return FReply::Handled();
		}
		Drag = EDrag::Link;
		LinkFromNode = PortAt.NodeId;
		LinkFromPort = PortAt.Port;
		LinkCursorWorld = World;
		Doc->SelectedNode = PortAt.NodeId;
		Doc->Touch();
		return FReply::Handled().CaptureMouse(SharedThis(this)).SetUserFocus(SharedThis(this), EFocusCause::Mouse);
	}
	// 4. 節點／空白
	const int32 Hit = SkEd::HitTestNode(Doc->Graph, World);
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
	if (SkEd::ParentOf(G, DragRoot) != nullptr)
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
	if (Drag == EDrag::None || Drag == EDrag::FloatPress || !HasMouseCapture() || !Doc.IsValid())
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
	else if (Drag == EDrag::Link)
	{
		LinkCursorWorld = SkEd::ViewToWorld(Camera, Cursor);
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
		bTrashHot = IsOverTrash(Cursor);
		if (const SkEd::Node* Root = Doc->Graph.FindNode(DragRoot))
		{
			Magnet = bTrashHot ? SkEd::MagnetResult() : SkEd::FindMagnet(Doc->Graph, SkEd::DefaultMeasure, DragRoot, DragChain, Root->X, Root->Y);
		}
	}
	Invalidate(EInvalidateWidgetReason::Paint);
	return FReply::Handled();
}

void SSkEdCanvas::ApplyNodeDrop(SkEd::Vec2 CursorView)
{
	SkEd::Graph& G = Doc->Graph;
	if (IsOverTrash(CursorView))
	{
		const std::vector<int> Removed = SkEd::RemoveWithChain(G, DragRoot);
		Doc->SelectedNode = 0;
		Doc->Commit();
		Doc->PushToast(FString::Printf(TEXT("已刪除 %d 個節點"), static_cast<int32>(Removed.size())));
		return;
	}
	if (Magnet.bFound)
	{
		const SkEd::OpResult Result = Magnet.bAsChild
			? SkEd::ConnectNodes(G, Magnet.TargetNode, Magnet.Port, DragRoot)
			: SkEd::ConnectNodes(G, DragRoot, Magnet.Port, Magnet.TargetNode);
		if (Doc->Report(Result))
		{
			Doc->MarkQuake();
		}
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
	bTrashHot = false;
	const SkEd::Vec2 Cursor = CursorInView(MyGeometry, MouseEvent);
	if (Finished == EDrag::FloatPress)
	{
		PressedFloat = 0;
		return FReply::Handled();
	}
	if (Doc.IsValid())
	{
		if (Finished == EDrag::Node && bDragMoved)
		{
			ApplyNodeDrop(Cursor);
		}
		else if (Finished == EDrag::Link)
		{
			const SkEd::Vec2 World = SkEd::ViewToWorld(Camera, Cursor);
			const int32 Target = SkEd::HitTestNode(Doc->Graph, World);
			if (Target == 0)
			{
				Doc->PushToast(TEXT("放開在要連的節點上"));
			}
			else
			{
				const SkEd::OpResult Result = SkEd::ConnectNodes(Doc->Graph, LinkFromNode, LinkFromPort, Target);
				if (Doc->Report(Result))
				{
					Doc->Relayout();
					Doc->MarkQuake();
					Doc->PushToast(TEXT("已連接"));
					Doc->Commit();
				}
			}
		}
		else if (Finished == EDrag::Trash)
		{
			if (IsOverTrash(Cursor))
			{
				if (FSkEdDocument::Now() - TrashPressTime >= 0.8 && Doc->OnRequestClearAll)
				{
					Doc->OnRequestClearAll();
				}
				else
				{
					Doc->PushToast(TEXT("長按垃圾桶 0.8 秒才會清空"));
				}
			}
		}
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

FReply SSkEdCanvas::OnDragDetected(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (Drag != EDrag::FloatPress || PressedFloat == 0 || !Doc.IsValid())
	{
		return FReply::Unhandled();
	}
	SkEd::Floating* F = SkEd::FindFloating(Doc->Graph, PressedFloat);
	if (!F)
	{
		return FReply::Unhandled();
	}
	std::string Name = F->Type == 'a' ? F->Action.Id : F->Modifier.Id;
	const SkEd::CatalogAction* ActionDef = F->Type == 'a' ? Doc->Catalog.FindAction(F->Action.Id) : nullptr;
	const SkEd::CatalogMod* ModDef = F->Type == 'm' ? Doc->Catalog.FindMod(F->Modifier.Id) : nullptr;
	if (ActionDef) Name = ActionDef->Name;
	if (ModDef) Name = ModDef->Name;
	Drag = EDrag::None;
	return FReply::Handled().BeginDragDrop(FSkEdDragOp::New(FSkEdDragOp::EType::Floating, "", "", PressedFloat, CanvasText(Name)));
}

FReply SSkEdCanvas::OnDragOver(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent)
{
	if (!DragDropEvent.GetOperationAs<FSkEdDragOp>().IsValid())
	{
		return FReply::Unhandled();
	}
	const FVector2D Local = MyGeometry.AbsoluteToLocal(DragDropEvent.GetScreenSpacePosition());
	bTrashHot = IsOverTrash({ static_cast<float>(Local.X), static_cast<float>(Local.Y) });
	return FReply::Handled();
}

void SSkEdCanvas::OnDragLeave(const FDragDropEvent& DragDropEvent)
{
	bTrashHot = false;
}

void SSkEdCanvas::InsertIntoNode(int NodeId, bool bAction, const std::string& CatalogId, SkEd::Floating* FromFloat)
{
	SkEd::Node* N = Doc->Graph.FindNode(NodeId);
	if (!N)
	{
		return;
	}
	SkEd::OpResult Result;
	if (bAction)
	{
		const SkEd::Act Action = FromFloat ? FromFloat->Action : SkEd::MakeAction(CatalogId, Doc->Catalog);
		Result = SkEd::InsertAction(Doc->Graph, NodeId, Action, -1, Doc->Catalog);
	}
	else
	{
		const SkEd::Mod Modifier = FromFloat ? FromFloat->Modifier : SkEd::MakeMod(CatalogId, Doc->Catalog);
		Result = SkEd::InsertMod(Doc->Graph, NodeId, Modifier, -1, Doc->Catalog);
	}
	if (Doc->Report(Result))
	{
		if (FromFloat)
		{
			SkEd::RemoveFloating(Doc->Graph, FromFloat->Id);
		}
		Doc->SelectedNode = NodeId;
		Doc->Commit();
	}
	else
	{
		Doc->Touch();
	}
}

FReply SSkEdCanvas::OnDrop(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent)
{
	const TSharedPtr<FSkEdDragOp> Op = DragDropEvent.GetOperationAs<FSkEdDragOp>();
	if (!Op.IsValid() || !Doc.IsValid())
	{
		return FReply::Unhandled();
	}
	bTrashHot = false;
	const FVector2D Local = MyGeometry.AbsoluteToLocal(DragDropEvent.GetScreenSpacePosition());
	const SkEd::Vec2 View{ static_cast<float>(Local.X), static_cast<float>(Local.Y) };
	const SkEd::Vec2 World = SkEd::ViewToWorld(Camera, View);
	const int32 Target = SkEd::HitTestNode(Doc->Graph, World);

	if (Op->DragType == FSkEdDragOp::EType::Totem)
	{
		PlaceNode(Op->Kind, Op->Structure, { World.X - (SkEd::NodeMinWidth + 40.f) * 0.5f, World.Y - 45.f });
		return FReply::Handled();
	}
	SkEd::Floating* Float = Op->DragType == FSkEdDragOp::EType::Floating ? SkEd::FindFloating(Doc->Graph, Op->FloatId) : nullptr;
	if (Op->DragType == FSkEdDragOp::EType::Floating && !Float)
	{
		return FReply::Handled();
	}
	if (IsOverTrash(View))
	{
		if (Float)
		{
			SkEd::RemoveFloating(Doc->Graph, Op->FloatId);
			Doc->Commit();
			Doc->PushToast(TEXT("已移除"));
		}
		return FReply::Handled();
	}
	const bool bAction = Op->DragType == FSkEdDragOp::EType::Action || (Float && Float->Type == 'a');
	if (Target != 0)
	{
		InsertIntoNode(Target, bAction, Op->Structure, Float);
		return FReply::Handled();
	}
	// 空白處：新增或移動懸空刻印
	if (Float)
	{
		Float->X = World.X - ChipWidth * 0.5f;
		Float->Y = World.Y - ChipHeight * 0.5f;
	}
	else if (Op->DragType == FSkEdDragOp::EType::Action)
	{
		SkEd::AddFloatingAction(Doc->Graph, SkEd::MakeAction(Op->Structure, Doc->Catalog), World.X - ChipWidth * 0.5f, World.Y - ChipHeight * 0.5f);
	}
	else
	{
		SkEd::AddFloatingMod(Doc->Graph, SkEd::MakeMod(Op->Structure, Doc->Catalog), World.X - ChipWidth * 0.5f, World.Y - ChipHeight * 0.5f);
	}
	Doc->Commit();
	return FReply::Handled();
}
