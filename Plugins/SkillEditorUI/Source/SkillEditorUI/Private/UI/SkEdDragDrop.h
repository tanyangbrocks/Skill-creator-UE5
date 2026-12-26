// 拖放：左側清單的圖騰／動作／修飾、畫布上的懸空刻印，都用這個拖放物件，放到畫布上由 SSkEdCanvas::OnDrop 處理。
// ⚠️ 尚未編譯。
#pragma once

#include "CoreMinimal.h"
#include "Input/DragAndDrop.h"
#include "Widgets/SCompoundWidget.h"

#include <string>

class FSkEdDocument;

class FSkEdDragOp : public FDragDropOperation
{
public:
	DRAG_DROP_OPERATOR_TYPE(FSkEdDragOp, FDragDropOperation)

	// Totem／Action／Mod：從左側清單拖；Floating：懸空刻印；Calc：運算刻印（拖進運算槽）；PlacedAction／PlacedMod：拖已放進節點的刻印（換位、刪除、懸空）
	enum class EType : uint8 { Totem, Action, Mod, Floating, Calc, PlacedAction, PlacedMod };
	EType DragType = EType::Totem; // 不能叫 Type：DRAG_DROP_OPERATOR_TYPE 巨集內有區域變數 Type，會遮蔽成員（C4458）
	std::string Kind;        // Totem：節點種類（Energy／Define／Structure）
	std::string Structure;   // Totem：結構種類（If／Repeat…）；Action／Mod：目錄 id
	int32 FloatId = 0;       // Floating：懸空刻印的編號
	FString Label;           // 拖曳時跟著游標的文字
	// PlacedAction／PlacedMod：來源位置（ActionIndex＜0 表示能量圖騰的全域修飾或執行節點最前面的修飾）
	int32 NodeId = 0;
	int32 ActionIndex = -1;
	int32 ModIndex = -1;

	// 拖修飾時要讓動作旁邊顯示虛線空格：開始時設旗標，拖放結束（不論放在哪）時由 OnDrop 清掉
	TWeakPtr<FSkEdDocument> DocRef;
	void Begin(const TSharedPtr<FSkEdDocument>& InDoc, bool bForceMod = false);
	virtual void OnDrop(bool bDropWasHandled, const FPointerEvent& MouseEvent) override;

	bool IsEngraving() const { return DragType == EType::Action || DragType == EType::Mod || DragType == EType::Floating || DragType == EType::PlacedAction || DragType == EType::PlacedMod; }
	bool IsMod() const { return DragType == EType::Mod || DragType == EType::PlacedMod; }

	static TSharedRef<FSkEdDragOp> New(EType InType, const std::string& InKind, const std::string& InStructure, int32 InFloatId, const FString& InLabel);

	virtual TSharedPtr<SWidget> GetDefaultDecorator() const override;
};
