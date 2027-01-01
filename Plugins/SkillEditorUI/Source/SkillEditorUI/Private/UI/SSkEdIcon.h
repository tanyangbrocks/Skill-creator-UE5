// 圓形圖示徽記（原型的 .ic／.mi／.emb）：金環＋放射漸層底＋圖示貼圖（沒有貼圖時用文字符號頂替）。
// 可選擇性地接受點擊（OnClicked）與按下事件（OnPressed，用來開始拖曳）。
// ⚠️ 尚未編譯。
#pragma once

#include "CoreMinimal.h"
#include "Input/DragAndDrop.h"
#include "Widgets/SLeafWidget.h"

class SSkEdIcon : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SSkEdIcon)
		: _Key(), _Glyph(), _Size(30.f), _Ring(0xC9A24A), _Inner(0x3A5AA8), _Outer(0x0F1D4D), _IconRgb(0xF9E7B0), _RingWidth(2.f), _bGlowHover(true), _bGlass(false), _bHex(false), _bOn(false), _bDim(false), _Tip()
	{}
		// Key／Ring／Inner／bOn／bDim 用屬性：值可以隨文件狀態即時變，不用重建控件
		SLATE_ATTRIBUTE(FString, Key)
		SLATE_ARGUMENT(FString, Glyph)
		SLATE_ARGUMENT(float, Size)
		SLATE_ATTRIBUTE(uint32, Ring)
		SLATE_ATTRIBUTE(uint32, Inner)
		SLATE_ARGUMENT(uint32, Outer)
		SLATE_ARGUMENT(uint32, IconRgb)
		SLATE_ARGUMENT(float, RingWidth)
		SLATE_ARGUMENT(bool, bGlowHover)
		SLATE_ARGUMENT(bool, bGlass)    // 淡藍玻璃：無金環、常駐柔光（原型 #formSel）
		SLATE_ARGUMENT(bool, bHex)      // 六角形徽記（符文用：和刻印的圓形徽記一眼分得出來）；顏色仍由 Ring／Inner／Outer 決定
		SLATE_ATTRIBUTE(bool, bOn)      // 選中：亮金環
		SLATE_ATTRIBUTE(bool, bDim)     // 變暗（例如 MP 已滿）
		SLATE_ARGUMENT(FString, Tip)
		SLATE_EVENT(FSimpleDelegate, OnClicked)
		SLATE_EVENT(FPointerEventHandler, OnPressed)
		// 按住拖動時建立拖放物件（拖刻印用）；回傳 nullptr＝不拖
		SLATE_ARGUMENT(TFunction<TSharedPtr<FDragDropOperation>()>, MakeDragOp)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);


	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override { return FVector2D(Size, Size); }
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnDragDetected(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual void OnMouseEnter(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override { bHover = true; }
	virtual void OnMouseLeave(const FPointerEvent& MouseEvent) override { bHover = false; bPressed = false; }

private:
	TAttribute<FString> Key;
	FString Glyph;
	float Size = 30.f;
	TAttribute<uint32> Ring;
	TAttribute<uint32> Inner;
	TAttribute<bool> bOn;
	TAttribute<bool> bDim;
	TFunction<TSharedPtr<FDragDropOperation>()> MakeDragOp;
	uint32 Outer = 0x0F1D4D;
	uint32 IconRgb = 0xF9E7B0;
	float RingWidth = 2.f;
	bool bGlowHover = true;
	bool bHex = false;
	bool bGlass = false;
	FSimpleDelegate OnClickedDelegate;
	FPointerEventHandler OnPressedDelegate;
	bool bHover = false;
	bool bPressed = false;
};
