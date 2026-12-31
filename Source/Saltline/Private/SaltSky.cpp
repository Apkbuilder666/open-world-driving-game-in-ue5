#include "SaltSky.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Engine/StaticMesh.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "SaltCore.h"
#include "SaltWorld.h"

ASaltSky::ASaltSky()
{
	PrimaryActorTick.bCanEverTick = true;
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
	Atmosphere = CreateDefaultSubobject<USkyAtmosphereComponent>(TEXT("Atmosphere")); Atmosphere->SetupAttachment(Root);

	Sun = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("Sun")); Sun->SetupAttachment(Root);
	Sun->SetMobility(EComponentMobility::Movable); Sun->bAtmosphereSunLight = true; Sun->AtmosphereSunLightIndex = 0; Sun->LightSourceAngle = 0.53f;
	Sun->bCastCloudShadows = true; Sun->CloudShadowStrength = 0.8f; Sun->DynamicShadowDistanceMovableLight = 20000.f;
	Moon = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("Moon")); Moon->SetupAttachment(Root);
	Moon->SetMobility(EComponentMobility::Movable); Moon->bAtmosphereSunLight = true; Moon->AtmosphereSunLightIndex = 1; Moon->SetLightColor(FLinearColor(0.62f, 0.74f, 1.f)); Moon->ForwardShadingPriority = 0;

	SkyLight = CreateDefaultSubobject<USkyLightComponent>(TEXT("SkyLight")); SkyLight->SetupAttachment(Root);
	SkyLight->SetMobility(EComponentMobility::Movable); SkyLight->bRealTimeCapture = true; SkyLight->bLowerHemisphereIsBlack = false;
	Clouds = CreateDefaultSubobject<UVolumetricCloudComponent>(TEXT("Clouds")); Clouds->SetupAttachment(Root);
	Clouds->LayerBottomAltitude = 1.6f; Clouds->LayerHeight = 3.2f;
	Fog = CreateDefaultSubobject<UExponentialHeightFogComponent>(TEXT("Fog")); Fog->SetupAttachment(Root);
	Fog->SetVolumetricFog(true); Fog->SetFogHeightFalloff(0.12f);

	RainShell = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RainShell")); RainShell->SetupAttachment(Root);
	RainShell->SetCollisionEnabled(ECollisionEnabled::NoCollision); RainShell->SetCastShadow(false); RainShell->SetVisibility(false); RainShell->SetUsingAbsoluteLocation(true); RainShell->SetUsingAbsoluteRotation(true);

	Post = CreateDefaultSubobject<UPostProcessComponent>(TEXT("Post")); Post->SetupAttachment(Root);
	Post->bUnbound = true;
	FPostProcessSettings& P = Post->Settings;
	P.bOverride_AutoExposureMethod = true; P.AutoExposureMethod = AEM_Histogram;
	P.bOverride_AutoExposureMinBrightness = true; P.bOverride_AutoExposureMaxBrightness = true;
	P.bOverride_AutoExposureSpeedUp = true; P.AutoExposureSpeedUp = 2.2f; P.bOverride_AutoExposureSpeedDown = true; P.AutoExposureSpeedDown = 1.2f;
	P.bOverride_AutoExposureBias = true; P.AutoExposureBias = 0.f;
	P.bOverride_BloomIntensity = true; P.BloomIntensity = 0.32f; P.bOverride_BloomThreshold = true; P.BloomThreshold = 1.0f;
	P.bOverride_MotionBlurAmount = true; P.MotionBlurAmount = 0.38f; P.bOverride_MotionBlurMax = true; P.MotionBlurMax = 3.5f; P.bOverride_MotionBlurTargetFPS = true; P.MotionBlurTargetFPS = 60;
	P.bOverride_VignetteIntensity = true; P.VignetteIntensity = 0.28f;
	P.bOverride_FilmSlope = true; P.FilmSlope = 0.90f; P.bOverride_FilmToe = true; P.FilmToe = 0.53f; P.bOverride_FilmShoulder = true; P.FilmShoulder = 0.25f;
	P.bOverride_ColorSaturation = true; P.ColorSaturation = FVector4(1.04, 1.04, 1.04, 1.0); P.bOverride_ColorContrast = true; P.ColorContrast = FVector4(1.03, 1.03, 1.03, 1.0);
	P.bOverride_ColorGainShadows = true; P.ColorGainShadows = FVector4(0.98, 1.0, 1.05, 1.0); P.bOverride_ColorGainHighlights = true; P.ColorGainHighlights = FVector4(1.03, 1.0, 0.97, 1.0);
	P.bOverride_DynamicGlobalIlluminationMethod = true; P.DynamicGlobalIlluminationMethod = EDynamicGlobalIlluminationMethod::Lumen;
	P.bOverride_ReflectionMethod = true; P.ReflectionMethod = EReflectionMethod::Lumen;
	P.bOverride_DepthOfFieldFstop = true; P.DepthOfFieldFstop = 32.f;       // photo and replay modes open the lens
}

