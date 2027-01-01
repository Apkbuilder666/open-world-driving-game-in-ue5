#include "SaltCore.h"
#if __has_include("MetasoundFrontendModuleRegistrationMacros.h")
#include "MetasoundFrontendModuleRegistrationMacros.h"
#define SALT_METASOUND_MODULE_LIST 1
#else
#include "MetasoundFrontendRegistries.h"
#define SALT_METASOUND_MODULE_LIST 0
#endif
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"

DEFINE_LOG_CATEGORY(LogSalt);

bool Salt::LoadDataJson(const FString& Name, dc::Json& Out)
{
	const FString Path = FPaths::ProjectContentDir() / TEXT("Data") / Name;
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *Path)) { UE_LOG(LogSalt, Error, TEXT("Missing data file %s"), *Path); return false; }
	std::string Err;
	if (!dc::Json::Parse(ToStd(Text), Out, &Err)) { UE_LOG(LogSalt, Error, TEXT("%s: %s"), *Path, *ToStr(Err)); return false; }
	return true;
}

// Newer engines register MetaSound nodes per module; older ones use one global list.
#if SALT_METASOUND_MODULE_LIST
METASOUND_IMPLEMENT_MODULE_REGISTRATION_LIST
#endif

class FSaltlineModule : public FDefaultGameModuleImpl
{
public:
	virtual void StartupModule() override
	{
		FDefaultGameModuleImpl::StartupModule();
#if SALT_METASOUND_MODULE_LIST
		METASOUND_REGISTER_ITEMS_IN_MODULE
#else
		FMetasoundFrontendRegistryContainer::Get()->RegisterPendingNodes();
#endif
	}
	virtual void ShutdownModule() override
	{
#if SALT_METASOUND_MODULE_LIST
		METASOUND_UNREGISTER_ITEMS_IN_MODULE
#endif
		FDefaultGameModuleImpl::ShutdownModule();
	}
};
IMPLEMENT_PRIMARY_GAME_MODULE(FSaltlineModule, Saltline, "Saltline");
