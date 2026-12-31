#pragma once
#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "DcVehicle.h"
#include "SaltAudio.generated.h"

class UAudioComponent;

/**
 * Engine, tyre and wind sound for one car. Builds a MetaSound source around the "Saltline Engine" node at runtime,
 * so no audio assets are needed. To use an authored MetaSound instead, set OverrideSound: it receives the same inputs
 * (RPM, Load, Slip, Speed, Wet, Cylinders, Redline, Electric).
 */
UCLASS(ClassGroup = (Saltline))
class SALTLINE_API USaltEngineAudio : public USceneComponent
{
	GENERATED_BODY()
public:
	void Configure(const dc::CarSpec& Spec, bool bIsPlayer);
	void Update(float Rpm, float Load, float Slip, float SpeedMs, float Wet);
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	UPROPERTY(EditAnywhere, Category = "Audio") TObjectPtr<USoundBase> OverrideSound;

private:
	UPROPERTY(Transient) TObjectPtr<UAudioComponent> Voice;
	UPROPERTY(Transient) TObjectPtr<UObject> Builder;
	UPROPERTY(Transient) TObjectPtr<USoundAttenuation> Falloff;
	USoundBase* BuildSource();
};
