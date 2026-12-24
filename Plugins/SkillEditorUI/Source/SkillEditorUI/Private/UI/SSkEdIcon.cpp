#include "UI/SSkEdIcon.h"

#include "UI/SkEdIcons.h"
#include "UI/SkEdPaint.h"
#include "UI/SkEdTip.h"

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
	P.Disc(C, R, Rgb(bGlow || bSelectedNow ? 0xFFE38A : RingRgb, Dim));
	P.Disc(C, R - RingWidth, Rgb(Outer, Dim));
	P.Disc(C - FVector2D(R * 0.08, R * 0.1), (R - RingWidth) * 0.8f, Rgb(InnerRgb, 0.45f * Dim));
	P.Disc(C - FVector2D(R * 0.16, R * 0.2), (R - RingWidth) * 0.5f, Rgb(InnerRgb, 0.5f * Dim));

	const FString Full = Key.Get(FString());
	const FSlateBrush* Brush = Full.IsEmpty() ? nullptr : SkEdUI::FindIconBrush(Full);
	const float IconSize = D * 0.62f;
	P.Next();   // 圖示放到比底圓更高的層，避免同層批次排序把它畫在圓底下面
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
		return FReply::Unhandled();
	}
	if (MakeDragOp)
	{
		return FReply::Handled().DetectDrag(SharedThis(this), EKeys::LeftMouseButton);
	}
	if (OnPressedDelegate.IsBound())
	{
		const FReply R = OnPressedDelegate.Execute(MyGeometry, MouseEvent);
		if (R.IsEventHandled())
		{
			return R;
		}
	}
	if (OnClickedDelegate.IsBound())
	{
		bPressed = true;
		return FReply::Handled().CaptureMouse(SharedThis(this));
	}
	return FReply::Unhandled();
}

FReply SSkEdIcon::OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton || !bPressed)
	{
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
		return FReply::Unhandled();
	}
	const TSharedPtr<FDragDropOperation> Op = MakeDragOp();
	return Op.IsValid() ? FReply::Handled().BeginDragDrop(Op.ToSharedRef()) : FReply::Unhandled();
}
