#include "UI/SkEdChrome.h"
#include "DiagLog.h"

#include <cmath>

#include "InputCoreTypes.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#include "Model/SkEdStyle.h"
#include "Model/SkEdValidate.h"
#include "UI/SSkEdIcon.h"
#include "UI/SkEdDocument.h"
#include "UI/SkEdDragDrop.h"
#include "UI/SkEdPaint.h"
#include "UI/SkEdTip.h"
#include "UI/SkEdUiBase.h"
#include "Engine/Texture2D.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SDPIScaler.h"
#include "Widgets/Layout/SScaleBox.h"

using namespace SkEdUI;

// ── 玻璃按鈕 ──────────────────────────────────────────────────────

void SSkEdGlassButton::Construct(const FArguments& InArgs)
{
	OnClickedDelegate = InArgs._OnClicked;
	bEnabled = InArgs._bEnabled;
	if (!InArgs._Tip.IsEmpty())
	{
		SetToolTip(MakeTip(InArgs._Tip));
	}
	SetCursor(EMouseCursor::Hand);
	const float R = InArgs._Radius;
	const TAttribute<bool> On = InArgs._bOn;
	// Style A 膠囊按鈕（A_button_pill_normal／hover／pressed_v1，九宮格）：有貼圖就用，取代網頁原型截圖（2027-01-01）
	if (R <= 8.f && SkEdUI::StylePart(TEXT("A_button_pill_normal_v1"), FMargin(0.12f, 0.45f, 0.12f, 0.45f)))
	{
		ChildSlot
		[
			SNew(SBox).WidthOverride(InArgs._Width).HeightOverride(InArgs._Height)
			[
				SNew(SOverlay)
				+ SOverlay::Slot()
				[
					SNew(SDPIScaler).DPIScale(0.35f)
					[
						SNew(SImage).DesiredSizeOverride(FVector2D(1.0, 1.0))
							.Image_Lambda([this, On]() -> const FSlateBrush*
							{
								const FMargin M(0.12f, 0.45f, 0.12f, 0.45f);
								if (bPressed) { if (const FSlateBrush* B = SkEdUI::StylePart(TEXT("A_button_pill_pressed_v1"), M)) { return B; } }
								if (IsHovered() || On.Get(false)) { if (const FSlateBrush* B = SkEdUI::StylePart(TEXT("A_button_pill_hover_v1"), M)) { return B; } }
								return SkEdUI::StylePart(TEXT("A_button_pill_normal_v1"), M);
							})
					]
				]
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
				[
					InArgs._Content.Widget
				]
			]
		];
		SC_EXIT(SkEdExit, "SSkEdGlassButton::Construct", "R_8_f_SkEdUI_StylePart_TEXT_FMargin_0_12f_0_45f_0_12f_0_");
		return;
	}
	// 小圓角方鈕：用原型截的底圖（UIB_Btn／UIB_BtnHover）；大圓角（圓鈕）仍用程式疊層
	if (R <= 8.f && SkEdUI::UiBase(TEXT("UIB_Btn")))
	{
		ChildSlot
		[
			SNew(SBox).WidthOverride(InArgs._Width).HeightOverride(InArgs._Height)
			[
				SNew(SOverlay)
				+ SOverlay::Slot()
				[
					SNew(SDPIScaler).DPIScale(0.5f)
					[
						SNew(SImage).DesiredSizeOverride(FVector2D(1.0, 1.0))
							.Image_Lambda([this, On]() -> const FSlateBrush* { return SkEdUI::UiBase((IsHovered() || On.Get(false)) ? TEXT("UIB_BtnHover") : TEXT("UIB_Btn")); })
							.ColorAndOpacity_Lambda([this]() { return bPressed ? FLinearColor(1.5f, 1.5f, 1.5f, 1.f) : FLinearColor::White; })
					]
				]
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
				[
					InArgs._Content.Widget
				]
			]
		];
		SC_EXIT(SkEdExit, "SSkEdGlassButton::Construct", "R_8_f_SkEdUI_UiBase_TEXT");
		return;
	}
	ChildSlot
	[
		SNew(SBox).WidthOverride(InArgs._Width).HeightOverride(InArgs._Height)
		[
			SNew(SBorder).BorderImage(RoundBrush(R))
				.BorderBackgroundColor_Lambda([this, On]()
				{
					const bool bOn = On.Get(false);
					return bPressed ? Rgb(0xFFFFFF, 0.5f) : (IsHovered() || bOn ? Rgb(0xBED7FF, 0.6f) : Rgb(0xBED7FF, 0.3f));
				})
				.Padding(1.f)
				[
					SNew(SBorder).BorderImage(RoundBrush(R - 1.f))
						.BorderBackgroundColor_Lambda([this]() { return bPressed ? Rgb(0xFFFFFF, 0.22f) : (IsHovered() ? Rgb(0xFFFFFF, 0.16f) : Rgb(0xFFFFFF, 0.08f)); })
						.HAlign(HAlign_Center).VAlign(VAlign_Center)
						[
							InArgs._Content.Widget
						]
				]
		]
	];
}

