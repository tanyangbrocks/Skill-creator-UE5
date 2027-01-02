using UnrealBuildTool;

public class SkillCreatorRuntime : ModuleRules
{
    public SkillCreatorRuntime(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new string[] { "SkillDiag",
            "Core", "CoreUObject", "Engine", "InputCore",
            "GameplayAbilities", "GameplayTags", "GameplayTasks",
            "EnhancedInput", "AIModule", "NavigationSystem",
            "SkillCreatorCore", "AbilitySystem", "SkillEditorUI", "VoxelWorld", "NPCBrain",
            "Json", "JsonUtilities", "Niagara",
            "UMG", "SlateCore", "Slate", "RHI", "RenderCore"
        });

        // 離線語音辨識（FWhisperRecognizer）：收音用引擎的 AudioCapture（外掛預設啟用，不必改 .uproject）；
        // whisper.cpp 以 ThirdParty/Whisper 的標頭編譯、DLL 執行時動態載入，模型檔隨遊戲複製到打包目錄。
        PrivateDependencyModuleNames.AddRange(new string[] { "AudioCapture", "AudioCaptureCore", "AudioMixer" });   // AudioMixer：Quartz 時鐘（音樂開場接循環）
        PrivateIncludePaths.Add(System.IO.Path.Combine(ModuleDirectory, "..", "..", "ThirdParty", "Whisper", "include"));
        foreach (string Sub in new string[] { "ThirdParty/Whisper/bin/cpu", "ThirdParty/Whisper/bin/cuda", "ThirdParty/Whisper/bin/vulkan", "Models/whisper" })
        {
            if (System.IO.Directory.Exists(System.IO.Path.Combine(Target.ProjectFile.Directory.FullName, Sub)))
                RuntimeDependencies.Add("$(ProjectDir)/" + Sub + "/...");
        }

        // 積木編輯器 overlay（僅 Editor Build 使用）
        if (Target.bBuildEditor)
        {
            PrivateDependencyModuleNames.AddRange(new string[] { "SkillCreatorUI", "GraphEditor" });
        }
    }
}
