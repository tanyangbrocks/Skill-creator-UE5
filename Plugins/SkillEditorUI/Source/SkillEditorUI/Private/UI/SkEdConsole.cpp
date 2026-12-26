// 主控台指令：SkillEditor.Open／SkillEditor.Close（打包後的遊戲也能用：按 ` 開主控台，或由遊戲自己的按鈕呼叫 USkEdPanelWidget::Open）
#include "SkEdPanelWidget.h"

#include "HAL/IConsoleManager.h"

static FAutoConsoleCommandWithWorld GSkEdOpenCommand(
	TEXT("SkillEditor.Open"),
	TEXT("開啟遊戲內技能編輯面板（Esc 關閉）"),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
	{
		USkEdPanelWidget::Open(World);
	}));

static FAutoConsoleCommand GSkEdCloseCommand(
	TEXT("SkillEditor.Close"),
	TEXT("關閉遊戲內技能編輯面板"),
	FConsoleCommandDelegate::CreateLambda([]()
	{
		USkEdPanelWidget::Close();
	}));