FReply SSkEdGlassButton::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton || !bEnabled.Get(true))
	{
		SC_EXIT(SkEdExit, "SSkEdGlassButton::OnMouseButtonDown", "MouseEvent_GetEffectingButton_EKeys_LeftMouseButton_bEna");
		return FReply::Unhandled();
	}
	bPressed = true;
	return FReply::Handled().CaptureMouse(SharedThis(this));
}

FReply SSkEdGlassButton::OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton || !bPressed)
	{
		SC_EXIT(SkEdExit, "SSkEdGlassButton::OnMouseButtonUp", "MouseEvent_GetEffectingButton_EKeys_LeftMouseButton_bPre");
		return FReply::Unhandled();
	}
	bPressed = false;
	if (MyGeometry.IsUnderLocation(MouseEvent.GetScreenSpacePosition()))
	{
		OnClickedDelegate.ExecuteIfBound();
	}
	return FReply::Handled().ReleaseMouseCapture();
}

// ── 滑塊開關 ──────────────────────────────────────────────────────

void SSkEdSwitch::Construct(const FArguments& InArgs)
{
	LabelA = InArgs._LabelA;
	LabelB = InArgs._LabelB;
	LabelC = InArgs._LabelC;
	Value = InArgs._Value;
	OnPickDelegate = InArgs._OnPick;
	Knob = static_cast<float>(FMath::Clamp(Value.Get(0), 0, LabelC.IsEmpty() ? 1 : 2));
	SetCursor(EMouseCursor::Hand);
}

