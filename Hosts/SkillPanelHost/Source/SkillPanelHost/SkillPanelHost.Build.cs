using UnrealBuildTool;

public class SkillPanelHost : ModuleRules
{
	public SkillPanelHost(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "AbilitySystem" });
	}
}
