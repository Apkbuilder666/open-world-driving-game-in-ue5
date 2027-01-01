#pragma once
#include "CoreMinimal.h"
#include "GameFramework/GameUserSettings.h"
#include "SaltSettings.generated.h"

UENUM() enum class ESaltPreset : uint8 { High, Ultra };
UENUM() enum class ESaltResolution : uint8 { FullHD, QuadHD };

/** Two resolutions, two presets, always native. Anything that would lower internal resolution is forced off here. */
UCLASS(config = GameUserSettings, configdonotcheckdefaults)
class SALTLINE_API USaltUserSettings : public UGameUserSettings
{
	GENERATED_BODY()
public:
	UPROPERTY(config) ESaltPreset Preset = ESaltPreset::High;
	UPROPERTY(config) ESaltResolution Size = ESaltResolution::FullHD;
	UPROPERTY(config) bool bHardwareRayTracing = false;
	UPROPERTY(config) bool bMph = false;
	UPROPERTY(config) bool bAbs = true;
	UPROPERTY(config) bool bTraction = true;
	UPROPERTY(config) bool bStability = true;
	UPROPERTY(config) bool bManualGears = false;
	UPROPERTY(config) bool bMotionBlur = true;
	UPROPERTY(config) float Volume = 0.8f;

	static USaltUserSettings* Get();
	virtual void ApplySettings(bool bCheckForCommandLineOverrides) override;
	virtual void SetToDefaults() override;
	/** Re-asserts 100% screen percentage and the 60 fps cap. */
	static void LockNativeRendering();
};