int32 SSkEdSwitch::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	FPainter P(AllottedGeometry, OutDrawElements, LayerId);
	const FVector2D S = AllottedGeometry.GetLocalSize();
	const double Now = FSkEdDocument::Now();
	const float Dt = static_cast<float>(FMath::Min(0.05, Now - LastPaint));
	LastPaint = Now;
	const int32 Segs = LabelC.IsEmpty() ? 2 : 3;   // 兩段（圖騰｜刻印）或三段（圖騰｜刻印｜符文）
	const float Target = static_cast<float>(FMath::Clamp(Value.Get(0), 0, Segs - 1));
	Knob += (Target - Knob) * FMath::Min(1.f, Dt / 0.09f);   // 約 0.24 秒滑到位
	if (FMath::Abs(Target - Knob) < 0.002f) Knob = Target;
	const float W = static_cast<float>(S.X), H = static_cast<float>(S.Y);
	const FSlateBrush* TrackB = SkEdUI::UiBase(TEXT("UIB_Switch"));
	const FSlateBrush* KnobB = SkEdUI::UiBase(TEXT("UIB_SwitchKnob"));
	// Style A 頁籤列（A_tab_bar_v1）＋選中膠囊（A_button_pill_hover_v1）：取代網頁原型截圖的石板底與金菱形旋鈕（2027-01-01）
	const FSlateBrush* StyleTab = SkEdUI::StylePart(TEXT("A_tab_bar_v1"));
	const FSlateBrush* StylePill = SkEdUI::StylePart(TEXT("A_button_pill_hover_v1"));
	const bool bStyleA = StyleTab && StylePill;
	const bool bImg = !bStyleA && TrackB && KnobB;
	if (bStyleA)
	{
		P.Round(FVector2D(0.0, 0.0), S, 11.f, Rgb(0x140C34, 0.88f));
		P.Image(FVector2D(0.0, 0.0), S, StyleTab, FLinearColor::White);
	}
	else if (bImg)
	{
		P.ImageHalf(FVector2D(-12.0, -12.0), S + FVector2D(24.0, 24.0), TrackB, FLinearColor::White);
	}
	else
	{
	// 底：金邊暈、深色外框、石板漸層
	P.Round(FVector2D(-3.0, -3.0), S + FVector2D(6.0, 6.0), 12.f, Rgb(0xD8B868, 0.55f));
	P.Round(FVector2D(-2.0, -2.0), S + FVector2D(4.0, 4.0), 11.f, Rgb(0x1D2332));
	P.Round(FVector2D(0.0, 0.0), S, 9.f, Rgb(0x232A3C));
	P.Round(FVector2D(0.0, H * 0.45f), FVector2D(W, H * 0.55f), 9.f, Rgb(0x394259, 0.85f));
	P.Round(FVector2D(0.0, 0.0), FVector2D(W, 6.0), 9.f, Rgb(0x000000, 0.25f));
	}
	// 兩端金菱形
	if (!bStyleA)
	{
	P.TextCentered(FVector2D(5.0, H * 0.5f), TEXT("◆"), Font(8), Rgb(0xD8B868));
	P.TextCentered(FVector2D(W - 5.0, H * 0.5f), TEXT("◆"), Font(8), Rgb(0xD8B868));
	}
	P.Next();
	// 旋鈕
	const float KnobW = (W - 8.f) / static_cast<float>(Segs);                       // 兩段時與原本相同（W/2 − 4）
	const float KnobX = 4.f + Knob * (Segs > 1 ? (W - 8.f - KnobW) / static_cast<float>(Segs - 1) : 0.f);
	if (bStyleA)
	{
		P.Round(FVector2D(KnobX - 2.f, 1.f), FVector2D(KnobW + 4.f, H - 2.f), 12.f, Rgb(0xFF8A4A, 0.20f));   // 橘色暖光
		P.Next();
		const FSlateBrush* TabL = SkEdUI::R5PartSlice(TEXT("A_R5_tab_selected"), 0.f, 0.12f);
		const FSlateBrush* TabM = SkEdUI::R5PartSlice(TEXT("A_R5_tab_selected"), 0.12f, 0.88f);
		const FSlateBrush* TabR = SkEdUI::R5PartSlice(TEXT("A_R5_tab_selected"), 0.88f, 1.f);
		if (TabL && TabM && TabR)
		{
			// 第五輪原圖分離的選中頁籤：左右兩端固定（依高度等比），中段延伸
			const float Th = H - 6.f;
			const float Cap = FMath::Min(KnobW * 0.3f, Th * (475.f * 0.12f) / 66.f);
			P.Image(FVector2D(KnobX, 3.f), FVector2D(Cap, Th), TabL, FLinearColor::White);
			P.Image(FVector2D(KnobX + Cap, 3.f), FVector2D(KnobW - 2.f * Cap, Th), TabM, FLinearColor::White);
			P.Image(FVector2D(KnobX + KnobW - Cap, 3.f), FVector2D(Cap, Th), TabR, FLinearColor::White);
		}
		else
		{
			P.Image(FVector2D(KnobX, 3.f), FVector2D(KnobW, H - 6.f), StylePill, FLinearColor(1.f, 0.78f, 0.55f, 1.f));
		}
	}
	else if (bImg)
	{
		P.Round(FVector2D(KnobX - 2.f, 2.f), FVector2D(KnobW + 4.f, H - 4.f), 8.f, Rgb(0xFFC86E, 0.18f));   // 旋鈕外的暖光
		P.Next();
		P.ImageHalf(FVector2D(KnobX - 6.f, 4.f - 6.f), FVector2D(KnobW + 12.f, H - 8.f + 12.f), KnobB, FLinearColor::White);
	}
	else
	{
	P.Round(FVector2D(KnobX - 2.f, 2.f), FVector2D(KnobW + 4.f, H - 4.f), 8.f, Rgb(0xFFC86E, 0.28f));
	P.Round(FVector2D(KnobX, 4.f), FVector2D(KnobW, H - 8.f), 6.f, Rgb(0x2A3042));
	P.Round(FVector2D(KnobX + 1.f, 5.f), FVector2D(KnobW - 2.f, H - 10.f), 5.f, Rgb(0x6A7590));
	P.Round(FVector2D(KnobX + 1.f, H * 0.5f), FVector2D(KnobW - 2.f, H * 0.5f - 5.f), 5.f, Rgb(0x454E66, 0.9f));
	P.Rect(FVector2D(KnobX + 6.f, H * 0.5f - 2.5f), FVector2D(5.0, 5.0), Rgb(0xD8B868));
	P.Rect(FVector2D(KnobX + KnobW - 11.f, H * 0.5f - 2.5f), FVector2D(5.0, 5.0), Rgb(0xD8B868));
	}
	P.Next();
	// 文字
	const int32 Cur = FMath::Clamp(Value.Get(0), 0, Segs - 1);
	const FString* Labels[3] = { &LabelA, &LabelB, &LabelC };
	for (int32 I = 0; I < Segs; ++I)
	{
		P.TextCentered(FVector2D(W * (static_cast<float>(I) + 0.5f) / static_cast<float>(Segs), H * 0.5f), *Labels[I], Font(15, true), I == Cur ? Rgb(0xFFF1C9) : Rgb(0x8B95AD));
	}
	return P.Layer + 1;
}

FReply SSkEdSwitch::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton)
	{
		SC_EXIT(SkEdExit, "SSkEdSwitch::OnMouseButtonDown", "MouseEvent_GetEffectingButton_EKeys_LeftMouseButton");
		return FReply::Unhandled();
	}
	const FVector2D L = MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition());
	const int32 Segs = LabelC.IsEmpty() ? 2 : 3;
	OnPickDelegate.ExecuteIfBound(FMath::Clamp(FMath::FloorToInt(static_cast<float>(L.X / MyGeometry.GetLocalSize().X * Segs)), 0, Segs - 1));
	return FReply::Handled();
}

// ── 能力點徽記 ────────────────────────────────────────────────────

