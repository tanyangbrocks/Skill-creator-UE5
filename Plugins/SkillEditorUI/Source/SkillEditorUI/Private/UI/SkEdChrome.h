// 面板外框用的自繪控件：玻璃按鈕、石板滑塊開關、能力點徽記、右側霧面、清單方塊、收合頁籤、放下區。
// 尺寸與配色來自 docs/網頁原型/template.html（行號見各類別註解）。
// ⚠️ 尚未編譯。
#pragma once

#include "CoreMinimal.h"
#include "UI/SkEdMaterial.h"
#include "Input/DragAndDrop.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SLeafWidget.h"

class FSkEdDocument;
class FSkEdDragOp;

// 原型 .iconbtn／button：半透明玻璃底、細白邊的小按鈕（內容放文字或圖示）
class SSkEdGlassButton : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SSkEdGlassButton) : _Width(34.f), _Height(30.f), _Radius(5.f), _bEnabled(true), _bOn(false), _Tip() {}
		SLATE_ARGUMENT(float, Width)
		SLATE_ARGUMENT(float, Height)
		SLATE_ARGUMENT(float, Radius)
		SLATE_ATTRIBUTE(bool, bEnabled)
		SLATE_ATTRIBUTE(bool, bOn)
		SLATE_ARGUMENT(FString, Tip)
		SLATE_EVENT(FSimpleDelegate, OnClicked)
		SLATE_DEFAULT_SLOT(FArguments, Content)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;

private:
	FSimpleDelegate OnClickedDelegate;
	TAttribute<bool> bEnabled;
	bool bPressed = false;
};

// 原型 .sw：深色石板底、金色菱形、旋鈕滑動的兩段式開關（圖騰／刻印）
class SSkEdSwitch : public SLeafWidget
{
public:
	DECLARE_DELEGATE_OneParam(FOnPick, int32)
	SLATE_BEGIN_ARGS(SSkEdSwitch) {}
		SLATE_ARGUMENT(FString, LabelA)
		SLATE_ARGUMENT(FString, LabelB)
		SLATE_ARGUMENT(FString, LabelC)   // 有填就是三段開關（圖騰｜刻印｜符文）；沒填＝兩段
		SLATE_ATTRIBUTE(int32, Value)
		SLATE_EVENT(FOnPick, OnPick)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(240.0, 40.0); }
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;

private:
	FString LabelA, LabelB, LabelC;
	TAttribute<int32> Value;
	FOnPick OnPickDelegate;
	mutable float Knob = 0.f;        // 0＝左、1＝右（會滑動）
	mutable double LastPaint = 0.0;
};

// 原型 .apbadge：圓徽記＋虛線外環慢轉＋大數字＋小字，下方「最高解鎖 LVn」
class SSkEdApBadge : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SSkEdApBadge) {}
		SLATE_ARGUMENT(TSharedPtr<FSkEdDocument>, Document)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs) { Doc = InArgs._Document; }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(120.0, 100.0); }

private:
	TSharedPtr<FSkEdDocument> Doc;
};

// 內凹陰影＋上緣高光（原型 box-shadow: inset 0 1px 0 rgba(255,255,255,.35), inset 0 -2px 4px ...）。
// 用 M_UI_InnerShadow 材質；材質不存在時什麼都不畫。疊在內容底下當裝飾，不吃滑鼠。
// 圓角三色漸層面板（M_UI_GradPanel）：原型金屬牌、動作列、修飾 chip 的底。
class SSkEdGradFill : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SSkEdGradFill) : _A(0x8C96AC), _B(0x667189), _C(0x465069), _Angle(150.f), _MidPos(0.42f), _Radius(8.f), _Grain(0.12f), _Bevel(1.f), _AlphaA(1.f), _AlphaC(1.f), _Dim(1.f) {}
		SLATE_ARGUMENT(uint32, A)
		SLATE_ARGUMENT(uint32, B)
		SLATE_ARGUMENT(uint32, C)
		SLATE_ARGUMENT(float, Angle)
		SLATE_ARGUMENT(float, MidPos)
		SLATE_ARGUMENT(float, Radius)
		SLATE_ARGUMENT(float, Grain)
		SLATE_ARGUMENT(float, Bevel)
		SLATE_ARGUMENT(float, AlphaA)
		SLATE_ARGUMENT(float, AlphaC)
		SLATE_ARGUMENT(float, Dim)
		SLATE_ARGUMENT(TFunction<uint32()>, ColorFn)   // 有給就三色都用它回傳的顏色（節點標題列隨光色變）
	SLATE_END_ARGS()
	void Construct(const FArguments& InArgs)
	{
		ColorFn = InArgs._ColorFn;
		A = InArgs._A; B = InArgs._B; C = InArgs._C; Angle = InArgs._Angle; MidPos = InArgs._MidPos; Radius = InArgs._Radius;
		Grain = InArgs._Grain; Bevel = InArgs._Bevel; AlphaA = InArgs._AlphaA; AlphaC = InArgs._AlphaC; Dim = InArgs._Dim;
		SetVisibility(EVisibility::HitTestInvisible);
	}
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(1.0, 1.0); }
private:
	uint32 A, B, C;
	TFunction<uint32()> ColorFn;
	float Angle, MidPos, Radius, Grain, Bevel, AlphaA, AlphaC, Dim;
	mutable SkEdUI::FSkEdMatBrush Mat;
};

