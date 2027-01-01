#pragma once
#include "CoreMinimal.h"
#include "DcRoad.h"
#include "DcSky.h"
#include "Subsystems/WorldSubsystem.h"
#include "SaltWorld.generated.h"

class UMaterialParameterCollection;

/** Owns the road graph, the clock and the weather, and publishes them to materials through MPC_World. */
UCLASS()
class SALTLINE_API USaltWorldSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()
public:
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(USaltWorldSubsystem, STATGROUP_Tickables); }
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override { return WorldType == EWorldType::Game || WorldType == EWorldType::PIE; }

	static USaltWorldSubsystem* Get(const UObject* Context);
	bool IsReady() const { return bReady; }

	UFUNCTION(BlueprintCallable, Category = "Saltline") void SetHour(float Hour) { Sky.Hour = Hour; }
	UFUNCTION(BlueprintCallable, Category = "Saltline") float GetHour() const { return Sky.Hour; }
	UFUNCTION(BlueprintCallable, Category = "Saltline") void SetWeather(int32 Index, bool bInstant) { Sky.SetWeather(static_cast<dc::Weather>(FMath::Clamp(Index, 0, 4)), bInstant); }

	dc::Json World;
	dc::Json Instances;
	dc::RoadNetwork Roads;
	dc::SkyClock Sky;

private:
	UPROPERTY(Transient) TObjectPtr<UMaterialParameterCollection> Mpc;
	bool bReady = false;
};
