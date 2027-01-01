#include "SaltSettings.h"
#include "Engine/Engine.h"
#include "HAL/IConsoleManager.h"

static void SetCVar(const TCHAR* Name, float Value)
{
	if (IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(Name)) { V->Set(Value, ECVF_SetByGameSetting); }
}

USaltUserSettings* USaltUserSettings::Get() { return GEngine ? Cast<USaltUserSettings>(GEngine->GetGameUserSettings()) : nullptr; }

void USaltUserSettings::SetToDefaults()
{
	Super::SetToDefaults();
	Preset = ESaltPreset::High; Size = ESaltResolution::FullHD;
}

void USaltUserSettings::ApplySettings(bool bCheckForCommandLineOverrides)
{
	SetScreenResolution(Size == ESaltResolution::QuadHD ? FIntPoint(2560, 1440) : FIntPoint(1920, 1080));
	SetOverallScalabilityLevel(Preset == ESaltPreset::Ultra ? 3 : 2);
	SetResolutionScaleValueEx(100.f);
	SetDynamicResolutionEnabled(false);
	SetFrameRateLimit(60.f);
	Super::ApplySettings(bCheckForCommandLineOverrides);
	SetCVar(TEXT("r.Lumen.HardwareRayTracing"), bHardwareRayTracing ? 1.f : 0.f);
	SetCVar(TEXT("r.MotionBlurQuality"), bMotionBlur ? (Preset == ESaltPreset::Ultra ? 4.f : 3.f) : 0.f);
	LockNativeRendering();
}

void USaltUserSettings::LockNativeRendering()
{
	SetCVar(TEXT("r.ScreenPercentage"), 100.f);
	SetCVar(TEXT("r.SecondaryScreenPercentage.GameViewport"), 100.f);
	SetCVar(TEXT("r.DynamicRes.OperationMode"), 0.f);
	SetCVar(TEXT("r.AntiAliasingMethod"), 4.f);
	SetCVar(TEXT("t.MaxFPS"), 60.f);
}
