// 拖放：左側清單的圖騰／動作／修飾、畫布上的懸空刻印，都用這個拖放物件，放到畫布上由 SSkEdCanvas::OnDrop 處理。
// ⚠️ 尚未編譯。
#pragma once

#include "CoreMinimal.h"
#include "Input/DragAndDrop.h"
#include "Widgets/SCompoundWidget.h"

#include <string>

class FSkEdDragOp : public FDragDropOperation
{
public:
	DRAG_DROP_OPERATOR_TYPE(FSkEdDragOp, FDragDropOperation)

	enum class EType : uint8 { Totem, Action, Mod, Floating };
	EType DragType = EType::Totem; // 不能叫 Type：DRAG_DROP_OPERATOR_TYPE 巨集內有區域變數 Type，會遮蔽成員（C4458）
	std::string Kind;        // Totem：節點種類（Energy／Define／Structure）
	std::string Structure;   // Totem：結構種類（If／Repeat…）；Action／Mod：目錄 id
	int32 FloatId = 0;       // Floating：懸空刻印的編號
	FString Label;           // 拖曳時跟著游標的文字

	static TSharedRef<FSkEdDragOp> New(EType InType, const std::string& InKind, const std::string& InStructure, int32 InFloatId, const FString& InLabel);

	virtual TSharedPtr<SWidget> GetDefaultDecorator() const override;
};

// 清單上的一個項目：點一下＝OnClick；按住拖動＝開始拖放（MakeDragOp）。鎖住的項目兩者都不做。
class SSkEdPaletteItem : public SCompoundWidget
{
public:
	DECLARE_DELEGATE(FOnClick)
	DECLARE_DELEGATE_RetVal(TSharedPtr<FSkEdDragOp>, FMakeDragOp)

	SLATE_BEGIN_ARGS(SSkEdPaletteItem) : _Tint(FLinearColor(0.3f, 0.4f, 0.8f, 1.f)), _bLocked(false) {}
		SLATE_ARGUMENT(FString, Label)
		SLATE_ARGUMENT(FString, Tip)
		SLATE_ARGUMENT(FLinearColor, Tint)
		SLATE_ARGUMENT(bool, bLocked)
		SLATE_EVENT(FOnClick, OnClick)
		SLATE_EVENT(FMakeDragOp, MakeDragOp)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnDragDetected(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;

private:
	FOnClick OnClickDelegate;
	FMakeDragOp MakeDragOpDelegate;
	bool bLocked = false;
	bool bPressed = false;
};