int32 SSkEdApBadge::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	if (!Doc.IsValid())
	{
		SC_EXIT(SkEdExit, "SSkEdApBadge::OnPaint", "Doc_IsValid");
		return LayerId;
	}
	FPainter P(AllottedGeometry, OutDrawElements, LayerId);
	const FVector2D S = AllottedGeometry.GetLocalSize();
	const float T = static_cast<float>(FSkEdDocument::Now());
	const FVector2D C(S.X * 0.5, 4.0 + 33.5);
	const float R = 33.5f;   // 67px 圓
	// Style A 能力點圓章：紫色火環（A_orb_ring_v2，圓環半徑約佔圖寬 0.40）＋星點；沒有貼圖才退回舊的棕環
	const FSlateBrush* OrbRing = SkEdUI::StylePart(TEXT("A_orb_ring_v2"));
	const FSlateBrush* OrbStars = SkEdUI::StylePart(TEXT("A_orb_stars_v1"));
	if (OrbRing)
	{
		P.Disc(C, R + 10.f, Rgb(0xB060E0, 0.10f));
		P.Disc(C, R + 4.f, Rgb(0xC070D0, 0.16f));
		P.Disc(C, R + 1.f, Rgb(0x4A2A8A));
		P.Disc(C, R, Rgb(0x140A38, 0.9f));
		P.Disc(C - FVector2D(R * 0.15, R * 0.2), R * 0.75f, Rgb(0x6A3FB0, 0.4f));
		// 球內：內盤（A_orb_interior_v2）與格紋（A_orb_grid_v1）。兩張 600×600，圓約佔圖寬 0.78，縮到剛好填滿球
		const float InSz = (R * 2.f) / 0.78f;
		if (const FSlateBrush* OrbIn = SkEdUI::StylePart(TEXT("A_orb_interior_v2"))) { P.Image(C - FVector2D(InSz * 0.5f, InSz * 0.5f), FVector2D(InSz, InSz), OrbIn, FLinearColor(1.f, 1.f, 1.f, 0.85f)); }
		if (const FSlateBrush* OrbGrid = SkEdUI::StylePart(TEXT("A_orb_grid_v1"))) { P.Image(C - FVector2D(InSz * 0.5f, InSz * 0.5f), FVector2D(InSz, InSz), OrbGrid, FLinearColor(1.f, 0.85f, 1.f, 0.55f)); }
		const float Sz = (R + 2.f) / 0.40f;
		P.Image(C - FVector2D(Sz * 0.5f, Sz * 0.5f), FVector2D(Sz, Sz), OrbRing, FLinearColor(0.85f, 0.55f, 1.f, 1.f));
		P.Image(C - FVector2D(Sz * 0.5f, Sz * 0.5f), FVector2D(Sz, Sz), OrbRing, FLinearColor(1.f, 0.7f, 0.5f, 0.55f));
		if (OrbStars) { P.Image(C - FVector2D(R, R), FVector2D(R * 2.f, R * 2.f), OrbStars, FLinearColor(1.f, 1.f, 1.f, 0.55f)); }
		P.Rect(FVector2D(C.X - 0.5, C.Y - R - 10.f), FVector2D(1.f, 2.f * (R + 10.f)), Rgb(0xFFC9A0, 0.35f));   // 十字準星
		P.Rect(FVector2D(C.X - R - 10.f, C.Y - 0.5), FVector2D(2.f * (R + 10.f), 1.f), Rgb(0xFFC9A0, 0.35f));
		// 右下角小加號（A_orb_plus_v2，原本是 A15 技能創建球的「＋」；示意圖的能力點圓章沒有，若看起來多餘就拿掉這一行）
		if (const FSlateBrush* OrbPlus = SkEdUI::StylePart(TEXT("A_orb_plus_v2"))) { P.Image(C + FVector2D(R * 0.62, R * 0.62) - FVector2D(9.0, 9.0), FVector2D(18.0, 18.0), OrbPlus, FLinearColor::White); }
	}
	else
	{
	P.Disc(C, R + 12.f, Rgb(0xFF9A5C, 0.07f));
	P.Disc(C, R + 6.f, Rgb(0xFF9A5C, 0.12f));
	P.Disc(C, R + 3.f, Rgb(0xE08A52));
	P.Disc(C, R, Rgb(0x1A0E3E, 0.78f));
	P.Disc(C - FVector2D(R * 0.15, R * 0.2), R * 0.75f, Rgb(0x6A3FB0, 0.4f));
	}
	// 外環：虛線，24 秒轉一圈（半徑 R+5）
	const float Rot = T * 6.2831853f / 24.f;
	for (int K = 0; K < 36; ++K)
	{
		const float A0 = Rot + static_cast<float>(K) / 36.f * 6.2831853f;
		TArray<FVector2f> Seg = { FVector2f(C.X + (R + 5.f) * std::cos(A0), C.Y + (R + 5.f) * std::sin(A0)), FVector2f(C.X + (R + 5.f) * std::cos(A0 + 0.09f), C.Y + (R + 5.f) * std::sin(A0 + 0.09f)) };
		P.Lines(Seg, Rgb(0xFFC9A0, 0.6f), 1.f);
	}
	P.TextCentered(C - FVector2D(0.0, 3.0), FString::FromInt(SkEd::TotalAp(Doc->Graph, Doc->Catalog)), Font(23, true), Rgb(0xFFF2DC));
	P.TextCentered(C + FVector2D(0.0, 18.0), TEXT("能力點"), Font(9), Rgb(0xF4C7A0));
	// 「最高解鎖」改由面板放在圓章右側（示意圖排法），這裡只畫圓章
	return P.Layer + 1;
}

// ── 霧面 ──────────────────────────────────────────────────────────

