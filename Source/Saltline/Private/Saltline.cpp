#include "SaltCore.h"
#include "MetasoundFrontendRegistries.h"
#include "MetasoundNodeRegistrationMacro.h"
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

class FSaltlineModule : public FDefaultGameModuleImpl
{
public:
	virtual void StartupModule() override
	{
		FMetasoundFrontendRegistryContainer::Get()->RegisterPendingNodes();
	}
};
IMPLEMENT_PRIMARY_GAME_MODULE(FSaltlineModule, Saltline, "Saltline");
