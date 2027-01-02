#include "UI/SSkEdIcon.h"
#include "DiagLog.h"

#include "UI/SkEdIcons.h"
#include "UI/SkEdPaint.h"
#include "UI/SkEdTip.h"
#include "UI/SkEdUiBase.h"

void SSkEdIcon::Construct(const FArguments& InArgs)
{
	Key = InArgs._Key;
	Glyph = InArgs._Glyph;
	Size = InArgs._Size;
	Ring = InArgs._Ring;
	Inner = InArgs._Inner;
	bOn = InArgs._bOn;
	bDim = InArgs._bDim;
	MakeDragOp = InArgs._MakeDragOp;
	Outer = InArgs._Outer;
	IconRgb = InArgs._IconRgb;
	RingWidth = InArgs._RingWidth;
	bGlowHover = InArgs._bGlowHover;
	bGlass = InArgs._bGlass;
	bHex = InArgs._bHex;
	OnClickedDelegate = InArgs._OnClicked;
	OnPressedDelegate = InArgs._OnPressed;
	if (!InArgs._Tip.IsEmpty())
	{
		SetToolTip(SkEdUI::MakeTip(InArgs._Tip));
	}
	if (OnClickedDelegate.IsBound() || OnPressedDelegate.IsBound() || MakeDragOp)
	{
		SetCursor(EMouseCursor::Hand);
	}
}

int32 SSkEdIcon::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	using namespace SkEdUI;
	const ESlateDrawEffect Effect = ShouldBeEnabled(bParentEnabled) ? ESlateDrawEffect::None : ESlateDrawEffect::DisabledEffect;
	FPainter P(AllottedGeometry, OutDrawElements, LayerId, Effect);
	const FVector2D Local = AllottedGeometry.GetLocalSize();
	const float D = static_cast<float>(FMath::Min(Local.X, Local.Y));
	const FVector2D C(Local.X * 0.5, Local.Y * 0.5);
	const float R = D * 0.5f;
	const bool bGlow = bGlowHover && (bHover || bPressed);
	const bool bSelectedNow = bOn.Get(false);
	const float Dim = bDim.Get(false) ? 0.35f : 1.f;
	const uint32 RingRgb = Ring.Get(0xC9A24A);
	const uint32 InnerRgb = Inner.Get(0x3A5AA8);

	if (bGlass)
	{
		// 原型 #formSel：radial-gradient(rgba(210,230,255,.75) → rgba(96,140,235,.7) 65% → rgba(60,90,200,.7))、
		// box-shadow 0 0 16px rgba(150,200,255,.75)（hover 22px）、白色 20px 圖示、沒有金環
		const float Boost = (bHover || bPressed) ? 1.35f : 1.f;
		P.Disc(C, R + 9.f * Boost, Rgb(0x96C8FF, 0.10f));
		P.Disc(C, R + 6.f * Boost, Rgb(0x96C8FF, 0.16f));
		P.Disc(C, R + 3.f * Boost, Rgb(0x96C8FF, 0.26f));
		P.Disc(C, R, Rgb(0x3C5AC8, 0.85f));
		P.Disc(C, R * 0.82f, Rgb(0x608CEB, 0.85f));
		P.Disc(C - FVector2D(R * 0.14, R * 0.18), R * 0.55f, Rgb(0xD2E6FF, 0.55f));
		P.Disc(C - FVector2D(R * 0.2, R * 0.26), R * 0.28f, Rgb(0xFFFFFF, 0.35f));
		const FString GKey = Key.Get(FString());
		const FSlateBrush* GBrush = GKey.IsEmpty() ? nullptr : SkEdUI::FindIconBrush(GKey);
		P.Next();
		if (GBrush)
		{
			const float GS = D * 0.62f;
			P.Image(C - FVector2D(GS * 0.5f, GS * 0.5f), FVector2D(GS, GS), GBrush, Rgb(0xFFFFFF));
		}
		else
		{
			P.TextCentered(C, SkEdUI::GlyphFallback(GKey, Glyph), Font(FMath::RoundToInt(D * 0.5f), true), Rgb(0xFFFFFF));
		}
		SC_EXIT(SkEdExit, "SSkEdIcon::OnPaint", "bGlass");
		return P.Layer + 1;
	}
	// 外暈（滑過時發亮）
	if (bGlow)
	{
		P.Disc(C, R + 5.f, Rgb(0xFFE38A, 0.18f));
		P.Disc(C, R + 2.5f, Rgb(0xFFE38A, 0.3f));
	}
	// 金環與底（放射漸層用三個同心圓近似：外圈深、往左上偏亮）
	if (bSelectedNow)
	{
		P.Disc(C, R + 3.f, Rgb(0xFFE38A, 0.35f * Dim));
	}
	if (bHex)
	{
		// 六角形符文徽記：外框色 → 深色底 → 偏亮的內芯（同心六角形）；尖頂六角形的上下比左右長，所以半徑取 R（上下頂點貼齊）
		if (bGlow)
		{
			P.HexFill(C, R + 3.f, Rgb(0xFFE38A, 0.28f));
			P.Next();
		}
		P.HexFill(C, R, Rgb(bGlow || bSelectedNow ? 0xFFE38A : RingRgb, Dim));
		P.Next();
		P.HexFill(C, R - RingWidth - 0.5f, Rgb(Outer, Dim));
		P.Next();
		P.HexFill(C - FVector2D(R * 0.05, R * 0.07), (R - RingWidth) * 0.66f, Rgb(InnerRgb, 0.42f * Dim));
	}
	else
	{
		P.Disc(C, R, Rgb(bGlow || bSelectedNow ? 0xFFE38A : RingRgb, Dim));
		P.Disc(C, R - RingWidth, Rgb(Outer, Dim));
		P.Disc(C - FVector2D(R * 0.08, R * 0.1), (R - RingWidth) * 0.8f, Rgb(InnerRgb, 0.45f * Dim));
		P.Disc(C - FVector2D(R * 0.16, R * 0.2), (R - RingWidth) * 0.5f, Rgb(InnerRgb, 0.5f * Dim));
	}

	const FString Full = Key.Get(FString());
	const FSlateBrush* Brush = Full.IsEmpty() ? nullptr : SkEdUI::FindIconBrush(Full);
	const float IconSize = D * 0.62f;
	P.Next();   // 圖示放到比底圓更高的層，避免同層批次排序把它畫在圓底下面
	if (const TCHAR* R5Name = SkEdUI::R5TotemName(Full))
	{
		// 第五輪原圖分離的圖騰圖案（取代線稿圖示）：依可見範圍等比放進圓內，外圈沿用上面的圓章
		float Asp = 1.f;
		if (const FSlateBrush* R5 = SkEdUI::R5Part(R5Name, &Asp))
		{
			const float Box = D * 0.78f;
			const FVector2D Sz = Asp >= 1.f ? FVector2D(Box, Box / Asp) : FVector2D(Box * Asp, Box);
			P.Image(C - Sz * 0.5, Sz, R5, Rgb(0xFFFFFF, Dim));
			SC_EXIT(SkEdExit, "SSkEdIcon::OnPaint", "const_FSlateBrush_R5_SkEdUI_R5Part_R5Name_Asp");
			return P.Layer + 1;
		}
	}
	if (Brush)
	{
		P.Image(C - FVector2D(IconSize * 0.5f, IconSize * 0.5f), FVector2D(IconSize, IconSize), Brush, Rgb(IconRgb, Dim));
	}
	else
	{
		const FString Shown = SkEdUI::GlyphFallback(Full, Glyph);
		P.TextCentered(C, Shown, Font(FMath::RoundToInt(D * (Shown.Len() <= 1 ? 0.5f : 0.38f)), true), Rgb(IconRgb, Dim));
	}
	return P.Layer + 1;
}

