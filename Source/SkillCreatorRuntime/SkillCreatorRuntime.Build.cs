using UnrealBuildTool;

public class SkillCreatorRuntime : ModuleRules
{
    public SkillCreatorRuntime(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new string[] {
            "Core", "CoreUObject", "Engine", "InputCore",
            "GameplayAbilities", "GameplayTags", "GameplayTasks",
            "EnhancedInput", "AIModule", "NavigationSystem",
            "SkillCreatorCore", "AbilitySystem", "SkillEditorUI", "VoxelWorld", "NPCBrain",
            "Json", "JsonUtilities",
            "UMG", "SlateCore", "Slate", "RHI"
        });

        // 積木編輯器 overlay（僅 Editor Build 使用）
        if (Target.bBuildEditor)
        {
            PrivateDependencyModuleNames.AddRange(new string[] { "SkillCreatorUI", "GraphEditor" });
        }
    }
}
