// SkillEditorUI：遊戲內技能節點編輯器（Runtime 模組，打包後存在）。
// 依賴原則（plan-skill-ui-split.md 第四節）：只依賴 AbilitySystem、SkillDiag（log 外掛，只依賴引擎）與引擎 UI 模組；
// 不依賴 SkillCreatorCore / SkillCreatorRuntime；不依賴 UnrealEd / GraphEditor 等 Editor 專用模組。
using UnrealBuildTool;

public class SkillEditorUI : ModuleRules
{
	public SkillEditorUI(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		// 遊戲專案的 Unity 合併編譯會讓各 .cpp 的同名匿名函式（FormatNumber、MixRgb…）撞名；面板在 SkillPanelHost 是逐檔編譯所以沒事。
		// 這個模組不合併編譯，並關閉 IWYU 首個標頭檢查（面板檔案以 SkEdUiBase.h 開頭）。
		bUseUnity = false;
		IWYUSupport = IWYUSupport.None;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core", "CoreUObject", "Engine",
			// 公開標頭（USkEdSlateHostWidget／USkEdPanelWidget）繼承 UMG 的類別，所以這三個要公開依賴；
			// SkEdHostApi.h 用到 AbilitySystem 的圖與內容型別，所以它也要公開依賴
			"Slate", "SlateCore", "UMG", "AbilitySystem", "SkillDiag"
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"InputCore", "ApplicationCore",
			// 自動截圖測試（Tests/SkEdSnapshotAutomationTest.cpp）用到 FlushRenderingCommands（RenderCore）與 GRHIGlobals（RHI）
			"RenderCore", "RHI"
		});
	}
}