int32 SSkEdFog::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	// 原型 #right::before 的底：linear-gradient(90deg, rgba(235,244,255,0) 0%, rgba(220,234,255,.3) 28%, rgba(210,228,255,.42) 100%)，再乘左側 30% 的漸隱遮罩
	const FVector2D S = AllottedGeometry.GetLocalSize();
	auto C = [](uint8 R, uint8 G, uint8 B, float A) { return FLinearColor::FromSRGBColor(FColor(R, G, B, 255)).CopyWithNewOpacity(A); };
	TArray<FSlateGradientStop> Stops;
	Stops.Add(FSlateGradientStop(FVector2D(0.0, 0.0), C(240, 230, 255, 0.f)));
	Stops.Add(FSlateGradientStop(FVector2D(S.X * 0.14, 0.0), C(228, 214, 250, 0.14f)));
	Stops.Add(FSlateGradientStop(FVector2D(S.X * 0.28, 0.0), C(222, 208, 248, 0.30f)));
	Stops.Add(FSlateGradientStop(FVector2D(S.X, 0.0), C(214, 198, 244, 0.40f)));
	FSlateDrawElement::MakeGradient(OutDrawElements, LayerId, AllottedGeometry.ToPaintGeometry(), Stops, Orient_Vertical);
	return LayerId + 1;
}

int32 SSkEdGradFill::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	if (!Mat.Init(TEXT("/Game/VFX/M_UI_GradPanel.M_UI_GradPanel")))
	{
		SC_EXIT(SkEdExit, "SSkEdGradFill::OnPaint", "Mat_Init_TEXT");
		return LayerId;
	}
	const FVector2D S = AllottedGeometry.GetLocalSize();
	const uint32 Ca = ColorFn ? ColorFn() : A, Cb = ColorFn ? Ca : B, Cc = ColorFn ? Ca : C;
	Mat.Color(TEXT("ColorA"), Rgb(Ca));
	Mat.Color(TEXT("ColorB"), Rgb(Cb));
	Mat.Color(TEXT("ColorC"), Rgb(Cc));
	Mat.Scalar(TEXT("Angle"), Angle);
	Mat.Scalar(TEXT("MidPos"), MidPos);
	Mat.Scalar(TEXT("SizeX"), static_cast<float>(S.X));
	Mat.Scalar(TEXT("SizeY"), static_cast<float>(S.Y));
	Mat.Scalar(TEXT("Radius"), Radius);
	Mat.Scalar(TEXT("Grain"), Grain);
	Mat.Scalar(TEXT("Bevel"), Bevel);
	Mat.Scalar(TEXT("AlphaA"), AlphaA * Dim);
	Mat.Scalar(TEXT("AlphaC"), AlphaC * Dim);
	FPainter P(AllottedGeometry, OutDrawElements, LayerId);
	P.Image(FVector2D(0.0, 0.0), S, Mat.Get(), FLinearColor::White);
	return LayerId + 1;
}

int32 SSkEdInsetFx::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	if (!Mat.Init(TEXT("/Game/VFX/M_UI_InnerShadow.M_UI_InnerShadow")))
	{
		SC_EXIT(SkEdExit, "SSkEdInsetFx::OnPaint", "Mat_Init_TEXT");
		return LayerId;
	}
	const FVector2D S = AllottedGeometry.GetLocalSize();
	Mat.Color(TEXT("ShadeColor"), Rgb(0x1A0008));
	Mat.Color(TEXT("LightColor"), FLinearColor::White);
	Mat.Scalar(TEXT("ShadeAlpha"), ShadeAlpha);
	Mat.Scalar(TEXT("LightAlpha"), LightAlpha);
	Mat.Scalar(TEXT("SizeX"), static_cast<float>(S.X));
	Mat.Scalar(TEXT("SizeY"), static_cast<float>(S.Y));
	Mat.Scalar(TEXT("Radius"), Radius);
	Mat.Scalar(TEXT("Depth"), Depth);
	Mat.Scalar(TEXT("Offset"), -2.f);
	FPainter P(AllottedGeometry, OutDrawElements, LayerId);
	P.Image(FVector2D(0.0, 0.0), S, Mat.Get(), FLinearColor::White);
	return LayerId + 1;
}

int32 SSkEdVGradient::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const FVector2D S = AllottedGeometry.GetLocalSize();
	auto C = [](uint8 R, uint8 G, uint8 B, float A) { return FLinearColor::FromSRGBColor(FColor(R, G, B, 255)).CopyWithNewOpacity(A); };
	TArray<FSlateGradientStop> Stops;
	Stops.Add(FSlateGradientStop(FVector2D(0.0, 0.0), C(58, 34, 128, 0.64f)));
	Stops.Add(FSlateGradientStop(FVector2D(0.0, S.Y * 0.45), C(34, 20, 88, 0.64f)));
	Stops.Add(FSlateGradientStop(FVector2D(0.0, S.Y), C(18, 10, 56, 0.74f)));
	FSlateDrawElement::MakeGradient(OutDrawElements, LayerId, AllottedGeometry.ToPaintGeometry(), Stops, Orient_Horizontal);
	return LayerId + 1;
}

