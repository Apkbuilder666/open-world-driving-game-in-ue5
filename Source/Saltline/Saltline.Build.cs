using UnrealBuildTool;

public class Saltline : ModuleRules
{
	public Saltline(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[] {
			"Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput", "ChaosVehicles", "PhysicsCore", "DriveCore", "DeveloperSettings"
		});
		PrivateDependencyModuleNames.AddRange(new string[] {
			"Slate", "SlateCore", "RHI", "RenderCore", "MassEntity",
			"AudioMixer", "SignalProcessing", "MetasoundEngine", "MetasoundFrontend", "MetasoundGraphCore"
		});
		// Content/Data is staged by DirectoriesToAlwaysStageAsUFS in DefaultGame.ini.
	}
}
