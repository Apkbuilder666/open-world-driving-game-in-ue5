using UnrealBuildTool;

public class SaltlineTarget : TargetRules
{
	public SaltlineTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.AddRange(new string[] { "DriveCore", "Saltline" });
	}
}