// ── 邊緣頁籤 ──────────────────────────────────────────────────────

void SSkEdEdgeTab::Construct(const FArguments& InArgs)
{
	bFlipped = InArgs._bFlipped;
	OnClickedDelegate = InArgs._OnClicked;
	if (!InArgs._Tip.IsEmpty())
	{
		SetToolTip(MakeTip(InArgs._Tip));
	}
	SetCursor(EMouseCursor::Hand);
}

int32 SSkEdEdgeTab::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	FPainter P(AllottedGeometry, OutDrawElements, LayerId);
	const FVector2D S = AllottedGeometry.GetLocalSize();
	// 只有右側圓角：左邊疊一塊方的蓋掉圓角
	P.Round(FVector2D(0.0, 0.0), S, 12.f, Rgb(0xFFFFFF, bHover ? 0.5f : 0.35f));
	P.Rect(FVector2D(0.0, 0.0), FVector2D(12.0, S.Y), Rgb(0xFFFFFF, bHover ? 0.32f : 0.18f));
	P.Round(FVector2D(1.0, 1.0), S - FVector2D(2.0, 2.0), 11.f, Rgb(0xFFFFFF, bHover ? 0.32f : 0.18f));
	P.Next();
	const bool bFlip = bFlipped.Get(false);
	P.TextCentered(S * 0.5, bFlip ? TEXT("»") : TEXT("«"), Font(16, true), Rgb(0xFFFFFF));
	return P.Layer + 1;
}

FReply SSkEdEdgeTab::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton)
	{
		SC_EXIT(SkEdExit, "SSkEdEdgeTab::OnMouseButtonDown", "MouseEvent_GetEffectingButton_EKeys_LeftMouseButton");
		return FReply::Unhandled();
	}
	OnClickedDelegate.ExecuteIfBound();
	return FReply::Handled();
}

// ── 清單方塊 ──────────────────────────────────────────────────────

// 圖騰磚的圖示：第五輪原圖分離的圖騰（常態／選中，滑過或按下顯示選中）載得到就用，否則退回原本的金環加線稿圖示
TSharedRef<SWidget> SSkEdTile::MakeTileIcon(const FArguments& InArgs, EStyle St, uint32 Ring, uint32 Inner, uint32 Outer)
{
	if (St == EStyle::Totem)
	{
		if (const TCHAR* Name = SkEdUI::R5TotemName(InArgs._IconKey))
		{
			float AspN = 1.f, AspS = 1.f;
			const FString NameSel = FString(Name) + TEXT("_selected");
			const FSlateBrush* BN = SkEdUI::R5Part(Name, &AspN);
			const FSlateBrush* BS = SkEdUI::R5Part(*NameSel, &AspS);
			if (BN && BS)
			{
				const float H = 58.f;
				return SNew(SBox).WidthOverride(H * FMath::Max(AspN, AspS)).HeightOverride(H)
					[
						SNew(SScaleBox).Stretch(EStretch::ScaleToFit)
						[
							SNew(SImage).Image_Lambda([this, BN, BS]() { return (!bLocked && (bPressed || IsHovered())) ? BS : BN; })
								.ColorAndOpacity_Lambda([this]() { return bLocked ? FLinearColor(1.f, 1.f, 1.f, 0.45f) : FLinearColor::White; })
						]
					];
			}
		}
	}
	return SNew(SSkEdIcon).Key(InArgs._IconKey).Glyph(InArgs._Glyph).Size(InArgs._IconSize)
		.Ring(Ring).Inner(Inner).Outer(Outer).IconRgb(0xFFF8E0).bGlowHover(false).bDim(bLocked).bHex(St == EStyle::Rune);
}

