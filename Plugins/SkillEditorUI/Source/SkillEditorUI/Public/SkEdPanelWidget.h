// 技能面板（遊戲內）。第一刀：只有畫布。之後左側清單、頂列、右側面板都加在這裡的 WidgetTree 上。
// 版面一律在 NativeOnInitialized() 建立（不是 NativeConstruct()；見專案 CLAUDE.md「新增 UI Widget」）。
// 開關：主控台 SkillEditor.Open／SkillEditor.Close（Private/UI/SkEdConsole.cpp），或 USkEdPanelWidget::Open／Close。
// ⚠️ 尚未編譯。改 .h（UCLASS）要關 Editor 完整 Rebuild。
#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "SkEdPanelWidget.generated.h"

UCLASS()
class SKILLEDITORUI_API USkEdPanelWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// 在指定世界開啟面板（已開著就不重複開）。回傳面板，失敗回傳 nullptr。
	static USkEdPanelWidget* Open(UWorld* World);
	// 關閉面板並把輸入還給遊戲
	static void Close();

protected:
	virtual void NativeOnInitialized() override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
};