void ASaltSky::BeginPlay()
{
	Super::BeginPlay();
	if (UMaterialInterface* M = Salt::Load<UMaterialInterface>(TEXT("/Engine/EngineSky/VolumetricClouds/m_SimpleVolumetricCloud_Inst.m_SimpleVolumetricCloud_Inst"))) { CloudMid = UMaterialInstanceDynamic::Create(M, this); Clouds->SetMaterial(CloudMid); }
	if (UStaticMesh* Shell = Salt::Load<UStaticMesh>(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"))) { RainShell->SetStaticMesh(Shell); RainShell->SetWorldScale3D(FVector(5.0, 5.0, 12.0)); }
	if (UMaterialInterface* M = Salt::Load<UMaterialInterface>(TEXT("/Game/Materials/M_Rain.M_Rain"))) { RainMid = UMaterialInstanceDynamic::Create(M, this); RainShell->SetMaterial(0, RainMid); }

	if (const USaltWorldSubsystem* W = USaltWorldSubsystem::Get(this))
	{
		const auto Gather = [&](const char* Name, double Out, double Up)
		{
			const dc::Json& L = W->Instances[Name];
			for (size_t I = 0; I < L.Size(); ++I) { const double Yaw = FMath::DegreesToRadians(L[I][3].AsNum()); LampSpots.Add(FVector(L[I][size_t(0)].AsNum() + FMath::Cos(Yaw) * Out, L[I][1].AsNum() + FMath::Sin(Yaw) * Out, L[I][2].AsNum() + Up) * 100.0); }
		};
		Gather("lamp_city", 1.6, 6.9); Gather("lamp_road", 2.45, 9.0);
	}
	for (int32 I = 0; I < LampPool; ++I)
	{
		USpotLightComponent* L = NewObject<USpotLightComponent>(this);
		L->SetupAttachment(GetRootComponent()); L->SetMobility(EComponentMobility::Movable); L->SetUsingAbsoluteLocation(true); L->SetUsingAbsoluteRotation(true);
		L->SetIntensityUnits(ELightUnits::Candelas); L->SetInnerConeAngle(38.f); L->SetOuterConeAngle(68.f); L->SetAttenuationRadius(2400.f); L->SetLightColor(FLinearColor(1.f, 0.72f, 0.42f));
		L->SetCastShadows(false); L->SetVisibility(false); L->SetWorldRotation(FRotator(-90, 0, 0));
		L->RegisterComponent(); Lamps.Add(L);
	}
}

void ASaltSky::UpdateLamps(const FVector& Eye, float Level)
{
	if (Level <= 0.02f || LampSpots.IsEmpty()) { for (USpotLightComponent* L : Lamps) { L->SetVisibility(false); } return; }
	LampOrder.SetNum(LampSpots.Num(), EAllowShrinking::No);
	for (int32 I = 0; I < LampOrder.Num(); ++I) { LampOrder[I] = I; }
	LampOrder.Sort([&](int32 A, int32 B) { return FVector::DistSquared2D(LampSpots[A], Eye) < FVector::DistSquared2D(LampSpots[B], Eye); });
	for (int32 I = 0; I < Lamps.Num(); ++I)
	{
		const bool bOn = I < LampOrder.Num();
		Lamps[I]->SetVisibility(bOn);
		if (bOn) { Lamps[I]->SetWorldLocation(LampSpots[LampOrder[I]]); Lamps[I]->SetIntensity(LampCandela * Level); }
	}
}

void ASaltSky::Tick(float Dt)
{
	Super::Tick(Dt);
	const USaltWorldSubsystem* W = USaltWorldSubsystem::Get(this);
	if (!W) { return; }
	const dc::SunState S = W->Sky.Sun();
	const dc::WeatherLook& L = W->Sky.Now;
	Sun->SetWorldRotation(FRotator(-S.ElevationDeg, S.AzimuthDeg + 180.0, 0));
	const float Up = FMath::Clamp((static_cast<float>(S.ElevationDeg) + 5.f) / 9.f, 0.f, 1.f), Night = 1.f - Up;
	Sun->SetIntensity(SunLux * Up * L.SunScale); Sun->SetVisibility(Up > 0.f);
	Moon->SetWorldRotation(FRotator(-S.MoonElevationDeg, S.MoonAzimuthDeg + 180.0, 0));
	Moon->SetIntensity(MoonLux * Night * L.SunScale); Moon->SetVisibility(Night > 0.05f);
	Sun->SetCastShadows(Up > 0.02f); Moon->SetCastShadows(Up <= 0.02f);          // one shadowed directional light at a time
	Fog->SetFogDensity(static_cast<float>(L.Fog)); Fog->SetVolumetricFogScatteringDistribution(0.35f);
	if (CloudMid) { CloudMid->SetScalarParameterValue(TEXT("CloudCoverage"), static_cast<float>(L.Cloud)); }

	FPostProcessSettings& P = Post->Settings;
	const FVector2D Ev = FMath::Lerp(NightEv, DayEv, static_cast<double>(Up));
	P.AutoExposureMinBrightness = Ev.X; P.AutoExposureMaxBrightness = Ev.Y;
	P.ColorSaturation.W = FMath::Lerp(1.0, 0.94, L.Rain);

	const APlayerCameraManager* Cam = UGameplayStatics::GetPlayerCameraManager(this, 0);
	const FVector Eye = Cam ? Cam->GetCameraLocation() : FVector::ZeroVector;
	LampTimer -= Dt;
	if (LampTimer <= 0.f) { LampTimer = 0.25f; UpdateLamps(Eye, static_cast<float>(S.LampLevel)); }

	const bool bRain = L.Rain > 0.02;
	RainShell->SetVisibility(bRain && RainMid);
	if (bRain && RainMid)
	{   // Streaks lean with the car's speed.
		const APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0);
		const FVector V = Pawn ? Pawn->GetVelocity() : FVector::ZeroVector;
		const FVector Axis = (FVector(0, 0, 900) + V.GetClampedToMaxSize(2500.0) * 0.35).GetSafeNormal();
		RainShell->SetWorldLocationAndRotation(Eye, FRotationMatrix::MakeFromZ(Axis).ToQuat());
		RainMid->SetScalarParameterValue(TEXT("Amount"), static_cast<float>(L.Rain));
	}
}
