using UnrealBuildTool;

public class SkillPanelHostEditorTarget : TargetRules
{
	public SkillPanelHostEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("SkillPanelHost");
	}
}
