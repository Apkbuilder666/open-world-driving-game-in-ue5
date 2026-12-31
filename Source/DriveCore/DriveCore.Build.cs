using UnrealBuildTool;

// Plain C++ gameplay core. Tests/CMakeLists.txt compiles the same files without Unreal.
public class DriveCore : ModuleRules
{
	public DriveCore(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.NoPCHs;
		bUseUnity = false;
		PrivateDependencyModuleNames.Add("Core");
	}
}
