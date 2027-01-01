#pragma once
#include "CoreMinimal.h"
#include "DcCareer.h"
#include "Engine/GameInstance.h"
#include "SaltGameInstance.generated.h"

class USaltCarAsset;
class USaltMissionAsset;

/** Car catalogue and the player's career. Saves are written to a temporary file first, with the previous save kept as a backup. */
UCLASS()
class SALTLINE_API USaltGameInstance : public UGameInstance
{
	GENERATED_BODY()
public:
	virtual void Init() override;

	USaltCarAsset* FindCar(const std::string& Id) const;
	USaltMissionAsset* FindMission(const std::string& Id) const;
	const TArray<TObjectPtr<USaltCarAsset>>& GetCars() const { return Cars; }
	/** Spec of the car the player is driving, before upgrades. */
	const dc::CarSpec* CurrentSpec() const;

	bool HasSave() const;
	bool SaveCareer();
	bool LoadCareer();
	void NewCareer();

	dc::Career Career;

private:
	FString SavePath() const;
	UPROPERTY(Transient) TArray<TObjectPtr<USaltCarAsset>> Cars;
	UPROPERTY(Transient) TArray<TObjectPtr<USaltMissionAsset>> Missions;
};