FReply SSkEdIcon::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton)
	{
		SC_EXIT(SkEdExit, "SSkEdIcon::OnMouseButtonDown", "MouseEvent_GetEffectingButton_EKeys_LeftMouseButton");
		return FReply::Unhandled();
	}
	if (MakeDragOp)
	{
		SC_EXIT(SkEdExit, "SSkEdIcon::OnMouseButtonDown", "MakeDragOp");
		return FReply::Handled().DetectDrag(SharedThis(this), EKeys::LeftMouseButton);
	}
	if (OnPressedDelegate.IsBound())
	{
		const FReply R = OnPressedDelegate.Execute(MyGeometry, MouseEvent);
		if (R.IsEventHandled())
		{
			SC_EXIT(SkEdExit, "SSkEdIcon::OnMouseButtonDown", "R_IsEventHandled");
			return R;
		}
	}
	if (OnClickedDelegate.IsBound())
	{
		bPressed = true;
		SC_EXIT(SkEdExit, "SSkEdIcon::OnMouseButtonDown", "OnClickedDelegate_IsBound");
		return FReply::Handled().CaptureMouse(SharedThis(this));
	}
	return FReply::Unhandled();
}

FReply SSkEdIcon::OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton || !bPressed)
	{
		SC_EXIT(SkEdExit, "SSkEdIcon::OnMouseButtonUp", "MouseEvent_GetEffectingButton_EKeys_LeftMouseButton_bPre");
		return FReply::Unhandled();
	}
	bPressed = false;
	const bool bInside = MyGeometry.IsUnderLocation(MouseEvent.GetScreenSpacePosition());
	if (bInside)
	{
		OnClickedDelegate.ExecuteIfBound();
	}
	return FReply::Handled().ReleaseMouseCapture();
}

FReply SSkEdIcon::OnDragDetected(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (!MakeDragOp)
	{
		SC_EXIT(SkEdExit, "SSkEdIcon::OnDragDetected", "MakeDragOp");
		return FReply::Unhandled();
	}
	const TSharedPtr<FDragDropOperation> Op = MakeDragOp();
	return Op.IsValid() ? FReply::Handled().BeginDragDrop(Op.ToSharedRef()) : FReply::Unhandled();
}
