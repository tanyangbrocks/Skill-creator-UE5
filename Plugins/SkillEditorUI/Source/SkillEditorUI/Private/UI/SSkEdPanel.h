// 技能面板的整體版面（Slate）：頂列（關閉／復原／重做／形態／能力點）、左側（新增節點）、中間（畫布）、
// 右側（檢查結果、摘要、所選節點的參數與刻印編輯）。
// 右側是「檢查器」式的編輯（選中節點才顯示它的欄位），不是網頁原型那種直接在節點上編輯；這是第一個可用版本，
// 之後再把編輯搬進節點本體。
// ⚠️ 在沒有 UE5 的環境寫成，尚未編譯、尚未在畫面上看過。
#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

#include "Model/SkEdExpr.h"

class FSkEdDocument;
class SSkEdCanvas;
class SVerticalBox;

class SSkEdPanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SSkEdPanel) {}
		SLATE_EVENT(FSimpleDelegate, OnClose)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

private:
	// 版面
	TSharedRef<SWidget> BuildTopBar();
	TSharedRef<SWidget> BuildPalette();
	void MarkInspectorDirty();
	EActiveTimerReturnType RebuildInspectorTimer(double CurrentTime, float DeltaTime);
	void RebuildInspector();

	// 檢查器各區塊
	void AddStatusSection(SVerticalBox& Box);
	void AddNodeSection(SVerticalBox& Box);
	void AddEnergySection(SVerticalBox& Box, int NodeId);
	void AddStructureParams(SVerticalBox& Box, int NodeId);
	void AddConditionSection(SVerticalBox& Box, int NodeId);
	void AddActionsSection(SVerticalBox& Box, int NodeId);
	void AddGlobalModsSection(SVerticalBox& Box, int NodeId);

	// 小元件
	TSharedRef<SWidget> MakeButton(const FString& Label, TFunction<void()> OnClick, TAttribute<bool> bEnabled = true, bool bHighlight = false);
	TSharedRef<SWidget> MakeLabel(const FString& Text, int32 Size = 12, FLinearColor Color = FLinearColor::White);
	TSharedRef<SWidget> MakeSectionTitle(const FString& Text);
	TSharedRef<SWidget> MakeTextField(const FString& Value, const FString& Hint, TFunction<void(const FString&)> OnCommit, float Width = 120.f);
	TSharedRef<SWidget> MakeChoice(const FString& Current, const TArray<TPair<FString, FString>>& Options, TFunction<void(const FString&)> OnPick);
	// 運算式編輯樹：Slot 指向圖裡的 ExprPtr（空＝顯示「＋」選單）；SlotType 是這格要的型別（b／n／v／e／m）
	TSharedRef<SWidget> MakeExprEditor(SkEd::ExprPtr* Slot, char SlotType, int Depth);

	TSharedPtr<FSkEdDocument> Doc;
	TSharedPtr<SSkEdCanvas> Canvas;
	TSharedPtr<SVerticalBox> Inspector;
	FSimpleDelegate OnCloseDelegate;
	bool bInspectorTimerPending = false;
};