void SSkEdTile::Construct(const FArguments& InArgs)
{
	LabelText = InArgs._Label;
	OnClickDelegate = InArgs._OnClick;
	MakeDragOpDelegate = InArgs._MakeDragOp;
	bLocked = InArgs._bLocked;
	if (!InArgs._Tip.IsEmpty())
	{
		SetToolTip(MakeTip(InArgs._Tip));
	}
	const EStyle St = InArgs._Style;
	const uint32 Grp = InArgs._Group;
	uint32 Edge, Fill, Ring, Inner, Outer;
	switch (St)
	{
	case EStyle::Action: Edge = 0xFFF4DC; Fill = 0x4A1A26; Ring = 0xFFF4DC; Inner = 0xFFB78A; Outer = 0x7D1620; break;
	case EStyle::Flow: Edge = 0xD8B868; Fill = 0x0C3844; Ring = 0xD8B868; Inner = 0x6FE0C8; Outer = 0x0F4A58; break;
	case EStyle::Calc: Edge = 0x4DE2FF; Fill = 0x0C2A44; Ring = 0x4DE2FF; Inner = 0x2F8FB5; Outer = 0x0A2A4A; break;
	case EStyle::Mod:
	case EStyle::Rune:   // 符文與修飾同樣用主題色（Group）當邊與底；徽記改成六角形（見下面的 SSkEdIcon.bHex）
		Edge = Grp; Fill = ((((Grp >> 16) & 0xFF) * 4 / 10 + 0x0A * 6 / 10) << 16) | ((((Grp >> 8) & 0xFF) * 4 / 10 + 0x14 * 6 / 10) << 8) | (((Grp & 0xFF) * 4 / 10 + 0x32 * 6 / 10));
		Ring = Grp; Inner = Grp; Outer = 0x0B1640; break;
	default: Edge = 0x8A96B4; Fill = 0x586480; Ring = 0xC9A24A; Inner = Grp; Outer = 0x0B1640; break;   // 圖騰磚：灰藍金屬牌（原型 .pitem 150deg #8c96ac→#667189→#465069）
	}
	const float Dim = bLocked ? 0.5f : 1.f;
	TSharedRef<SWidget> FillWidget = SNullWidget::NullWidget;
	if (St == EStyle::Action)
	{
		FillWidget = SNew(SSkEdGradFill).A(0x7D1620).B(0x5A1A26).C(0x28101E).Angle(160.f).MidPos(0.5f).Radius(9.f).Grain(0.06f).AlphaA(0.7f).AlphaC(0.75f).Dim(Dim);
	}
	else if (St == EStyle::Flow)
	{
		FillWidget = SNew(SSkEdGradFill).A(0x0F4A58).B(0x0C3844).C(0x0A1E2C).Angle(160.f).MidPos(0.5f).Radius(9.f).Grain(0.06f).AlphaA(0.7f).AlphaC(0.75f).Dim(Dim);
	}
	else if (St == EStyle::Totem)
	{
		FillWidget = SNew(SSkEdGradFill).A(0x8C96AC).B(0x667189).C(0x465069).Angle(150.f).MidPos(0.42f).Radius(9.f).Grain(0.14f).Dim(Dim);
	}
	const bool bImg = (St == EStyle::Totem || St == EStyle::Action || St == EStyle::Flow)
		&& SkEdUI::UiBase(St == EStyle::Action ? TEXT("UIB_TileAct") : St == EStyle::Flow ? TEXT("UIB_TileFlow") : TEXT("UIB_Tile")) != nullptr;
	if (bImg) { FillWidget = SNullWidget::NullWidget; }
	TSharedRef<SWidget> Body =
		SNew(SBox).MinDesiredHeight(bImg ? 84.f : 92.f)
		[
		SNew(SBorder).BorderImage(RoundBrush(10.f))
			.BorderBackgroundColor_Lambda([this, Edge, Dim, St, bImg]() { if (bImg) { return FLinearColor(0.f, 0.f, 0.f, 0.f); } return Rgb((IsHovered() && !bLocked && St == EStyle::Totem) ? 0xE8D28A : Edge, (IsHovered() && !bLocked ? 0.95f : 0.6f) * Dim); })
			.Padding(1.f)
			[
				SNew(SBorder).BorderImage(RoundBrush(9.f)).BorderBackgroundColor(Rgb(Fill, (St == EStyle::Totem || St == EStyle::Action || St == EStyle::Flow) ? 0.f : 0.85f * Dim)).Padding(0.f)
				[
					SNew(SOverlay)
					+ SOverlay::Slot()
					[
						FillWidget
					]
					+ SOverlay::Slot().Padding(FMargin(4.f, 12.f, 4.f, 8.f))
					[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
					[
						MakeTileIcon(InArgs, St, Ring, Inner, Outer)
					]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 6.f, 0.f, 0.f)
					[
						SNew(STextBlock).Text(FText::FromString(InArgs._Label)).Font(Font(12))
							.ColorAndOpacity(FSlateColor(Rgb(0xE8EEFF, Dim))).Justification(ETextJustify::Center).AutoWrapText(true)
					]
				]
				]
			]
		];
	if (bImg)
	{
		ChildSlot
		[
			SNew(SOverlay)
			+ SOverlay::Slot()
			[
				// Style A 圖騰格：深紫圓角方塊＋橘邊＋右上如意頭（取代網頁原型的灰色截圖底；找不到如意頭貼圖才退回舊底圖）
				SNew(SBox).Visibility(SkEdUI::StylePart(TEXT("A_rep_ruyi_corner_v1")) ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed)
				[
					SNew(SOverlay)
					+ SOverlay::Slot()
					[
						SNew(SBorder).BorderImage(RoundBrush(11.f))
							.BorderBackgroundColor_Lambda([this, St]()
							{
								const uint32 Col = St == EStyle::Flow ? 0x4FD6E8 : 0xF08A3C;   // 流程格青、其餘橘
								const float A = bLocked ? 0.25f : bPressed ? 1.f : IsHovered() ? 0.95f : 0.62f;
								return Rgb(Col, A);
							})
							.Padding(1.5f)
						[
							SNew(SBorder).BorderImage(RoundBrush(10.f))
								.BorderBackgroundColor_Lambda([this]() { return bLocked ? Rgb(0x120B2A, 0.85f) : bPressed ? Rgb(0x2A1A5A, 0.96f) : IsHovered() ? Rgb(0x261650, 0.95f) : Rgb(0x1A1040, 0.92f); })
						]
					]
					+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(FMargin(0.f, -7.f, 2.f, 0.f))
					[
						SNew(SBox).WidthOverride(46.f).HeightOverride(46.f / FMath::Max(0.1f, SkEdUI::BrushAspect(SkEdUI::StylePart(TEXT("A_rep_ruyi_corner_v1")))))
						[
							SNew(SImage).Image(SkEdUI::StylePart(TEXT("A_rep_ruyi_corner_v1"))).ColorAndOpacity_Lambda([this]() { return bLocked ? FLinearColor(1.f, 1.f, 1.f, 0.35f) : FLinearColor::White; })
						]
					]
				]
			]
			+ SOverlay::Slot()
			[
				SNew(SBox).Visibility(SkEdUI::StylePart(TEXT("A_rep_ruyi_corner_v1")) ? EVisibility::Collapsed : EVisibility::SelfHitTestInvisible)
				[
				SNew(SDPIScaler).DPIScale(0.5f)   // 2x 底圖：以 0.5 倍繪製，九宮格邊界才是 CSS 原尺寸
				[
				SNew(SImage).DesiredSizeOverride(FVector2D(1.0, 1.0))
					.Image_Lambda([this, St]() -> const FSlateBrush*
					{
						if (St == EStyle::Action) { SC_EXIT(SkEdExit, "SSkEdTile::Construct", "St_EStyle_Action"); return SkEdUI::UiBase(TEXT("UIB_TileAct")); }
						if (St == EStyle::Flow) { SC_EXIT(SkEdExit, "SSkEdTile::Construct", "St_EStyle_Flow"); return SkEdUI::UiBase(TEXT("UIB_TileFlow")); }
						return SkEdUI::UiBase(bLocked ? TEXT("UIB_TileLock") : bPressed ? TEXT("UIB_TilePress") : IsHovered() ? TEXT("UIB_TileHover") : TEXT("UIB_Tile"));
					})
					.ColorAndOpacity_Lambda([this]() { return bLocked ? FLinearColor(1.f, 1.f, 1.f, 0.5f) : FLinearColor::White; })
				]
				]
			]
			+ SOverlay::Slot().Padding(FMargin(8.f, 8.f, 8.f, 10.f))
			[
				Body
			]
		];
	}
	else
	{
		ChildSlot[Body];
	}
}