class SSkEdInsetFx : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SSkEdInsetFx) : _Radius(5.f), _Depth(4.f), _ShadeAlpha(0.35f), _LightAlpha(0.18f) {}
		SLATE_ARGUMENT(float, Radius)
		SLATE_ARGUMENT(float, Depth)
		SLATE_ARGUMENT(float, ShadeAlpha)
		SLATE_ARGUMENT(float, LightAlpha)
	SLATE_END_ARGS()
	void Construct(const FArguments& InArgs) { Radius = InArgs._Radius; Depth = InArgs._Depth; ShadeAlpha = InArgs._ShadeAlpha; LightAlpha = InArgs._LightAlpha; SetVisibility(EVisibility::HitTestInvisible); }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(1.0, 1.0); }
private:
	float Radius, Depth, ShadeAlpha, LightAlpha;
	mutable SkEdUI::FSkEdMatBrush Mat;
};

// 右側面板的霧感底：左緣漸隱的半透明白藍（原型用 backdrop-filter 模糊，這裡只做漸層）
class SSkEdFog : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SSkEdFog) {}
	SLATE_END_ARGS()
	void Construct(const FArguments&) { SetVisibility(EVisibility::HitTestInvisible); }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(10.0, 10.0); }
};

// 垂直多色漸層底（原型 #left：linear-gradient(180deg, rgba(70,112,205,.62) 0%, rgba(36,68,158,.62) 45%, rgba(18,40,110,.7) 100%)）
class SSkEdVGradient : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SSkEdVGradient) {}
	SLATE_END_ARGS()
	void Construct(const FArguments&) { SetVisibility(EVisibility::HitTestInvisible); }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(10.0, 10.0); }
};

// 原型 #lcol：貼在左面板右緣的半透明頁籤式收合鈕（20×48，只有右側圓角）
class SSkEdEdgeTab : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SSkEdEdgeTab) {}
		SLATE_ATTRIBUTE(bool, bFlipped)
		SLATE_ARGUMENT(FString, Tip)
		SLATE_EVENT(FSimpleDelegate, OnClicked)
	SLATE_END_ARGS()
	void Construct(const FArguments& InArgs);
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(20.0, 48.0); }
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual void OnMouseEnter(const FGeometry&, const FPointerEvent&) override { bHover = true; }
	virtual void OnMouseLeave(const FPointerEvent&) override { bHover = false; }

private:
	TAttribute<bool> bFlipped;
	FSimpleDelegate OnClickedDelegate;
	bool bHover = false;
};

// 左側清單的方塊（原型 .pitem.tile）：上面是圓形徽記、下面是名稱；點一下＝OnClick、按住拖動＝開始拖放；鎖住的不能點也不能拖。
class SSkEdTile : public SCompoundWidget
{
public:
	enum class EStyle : uint8 { Totem, Action, Flow, Mod, Calc, Rune };   // Rune：符文（六角形徽記，顏色由 Group 指定，依輸出型別）
	DECLARE_DELEGATE(FOnClick)
	DECLARE_DELEGATE_RetVal(TSharedPtr<FDragDropOperation>, FMakeDragOp)

	SLATE_BEGIN_ARGS(SSkEdTile) : _Style(EStyle::Action), _Group(0xFFFFFF), _bLocked(false), _IconSize(46.f) {}
		SLATE_ARGUMENT(FString, Label)
		SLATE_ARGUMENT(FString, Tip)
		SLATE_ARGUMENT(FString, IconKey)
		SLATE_ARGUMENT(FString, Glyph)
		SLATE_ARGUMENT(EStyle, Style)
		SLATE_ARGUMENT(uint32, Group)       // 主題色（圖騰／修飾用）
		SLATE_ARGUMENT(bool, bLocked)
		SLATE_ARGUMENT(float, IconSize)
		SLATE_EVENT(FOnClick, OnClick)
		SLATE_EVENT(FMakeDragOp, MakeDragOp)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnDragDetected(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	const FString& GetLabelText() const { return LabelText; }   // 清單搜尋用（2026-12-31）

private:
	TSharedRef<SWidget> MakeTileIcon(const FArguments& InArgs, EStyle St, uint32 Ring, uint32 Inner, uint32 Outer);
	FString LabelText;
	FOnClick OnClickDelegate;
	FMakeDragOp MakeDragOpDelegate;
	bool bLocked = false;
	bool bPressed = false;
};

// 放下區：包住左側面板。把已放好的刻印（或懸空刻印）拖回來＝刪除
class SSkEdDropZone : public SCompoundWidget
{
public:
	DECLARE_DELEGATE_RetVal_OneParam(bool, FOnDelete, const FSkEdDragOp&)
	SLATE_BEGIN_ARGS(SSkEdDropZone) {}
		SLATE_EVENT(FOnDelete, OnDelete)
		SLATE_DEFAULT_SLOT(FArguments, Content)
	SLATE_END_ARGS()
	void Construct(const FArguments& InArgs);
	virtual FReply OnDragOver(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent) override;
	virtual FReply OnDrop(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent) override;

private:
	FOnDelete OnDeleteDelegate;
};
