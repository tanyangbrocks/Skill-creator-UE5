// 技能面板（遊戲內）。第一刀：只有畫布。之後左側清單、頂列、右側面板都加在這裡的 WidgetTree 上。
// 版面一律在 NativeOnInitialized() 建立（不是 NativeConstruct()；見專案 CLAUDE.md「新增 UI Widget」）。
// 開關：主控台 SkillEditor.Open／SkillEditor.Close（Private/UI/SkEdConsole.cpp），或 USkEdPanelWidget::Open／Close。
// ⚠️ 尚未編譯。改 .h（UCLASS）要關 Editor 完整 Rebuild。
#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "SkEdHostApi.h"
#include "SkEdPanelWidget.generated.h"

UCLASS()
class SKILLEDITORUI_API USkEdPanelWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// 在指定世界開啟面板（已開著就不重複開）。回傳面板，失敗回傳 nullptr。
	static USkEdPanelWidget* Open(UWorld* World);
	// 載入既有技能（引擎格式）後開啟；LayoutJson 是上次儲存時交給遊戲的編輯器版面檔文字（可為空）。載入失敗時面板仍會開，原因顯示在提示。
	static USkEdPanelWidget* OpenWith(UWorld* World, const FSpellGraph& Graph, const FSpellGraphContents& Contents, const FString& Name, const FString& LayoutJson);
	// 關閉面板並把輸入還給遊戲（會通知 FSkEdHost::OnClosed）
	static void Close();
	// 不經遊戲的「關閉前」通知，直接關閉（Close 在遊戲端沒綁 OnBeforeClose 時、或遊戲呼叫 Proceed 時內部使用）
	static void CloseNow();

protected:
	virtual void NativeOnInitialized() override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
};