FReply SSkEdTile::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (bLocked || MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton)
	{
		SC_EXIT(SkEdExit, "SSkEdTile::OnMouseButtonDown", "bLocked_MouseEvent_GetEffectingButton_EKeys_LeftMouseBut");
		return FReply::Unhandled();
	}
	bPressed = true;
	return FReply::Handled().DetectDrag(SharedThis(this), EKeys::LeftMouseButton);
}

FReply SSkEdTile::OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (bLocked || !bPressed || MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton)
	{
		SC_EXIT(SkEdExit, "SSkEdTile::OnMouseButtonUp", "bLocked_bPressed_MouseEvent_GetEffectingButton_EKeys_Lef");
		return FReply::Unhandled();
	}
	bPressed = false;
	OnClickDelegate.ExecuteIfBound();
	return FReply::Handled();
}

FReply SSkEdTile::OnDragDetected(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	bPressed = false;
	if (bLocked || !MakeDragOpDelegate.IsBound())
	{
		SC_EXIT(SkEdExit, "SSkEdTile::OnDragDetected", "bLocked_MakeDragOpDelegate_IsBound");
		return FReply::Unhandled();
	}
	const TSharedPtr<FDragDropOperation> Op = MakeDragOpDelegate.Execute();
	return Op.IsValid() ? FReply::Handled().BeginDragDrop(Op.ToSharedRef()) : FReply::Unhandled();
}

// ── 放下區 ────────────────────────────────────────────────────────

void SSkEdDropZone::Construct(const FArguments& InArgs)
{
	OnDeleteDelegate = InArgs._OnDelete;
	ChildSlot[InArgs._Content.Widget];
}

FReply SSkEdDropZone::OnDragOver(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent)
{
	const TSharedPtr<FSkEdDragOp> Op = DragDropEvent.GetOperationAs<FSkEdDragOp>();
	const bool bDeletable = Op.IsValid() && (Op->DragType == FSkEdDragOp::EType::Floating || Op->DragType == FSkEdDragOp::EType::PlacedAction || Op->DragType == FSkEdDragOp::EType::PlacedMod);
	return bDeletable ? FReply::Handled() : FReply::Unhandled();
}

FReply SSkEdDropZone::OnDrop(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent)
{
	const TSharedPtr<FSkEdDragOp> Op = DragDropEvent.GetOperationAs<FSkEdDragOp>();
	if (!Op.IsValid())
	{
		SC_EXIT(SkEdExit, "SSkEdDropZone::OnDrop", "Op_IsValid");
		return FReply::Unhandled();
	}
	return OnDeleteDelegate.IsBound() && OnDeleteDelegate.Execute(*Op) ? FReply::Handled() : FReply::Unhandled();
}
