// 節點內共用的小控件：數字／文字輸入框、靠近才出現 ✕ 的容器。
// ⚠️ 尚未編譯。
#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

// 小輸入框（深底圓角、白字）。失去焦點或按 Enter 時才呼叫 OnCommit。
class SSkEdNumBox : public SCompoundWidget
{
public:
	DECLARE_DELEGATE_OneParam(FOnText, const FString&)

	SLATE_BEGIN_ARGS(SSkEdNumBox) : _Value(), _Hint(), _Width(46.f) {}
		SLATE_ARGUMENT(FString, Value)
		SLATE_ARGUMENT(FString, Hint)
		SLATE_ARGUMENT(float, Width)
		SLATE_EVENT(FOnText, OnCommit)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
};

// 內容右側預留一條 ✕ 區；游標在容器上才顯示 ✕（原型 .xbtn）
class SSkEdHoverRemove : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SSkEdHoverRemove) : _Width(22.f), _Radius(6.f) {}
		SLATE_ARGUMENT(float, Width)
		SLATE_ARGUMENT(float, Radius)
		SLATE_EVENT(FSimpleDelegate, OnRemove)
		SLATE_DEFAULT_SLOT(FArguments, Content)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
};

class FSkEdDragOp;

// 修飾格子（動作旁邊的虛線空格，只在拖修飾時顯示）：接受修飾刻印的拖放
class SSkEdModCell : public SCompoundWidget
{
public:
	DECLARE_DELEGATE_OneParam(FOnDropMod, const FSkEdDragOp&)

	SLATE_BEGIN_ARGS(SSkEdModCell) {}
		SLATE_EVENT(FOnDropMod, OnDropMod)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual FReply OnDragOver(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent) override;
	virtual void OnDragLeave(const FDragDropEvent& DragDropEvent) override { bHot = false; }
	virtual FReply OnDrop(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent) override;

private:
	FOnDropMod OnDropModDelegate;
	bool bHot = false;
};
