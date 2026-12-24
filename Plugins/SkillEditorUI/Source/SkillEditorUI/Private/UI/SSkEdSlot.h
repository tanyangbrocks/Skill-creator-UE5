// 運算槽（原型 slotEl）：條件／數值／座標／實體／運算 五種型別的槽，就地展開運算式。
// 空槽：數值與運算槽是直接可以打數字的小框；條件、座標、實體槽是「＋」圖示，點開是圖示選單。
// 也接受從左側「分析」清單拖進來的運算刻印。槽用「根＋路徑」定位（節點／動作／欄位＋子槽序號），不持有指標，圖變動後不會懸空。
// ⚠️ 尚未編譯。
#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

#include "Model/SkEdExpr.h"

#include <vector>

class FSkEdDocument;
class SBorder;

// 一個運算式根：節點條件（'c'）、第 ActionIndex 個動作的目的地（'d'）／值（'v'）／實體（'e'）
struct FSkEdSlotRoot
{
	int32 NodeId = 0;
	int32 ActionIndex = -1;
	char Field = 'c';
};

class SSkEdSlot : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SSkEdSlot) : _SlotType('b') {}
		SLATE_ARGUMENT(TSharedPtr<FSkEdDocument>, Document)
		SLATE_ARGUMENT(FSkEdSlotRoot, Root)
		SLATE_ARGUMENT(std::vector<int>, Path)
		SLATE_ARGUMENT(char, SlotType)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual FReply OnDragOver(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent) override;
	virtual void OnDragLeave(const FDragDropEvent& DragDropEvent) override;
	virtual FReply OnDrop(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent) override;

	// 依根與路徑找到圖裡的那個 ExprPtr（找不到回傳 nullptr）
	static SkEd::ExprPtr* Resolve(FSkEdDocument& Doc, const FSkEdSlotRoot& Root, const std::vector<int>& Path);

private:
	void Rebuild();
	TSharedRef<SWidget> BuildInner(SkEd::Expr* X);
	TSharedRef<SWidget> Sub(int32 SlotIndex, char SubType);
	void Commit();

	TSharedPtr<FSkEdDocument> Doc;
	FSkEdSlotRoot Root;
	std::vector<int> Path;
	char SlotType = 'b';
	bool bHot = false;
};
