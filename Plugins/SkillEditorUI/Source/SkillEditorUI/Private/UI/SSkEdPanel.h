// 技能面板的整體版面（Slate）。結構照網頁原型：
//   整個畫面是畫布（節點在裡面直接編輯）；頂列、左側清單、右側面板都「疊」在畫布上，沒有各自的底板。
//   頂列：返回、名稱、骰子、形態圖示鈕、上一步／五顆技能組小珠／重做、範例、設定。
//   左側：圖騰／刻印滑塊開關；圖騰與刻印都是兩欄圖示方塊；刻印分行動／流程／修飾／分析（圓形分頁鈕在面板右緣外側）。
//   右側：能力點徽記、MP 消耗、檢查狀態、技能整構摘要、JSON、儲存。不顯示節點參數（參數都在節點裡）。
// ⚠️ 在沒有 UE5 的環境寫成，尚未編譯、尚未在畫面上看過。
#pragma once

#include "CoreMinimal.h"
#include <string>
#include "Widgets/SCompoundWidget.h"

class FSkEdDocument;
class SSkEdCanvas;
class SVerticalBox;
class SBox;
class SMultiLineEditableTextBox;

class SSkEdPanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SSkEdPanel) {}
		SLATE_EVENT(FSimpleDelegate, OnClose)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;
	void LoadSampleForSnapshot() { LoadSample(); }   // 自動截圖測試用：載入示範圖後再截圖

private:
	// 版面
	TSharedRef<SWidget> BuildTopBar();
	TSharedRef<SWidget> BuildLeftPanel();
	TSharedRef<SWidget> BuildPaletteContent();
	TSharedRef<SWidget> BuildRightPanel();
	void MarkInspectorDirty();
	void MarkPaletteDirty();
	EActiveTimerReturnType RebuildInspectorTimer(double CurrentTime, float DeltaTime);
	EActiveTimerReturnType PanelTimer(double CurrentTime, float DeltaTime);
	void RebuildInspector();      // 右側面板會變的部分（MP、狀態、摘要）
	void RebuildToasts();
	void LoadSample();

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

	// 小元件
	TSharedRef<SWidget> MakeButton(const FString& Label, TFunction<void()> OnClick, TAttribute<bool> bEnabled = true, bool bHighlight = false);
	TSharedRef<SWidget> MakeLabel(const FString& Text, int32 Size = 12, FLinearColor Color = FLinearColor::White);

	TSharedPtr<FSkEdDocument> Doc;
	TSharedPtr<SSkEdCanvas> Canvas;
	TSharedPtr<SVerticalBox> RightDyn;
	TSharedPtr<SVerticalBox> RightTop;   // 能力點圓章右邊的三行：最高解鎖／MP 消耗／錯誤狀態（示意圖 A_editor-basis）
	TSharedPtr<SVerticalBox> ToastBox;
	TSharedPtr<SBox> PaletteHolder;
	TSharedPtr<SBox> ModalHolder;
	TSharedPtr<SBox> TopBarHolder;
	TSharedPtr<SMultiLineEditableTextBox> JsonBox;
	TSharedPtr<SWidget> PendingModal;
	FSimpleDelegate OnCloseDelegate;
	bool bInspectorTimerPending = false;
	bool bPaletteDirty = false;
	bool bModalOpen = false;
	bool bModalClearPending = false;
	bool bLeftCollapsed = false;
	bool bJsonOpen = false;
	int32 PaletteTab = 0;      // 0 圖騰、1 刻印、2 符文（符文獨立一區，2026-01-01 你要求）
	int32 EngraveSub = 0;      // 0 行動、1 流程、2 通用修飾、3 分析、4 改造（改造類刻印）、5 特殊修飾
	TSet<FString> OpenGroups;  // 手風琴展開的群組
	FString SearchText;        // 清單搜尋（每個分頁都有，2026-12-31）：只顯示名稱含這段字的刻印；搜尋時手風琴全部展開、空的不列
	std::string LastContextSel;   // 依情境展開：上一次選取的定義圖騰名稱
	std::string ContextDefineName() const;   // 目前選取的是定義圖騰就回傳它的名稱，否則空字串
	int32 ToastSignature = 0;
	int32 DiceSeed = 1;

	// ── 動畫狀態（面板收合、清單切換、手風琴、右面板淡入、提示訊息滑入）──
	float LeftSlide = 1.f;                    // 0 收合 ～ 1 展開，朝目標逐幀移動
	float LeftEff() const;                    // 目前左面板「有效寬度」（含緩動）
	TSharedPtr<SBox> LeftRoot;
	TSharedPtr<SBox> RightRoot;
	double PaletteSwitchStart = -100.0;       // 清單切換滑動：0～0.1s 滑出、0.1～0.2s 滑入
	int32 PaletteSwitchDir = 1;
	bool bPaletteSwitchPending = false;
	bool bPaletteSwitchSwapped = false;
	TMap<FString, double> AccordionOpenTime;  // 手風琴展開時間（0.32s 高度展開）
	int32 LastSelectedId = -999;
	double RightFadeStart = -100.0;
	TArray<TPair<TWeakPtr<SWidget>, double>> ToastWidgets;
	void TickAnimations(double Now, float Dt);
	void StartPaletteSwitch(int32 Dir);
};
