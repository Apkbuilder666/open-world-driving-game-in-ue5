#pragma once
#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "SaltCore.h"
#include "SaltAssets.generated.h"

class UStaticMesh;

/** One car. Numbers live in Content/Data/Cars/<Id>.json, shared with the headless tests; this asset adds meshes and feel overrides. */
UCLASS(BlueprintType)
class SALTLINE_API USaltCarAsset : public UPrimaryDataAsset
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Car") FName CarId;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Meshes") TSoftObjectPtr<UStaticMesh> Body;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Meshes") TSoftObjectPtr<UStaticMesh> Glass;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Meshes") TSoftObjectPtr<UStaticMesh> Interior;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Meshes") TSoftObjectPtr<UStaticMesh> Wheel;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Meshes") TSoftObjectPtr<UStaticMesh> Caliper;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Meshes") TSoftObjectPtr<UStaticMesh> Steering;
	/** Corrections from the in-engine handling test, so Chaos lands on the same figures as the reference model. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Calibration", meta = (ClampMin = "0.5", ClampMax = "2.0")) float DriveTorqueScale = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Calibration", meta = (ClampMin = "0.5", ClampMax = "2.0")) float GripScale = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Calibration", meta = (ClampMin = "0.5", ClampMax = "2.0")) float DragScale = 1.f;

	virtual FPrimaryAssetId GetPrimaryAssetId() const override { return FPrimaryAssetId(TEXT("SaltCarAsset"), GetFName()); }

	dc::CarSpec Spec;
	/** Fills Spec, and any mesh left empty, from the naming convention. */
	bool Resolve();
};

UENUM(BlueprintType)
enum class ESaltMissionKind : uint8 { Race, TimeTrial, Delivery };

/** Race, time trial or delivery. Routes come from world.json by Id; text and rewards can be overridden here. */
UCLASS(BlueprintType)
class SALTLINE_API USaltMissionAsset : public UPrimaryDataAsset
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mission") FName MissionId;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mission") ESaltMissionKind Kind = ESaltMissionKind::Race;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mission") FText Title;
	/** 0 keeps the value from world.json. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mission", meta = (ClampMin = "0")) int32 RewardOverride = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mission", meta = (ClampMin = "0.6", ClampMax = "1.0")) float RivalSkill = 0.88f;

	virtual FPrimaryAssetId GetPrimaryAssetId() const override { return FPrimaryAssetId(TEXT("SaltMissionAsset"), GetFName()); }
};
