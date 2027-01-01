#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SaltSky.generated.h"

class UDirectionalLightComponent;
class UExponentialHeightFogComponent;
class UPostProcessComponent;
class USkyAtmosphereComponent;
class USkyLightComponent;
class USpotLightComponent;
class UStaticMeshComponent;
class UVolumetricCloudComponent;

/** Sun, moon, atmosphere, clouds, fog, exposure and grade, all driven by the world clock. Also runs the street-lamp light pool and rain. */
UCLASS(Blueprintable)
class SALTLINE_API ASaltSky : public AActor
{
	GENERATED_BODY()
public:
	ASaltSky();
	virtual void BeginPlay() override;
	virtual void Tick(float Dt) override;

	/** Light levels share one scale on which the noon sun is 9 lux, not 100,000. Street lamps give about 0.4 lux at the kerb. */
	UPROPERTY(EditAnywhere, Category = "Light") float SunLux = 9.f;
	UPROPERTY(EditAnywhere, Category = "Light") float MoonLux = 0.045f;
	UPROPERTY(EditAnywhere, Category = "Light") float LampCandela = 18.f;
	/** Real lights near the camera. Every other lamp is emissive only. */
	UPROPERTY(EditAnywhere, Category = "Light", meta = (ClampMin = "0", ClampMax = "64")) int32 LampPool = 20;
	/** Exposure limits (EV100) by day and by night. A narrow range stops the picture pumping. */
	UPROPERTY(EditAnywhere, Category = "Exposure") FVector2D DayEv = FVector2D(0.6, 2.2);
	UPROPERTY(EditAnywhere, Category = "Exposure") FVector2D NightEv = FVector2D(-3.4, -1.6);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sky") TObjectPtr<UPostProcessComponent> Post;

private:
	void UpdateLamps(const FVector& Eye, float Level);
	UPROPERTY(VisibleAnywhere, Category = "Sky") TObjectPtr<UDirectionalLightComponent> Sun;
	UPROPERTY(VisibleAnywhere, Category = "Sky") TObjectPtr<UDirectionalLightComponent> Moon;
	UPROPERTY(VisibleAnywhere, Category = "Sky") TObjectPtr<USkyAtmosphereComponent> Atmosphere;
	UPROPERTY(VisibleAnywhere, Category = "Sky") TObjectPtr<USkyLightComponent> SkyLight;
	UPROPERTY(VisibleAnywhere, Category = "Sky") TObjectPtr<UVolumetricCloudComponent> Clouds;
	UPROPERTY(VisibleAnywhere, Category = "Sky") TObjectPtr<UExponentialHeightFogComponent> Fog;
	UPROPERTY(VisibleAnywhere, Category = "Sky") TObjectPtr<UStaticMeshComponent> RainShell;
	UPROPERTY(Transient) TArray<TObjectPtr<USpotLightComponent>> Lamps;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> CloudMid;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> RainMid;
	TArray<FVector> LampSpots;
	TArray<int32> LampOrder;
	float LampTimer = 0;
};
