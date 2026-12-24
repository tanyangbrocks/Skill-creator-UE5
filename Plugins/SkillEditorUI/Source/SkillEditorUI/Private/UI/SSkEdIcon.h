// 圓形圖示徽記（原型的 .ic／.mi／.emb）：金環＋放射漸層底＋圖示貼圖（沒有貼圖時用文字符號頂替）。
// 可選擇性地接受點擊（OnClicked）與按下事件（OnPressed，用來開始拖曳）。
// ⚠️ 尚未編譯。
#pragma once

#include "CoreMinimal.h"
#include "Widgets/SLeafWidget.h"

class SSkEdIcon : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SSkEdIcon)
		: _Key(), _Glyph(), _Size(30.f), _Ring(0xC9A24A), _Inner(0x3A5AA8), _Outer(0x0F1D4D), _IconRgb(0xF9E7B0), _RingWidth(2.f), _bGlowHover(true), _Tip()
	{}
		SLATE_ARGUMENT(FString, Key)
		SLATE_ARGUMENT(FString, Glyph)
		SLATE_ARGUMENT(float, Size)
		SLATE_ARGUMENT(uint32, Ring)
		SLATE_ARGUMENT(uint32, Inner)
		SLATE_ARGUMENT(uint32, Outer)
		SLATE_ARGUMENT(uint32, IconRgb)
		SLATE_ARGUMENT(float, RingWidth)
		SLATE_ARGUMENT(bool, bGlowHover)
		SLATE_ARGUMENT(FString, Tip)
		SLATE_EVENT(FSimpleDelegate, OnClicked)
		SLATE_EVENT(FPointerEventHandler, OnPressed)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	void SetKey(const FString& InKey) { Key = InKey; Invalidate(EInvalidateWidgetReason::Paint); }
	void SetRing(uint32 InRing) { Ring = InRing; Invalidate(EInvalidateWidgetReason::Paint); }

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override { return FVector2D(Size, Size); }
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual void OnMouseEnter(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override { bHover = true; }
	virtual void OnMouseLeave(const FPointerEvent& MouseEvent) override { bHover = false; bPressed = false; }

private:
	FString Key;
	FString Glyph;
	float Size = 30.f;
	uint32 Ring = 0xC9A24A;
	uint32 Inner = 0x3A5AA8;
	uint32 Outer = 0x0F1D4D;
	uint32 IconRgb = 0xF9E7B0;
	float RingWidth = 2.f;
	bool bGlowHover = true;
	FSimpleDelegate OnClickedDelegate;
	FPointerEventHandler OnPressedDelegate;
	bool bHover = false;
	bool bPressed = false;
};
