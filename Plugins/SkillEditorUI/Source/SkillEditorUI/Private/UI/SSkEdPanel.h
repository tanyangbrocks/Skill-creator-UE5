// 技能面板的整體版面（Slate）：頂列（返回、名稱、骰子、形態、復原／重做、狀態、設定、儲存、能力點）、左側（圖騰／刻印清單，可拖放）、
// 中間（畫布）、右側（MP、檢查結果、摘要、所選節點的參數與刻印編輯）；對話框與彈出訊息疊在最上層。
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
class SBox;

class SSkEdPanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SSkEdPanel) {}
		SLATE_EVENT(FSimpleDelegate, OnClose)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;

private:
	// 版面
	TSharedRef<SWidget> BuildTopBar();
	TSharedRef<SWidget> BuildLeftPanel();
	TSharedRef<SWidget> BuildPaletteContent();
	void MarkInspectorDirty();
	void MarkPaletteDirty();
	EActiveTimerReturnType RebuildInspectorTimer(double CurrentTime, float DeltaTime);
	EActiveTimerReturnType PanelTimer(double CurrentTime, float DeltaTime);
	void RebuildInspector();
	void RebuildToasts();

	// 對話框（疊在最上層）。按鈕按下後先關閉對話框、再執行回呼。
	using FDialogButton = TPair<FString, TFunction<void()>>;
	void ShowDialog(const FString& Title, const TArray<FString>& Lines, const TArray<FDialogButton>& Buttons);
	void ShowDialogWidget(const FString& Title, TSharedRef<SWidget> Body, const TArray<FDialogButton>& Buttons);
	void CloseDialog();
	void RequestClose();
	void DeferClose();
	void DoSave(TFunction<void()> OnSuccess);
	void ShowNameDice();
	void ShowSettings();

	// 左側清單：點一下加到選取的節點（刻印）
	void ClickAddEngraving(bool bAction, const std::string& Id);

	// 檢查器各區塊
	void AddStatusSection(SVerticalBox& Box);
	void AddNodeSection(SVerticalBox& Box);
	void AddEnergySection(SVerticalBox& Box, int NodeId);
	void AddStructureParams(SVerticalBox& Box, int NodeId);
	void AddConditionSection(SVerticalBox& Box, int NodeId);
	void AddActionsSection(SVerticalBox& Box, int NodeId);
	void AddLeadingModsSection(SVerticalBox& Box, int NodeId);
	void AddGlobalModsSection(SVerticalBox& Box, int NodeId);

	// 小元件
	TSharedRef<SWidget> MakeButton(const FString& Label, TFunction<void()> OnClick, TAttribute<bool> bEnabled = true, bool bHighlight = false);
	TSharedRef<SWidget> MakeLabel(const FString& Text, int32 Size = 12, FLinearColor Color = FLinearColor::White);
	TSharedRef<SWidget> MakeSectionTitle(const FString& Text);
	TSharedRef<SWidget> MakeTextField(const FString& Value, const FString& Hint, TFunction<void(const FString&)> OnCommit, float Width = 120.f);
	TSharedRef<SWidget> MakeChoice(const FString& Current, const TArray<TPair<FString, FString>>& Options, TFunction<void(const FString&)> OnPick, const TSet<FString>& DisabledKeys = TSet<FString>());
	TSharedRef<SWidget> MakeMenuButton(const FString& Title, const TArray<TPair<FString, FString>>& Options, TFunction<void(const FString&)> OnPick, const TSet<FString>& DisabledKeys = TSet<FString>());
	// 運算式編輯樹：Slot 指向圖裡的 ExprPtr（空＝顯示「＋」選單）；SlotType 是這格要的型別（b／n／v／e／m）
	TSharedRef<SWidget> MakeExprEditor(SkEd::ExprPtr* Slot, char SlotType, int Depth);

	TSharedPtr<FSkEdDocument> Doc;
	TSharedPtr<SSkEdCanvas> Canvas;
	TSharedPtr<SVerticalBox> Inspector;
	TSharedPtr<SVerticalBox> ToastBox;
	TSharedPtr<SBox> PaletteHolder;
	TSharedPtr<SBox> ModalHolder;
	TSharedPtr<SWidget> PendingModal;
	FSimpleDelegate OnCloseDelegate;
	bool bInspectorTimerPending = false;
	bool bPaletteDirty = false;
	bool bModalOpen = false;
	bool bModalClearPending = false;
	bool bLeftCollapsed = false;
	int32 PaletteTab = 0;      // 0 圖騰、1 刻印
	int32 EngraveSub = 0;      // 0 行動、1 流程、2 修飾
	int32 ToastSignature = 0;
	int32 DiceSeed = 1;
};
