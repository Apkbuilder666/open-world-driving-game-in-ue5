#include "SaltGameInstance.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "SaltAssets.h"

void USaltGameInstance::Init()
{
	Super::Init();
	const IAssetRegistry& Reg = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
	TArray<FAssetData> Found;
	Reg.GetAssetsByPath(TEXT("/Game/Cars/Data"), Found);
	for (const FAssetData& A : Found) { if (USaltCarAsset* C = Cast<USaltCarAsset>(A.GetAsset())) { if (C->Resolve()) { Cars.Add(C); } } }
	// Cars with a JSON file but no Data Asset yet still work.
	TArray<FString> Files;
	IFileManager::Get().FindFiles(Files, *(FPaths::ProjectContentDir() / TEXT("Data/Cars/*.json")), true, false);
	for (const FString& F : Files)
	{
		const FName Id(*FPaths::GetBaseFilename(F));
		if (Cars.ContainsByPredicate([&](const USaltCarAsset* C) { return C->CarId == Id; })) { continue; }
		USaltCarAsset* C = NewObject<USaltCarAsset>(this); C->CarId = Id;
		if (C->Resolve()) { Cars.Add(C); }
	}
	Cars.Sort([](const USaltCarAsset& A, const USaltCarAsset& B) { return A.Spec.Price < B.Spec.Price; });
	Found.Reset(); Reg.GetAssetsByPath(TEXT("/Game/Missions"), Found);
	for (const FAssetData& A : Found) { if (USaltMissionAsset* M = Cast<USaltMissionAsset>(A.GetAsset())) { Missions.Add(M); } }
	if (!LoadCareer()) { Career.NewGame(); }
	UE_LOG(LogSalt, Log, TEXT("%d cars, %d mission assets, player owns %d"), Cars.Num(), Missions.Num(), static_cast<int32>(Career.Cars.size()));
}

USaltCarAsset* USaltGameInstance::FindCar(const std::string& Id) const { for (USaltCarAsset* C : Cars) { if (C->Spec.Id == Id) { return C; } } return nullptr; }
USaltMissionAsset* USaltGameInstance::FindMission(const std::string& Id) const { const FName N(*Salt::ToStr(Id)); for (USaltMissionAsset* M : Missions) { if (M->MissionId == N) { return M; } } return nullptr; }
const dc::CarSpec* USaltGameInstance::CurrentSpec() const { const USaltCarAsset* C = FindCar(Career.Current().Id); return C ? &C->Spec : nullptr; }
FString USaltGameInstance::SavePath() const { return FPaths::ProjectSavedDir() / TEXT("SaveGames/career.salt"); }
bool USaltGameInstance::HasSave() const { return FPaths::FileExists(SavePath()); }

bool USaltGameInstance::SaveCareer()
{
	const FString Path = SavePath(), Tmp = Path + TEXT(".tmp"), Bak = Path + TEXT(".bak");
	if (!FFileHelper::SaveStringToFile(Salt::ToStr(Career.Save()), *Tmp, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)) { UE_LOG(LogSalt, Error, TEXT("Could not write %s"), *Tmp); return false; }
	IFileManager& Fm = IFileManager::Get();
	if (Fm.FileExists(*Path)) { Fm.Move(*Bak, *Path, true, true); }
	return Fm.Move(*Path, *Tmp, true, true);
}

bool USaltGameInstance::LoadCareer()
{
	for (const FString& P : { SavePath(), SavePath() + TEXT(".bak") })
	{
		FString Text; std::string Err;
		if (!FPaths::FileExists(P) || !FFileHelper::LoadFileToString(Text, *P)) { continue; }
		dc::Career Loaded;
		if (Loaded.Load(Salt::ToStd(Text), &Err))
		{
			// Drop cars that no longer exist in the catalogue rather than failing the whole save.
			for (size_t I = Loaded.Cars.size(); I-- > 0;) { if (!FindCar(Loaded.Cars[I].Id)) { Loaded.Cars.erase(Loaded.Cars.begin() + static_cast<int64>(I)); } }
			if (Loaded.Cars.empty()) { continue; }
			Loaded.CurrentCar = FMath::Clamp(Loaded.CurrentCar, 0, static_cast<int32>(Loaded.Cars.size()) - 1);
			Career = Loaded; return true;
		}
		UE_LOG(LogSalt, Warning, TEXT("%s: %s"), *P, *Salt::ToStr(Err));
	}
	return false;
}
void USaltGameInstance::NewCareer() { Career.NewGame(); SaveCareer(); }
