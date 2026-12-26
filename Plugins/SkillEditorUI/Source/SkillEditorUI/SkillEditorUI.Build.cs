// SkillEditorUI：遊戲內技能節點編輯器（Runtime 模組，打包後存在）。
// 依賴原則（plan-skill-ui-split.md 第四節）：只依賴 AbilitySystem 與引擎 UI 模組；
// 不依賴 SkillCreatorCore / SkillCreatorRuntime；不依賴 UnrealEd / GraphEditor 等 Editor 專用模組。
using UnrealBuildTool;

public class SkillEditorUI : ModuleRules
{
	public SkillEditorUI(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core", "CoreUObject", "Engine",
			// 公開標頭（USkEdSlateHostWidget／USkEdPanelWidget）繼承 UMG 的類別，所以這三個要公開依賴；
			// SkEdHostApi.h 用到 AbilitySystem 的圖與內容型別，所以它也要公開依賴
			"Slate", "SlateCore", "UMG", "AbilitySystem"
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"InputCore", "ApplicationCore",
			// 自動截圖測試（Tests/SkEdSnapshotAutomationTest.cpp）用到 FlushRenderingCommands（RenderCore）與 GRHIGlobals（RHI）
			"RenderCore", "RHI"
		});
	}
}
