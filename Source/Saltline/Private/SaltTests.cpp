#include "SaltTests.h"
#include "Components/StaticMeshComponent.h"
#include "DynamicRHI.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/PlatformMemory.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "SaltAssets.h"
#include "SaltCarPawn.h"
#include "SaltCore.h"
#include "SaltGameInstance.h"
#include "SaltPlayer.h"
#include "SaltSettings.h"
#include "SaltTraffic.h"
#include "SaltWorld.h"
#include "UnrealClient.h"

ASaltTestDirector::ASaltTestDirector() { PrimaryActorTick.bCanEverTick = true; }
bool ASaltTestDirector::IsRequested() { FString N; return FParse::Value(FCommandLine::Get(), TEXT("SaltTest="), N); }
ASaltCarPawn* ASaltTestDirector::Car() const { return Cast<ASaltCarPawn>(UGameplayStatics::GetPlayerPawn(this, 0)); }

void ASaltTestDirector::BeginPlay()
{
	Super::BeginPlay();
	FParse::Value(FCommandLine::Get(), TEXT("SaltTest="), Name);
	Report = dc::Json::MakeObject(); Rows = dc::Json::MakeArray(); Report.Set("test", Salt::ToStd(Name));
	if (const USaltUserSettings* S = USaltUserSettings::Get()) { Report.Set("resolution", S->Size == ESaltResolution::QuadHD ? "2560x1440" : "1920x1080").Set("preset", S->Preset == ESaltPreset::Ultra ? "Ultra" : "High"); }
	UE_LOG(LogSalt, Display, TEXT("Test started: %s"), *Name);
	if (Name == TEXT("Handling"))
	{   // A 4 km slab high above the island, away from all scenery.
		AStaticMeshActor* A = GetWorld()->SpawnActor<AStaticMeshActor>(FVector(0, 0, 60000), FRotator::ZeroRotator); UStaticMeshComponent* M = A->GetStaticMeshComponent();
		M->SetMobility(EComponentMobility::Movable); M->SetStaticMesh(Salt::Load<UStaticMesh>(TEXT("/Engine/BasicShapes/Cube.Cube"))); A->SetActorScale3D(FVector(6000, 60, 1));
	}
	if (Name == TEXT("Traffic")) { for (TActorIterator<ASaltTraffic> It(GetWorld()); It; ++It) { It->bRecycle = false; } }
}

void ASaltTestDirector::Require(bool bOk, const FString& What) { if (!bOk) { ++Fails; } UE_LOG(LogSalt, Display, TEXT("%s  %s"), bOk ? TEXT("PASS") : TEXT("FAIL"), *What); }

void ASaltTestDirector::Finish(bool bPass)
{
	bDone = true; Report.Set("rows", Rows).Set("pass", bPass).Set("seconds", Total);
	if (Frames > 0) { Report.Set("meanFrameMs", FrameSum / Frames).Set("meanGpuMs", GpuSum / Frames).Set("worstFrameMs", WorstMs).Set("worstGpuMs", WorstGpu).Set("hitches", Hitches); }
	const FString Path = FPaths::ProjectSavedDir() / TEXT("SaltTests") / (Name + TEXT(".json")); FFileHelper::SaveStringToFile(Salt::ToStr(Report.Dump()), *Path);
	UE_LOG(LogSalt, Display, TEXT("Test %s: %s. Report: %s"), *Name, bPass ? TEXT("PASSED") : TEXT("FAILED"), *Path);
	FPlatformMisc::RequestExitWithStatus(false, bPass ? 0 : 1);
}

void ASaltTestDirector::MeasureFrame(float Dt)
{
	const double Ms = Dt * 1000.0, Gpu = FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles()); ++Frames; FrameSum += Ms; GpuSum += Gpu; WorstMs = FMath::Max(WorstMs, Ms); WorstGpu = FMath::Max(WorstGpu, Gpu); Hitches += Ms > 33.4;
}

void ASaltTestDirector::Tick(float Dt)
{
	Super::Tick(Dt); const USaltWorldSubsystem* W = USaltWorldSubsystem::Get(this);
	if (bDone || !W || !W->IsReady()) { return; }
	Total += Dt; Timer += Dt;
	if (Name == TEXT("Handling")) { TickHandling(Dt); } else if (Name == TEXT("Drive")) { TickDrive(Dt); } else if (Name == TEXT("Shots")) { TickShots(Dt); } else if (Name == TEXT("Traffic")) { TickTraffic(Dt); } else if (Name == TEXT("Soak")) { TickSoak(Dt); }
	else { UE_LOG(LogSalt, Error, TEXT("Unknown test %s"), *Name); Finish(false); }
}

// M1: settle, launch, run to top speed, then stop from 100 km/h.
void ASaltTestDirector::TickHandling(float Dt)
{
	const USaltGameInstance* Gi = GetGameInstance<USaltGameInstance>(); const auto& Cars = Gi->GetCars(); const FVector Start(-295000, 0, 60051);
	const auto Go = [&](int32 S) { Step = S; Timer = 0; };
	if (Step == 0)
	{
		if (Index >= Cars.Num()) { Finish(Fails == 0 && Cars.Num() > 0); return; }
		if (TestCar) { TestCar->Destroy(); }
		FActorSpawnParameters Sp; Sp.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn; TestCar = GetWorld()->SpawnActor<ASaltCarPawn>(ASaltCarPawn::StaticClass(), FTransform(Start + FVector(0, 0, 100)), Sp);
		TestCar->ForceSurface = 0; TestCar->Setup(Cars[Index], dc::Upgrades(), dc::Damage(), 0, false); TestCar->PlaceAt(Start, 0); Zero100 = Top = -1; Go(1); return;
	}
	const float V = TestCar->SpeedMs() * 3.6f; const dc::CarSpec& S = Cars[Index]->Spec;
	if (Step == 1) { TestCar->SetControls(0, 1, 0, true); if (Timer > 2.f) { Go(2); } return; }
	if (Step == 2) { TestCar->SetControls(1, 0, 0, false); if (Zero100 < 0 && V >= 100.f) { Zero100 = Timer; } Top = FMath::Max(Top, static_cast<double>(V)); if (Timer > 60.f || TestCar->GetActorLocation().X > 270000.0) { TestCar->PlaceAt(Start, 0); Go(3); } return; }
	if (Step == 3) { TestCar->SetControls(1, 0, 0, false); if (V > 103.f) { Go(4); bTrap = false; } else if (Timer > 40.f) { Go(5); BrakeFrom = -1; } return; }
	if (Step == 4) { TestCar->SetControls(0, 1, 0, false); if (!bTrap && V <= 100.f) { bTrap = true; BrakeAt = TestCar->GetActorLocation(); } if (V < 1.f || Timer > 15.f) { BrakeFrom = bTrap ? FVector::Dist2D(BrakeAt, TestCar->GetActorLocation()) * 0.01 : -1; Go(5); } return; }
	const auto Off = [](double Got, double Want) { return Got > 0 && Want > 0 ? Got / Want - 1.0 : 1.0; }; const double A = Off(Zero100, S.Target.ZeroTo100), B = Off(BrakeFrom, S.Target.Brake100To0), C = Off(Top, S.Target.TopSpeedKmh);
	Require(FMath::Abs(A) <= .1 && FMath::Abs(B) <= .1, FString::Printf(TEXT("%-14s 0-100 %.2f s (%+.0f%%)  100-0 %.1f m (%+.0f%%)  top %.0f km/h (%+.0f%%)"), *Salt::ToStr(S.Id), Zero100, A * 100, BrakeFrom, B * 100, Top, C * 100));
	dc::Json R = dc::Json::MakeObject(); R.Set("car", S.Id).Set("zeroTo100", Zero100).Set("brake100", BrakeFrom).Set("top", Top).Set("errAccel", A).Set("errBrake", B).Set("errTop", C);
	R.Set("suggestDrive", FMath::Clamp(Cars[Index]->DriveTorqueScale * (1.0 + A), .5, 2.0)).Set("suggestGrip", FMath::Clamp(Cars[Index]->GripScale * (1.0 + B), .5, 2.0)).Set("suggestDrag", FMath::Clamp(Cars[Index]->DragScale * FMath::Pow(1.0 + C, 3.0), .5, 2.0)); Rows.Push(R);
	++Index; Go(0);
}

// M2: one pass over every road at a brisk pace, watching frame time and the ground.
bool ASaltTestDirector::NextRoad()
{
	const USaltWorldSubsystem* W = USaltWorldSubsystem::Get(this); ASaltCarPawn* C = Car(); if (Index >= static_cast<int32>(W->Roads.Edges.size())) { return false; }
	const dc::RoadEdge& E = W->Roads.Edges[static_cast<size_t>(Index)]; dc::Path P; W->Roads.MakePath({ E.A, E.B }, false, P); TSharedPtr<dc::RaceLine> L = MakeShared<dc::RaceLine>(); L->Build(W->Roads, P, C->GetSpec(), 0);
	dc::Vec2 D; const dc::Vec3 S = L->Line.At(2, &D); C->PlaceAt(Salt::ToUE(S), FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X))); C->SetAutopilot(L, .8f, 2.f); PathLength = L->Line.Length(); Timer = 0; return true;
}
void ASaltTestDirector::TickDrive(float Dt)
{
	ASaltCarPawn* C = Car(); if (!C) { return; } if (Step == 0) { if (Timer > 6.f) { Step = 1; NextRoad(); } return; }
	if (Timer > 2.f) { MeasureFrame(Dt); }                                                    // the first moments after a teleport stream in; normal driving never jumps
	const USaltWorldSubsystem* W = USaltWorldSubsystem::Get(this); const dc::RoadHit H = W->Roads.Nearest(Salt::ToCore2(C->GetActorLocation())); const bool bFell = H.Edge < 0 || C->GetActorLocation().Z * .01 < H.P.Z - 3.0;
	const bool bArrived = C->Brain.Progress > PathLength - 6.0, bLate = Timer > 25.0 + PathLength / 5.0;
	if (bArrived || bLate || bFell)
	{
		const dc::RoadEdge& E = W->Roads.Edges[static_cast<size_t>(Index)]; if (bFell) { ++Falls; }
		if (!bArrived) { Require(false, FString::Printf(TEXT("road %d (%s to %s): %s"), Index, *Salt::ToStr(W->Roads.Nodes[static_cast<size_t>(E.A)].Name), *Salt::ToStr(W->Roads.Nodes[static_cast<size_t>(E.B)].Name), bFell ? TEXT("fell through") : TEXT("did not finish"))); }
		++Index; if (!NextRoad()) { Report.Set("roads", Index).Set("falls", Falls); Require(Hitches == 0, FString::Printf(TEXT("%d frames over 33 ms"), Hitches)); Finish(Fails == 0); }
	}
}

// M3: four looks, each held long enough for Lumen and exposure to settle, then measured for five seconds.
void ASaltTestDirector::TickShots(float Dt)
{
	struct FLook { const TCHAR* Name; double Hour; dc::Weather Sky; }; static const FLook Looks[] = { { TEXT("noon"), 12.5, dc::Weather::Clear }, { TEXT("sunset"), 18.6, dc::Weather::Cloudy }, { TEXT("night"), 22.5, dc::Weather::Clear }, { TEXT("rain"), 20.6, dc::Weather::Rain } };
	USaltWorldSubsystem* W = USaltWorldSubsystem::Get(this); ASaltCarPawn* C = Car(); if (!C) { return; }
	if (Index >= UE_ARRAY_COUNT(Looks)) { Finish(Fails == 0); return; } const FLook& L = Looks[Index];
	if (Step == 0) { W->Sky.bAutoWeather = false; W->Sky.MinutesPerDay = 0; W->Sky.Hour = L.Hour; W->Sky.SetWeather(L.Sky, true); if (!C->HasAutopilot()) { StartLoop(); } Frames = 0; FrameSum = GpuSum = WorstMs = WorstGpu = 0; Hitches = 0; Step = 1; Timer = 0; return; }
	if (Step == 1) { if (Timer > 12.f) { Step = 2; Timer = 0; } return; }
	MeasureFrame(Dt); if (Step == 2 && Timer > 2.5f) { FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("SaltTests") / FString::Printf(TEXT("%s.png"), L.Name), true, false); Step = 3; }
	if (Timer > 5.f)
	{
		const double Ms = FrameSum / Frames, G = GpuSum / Frames; dc::Json R = dc::Json::MakeObject(); R.Set("look", Salt::ToStd(L.Name)).Set("frameMs", Ms).Set("gpuMs", G).Set("worstGpuMs", WorstGpu); Rows.Push(R);
		Require(G <= 16.6, FString::Printf(TEXT("%s: GPU %.1f ms mean, %.1f worst; frame %.1f ms"), L.Name, G, WorstGpu, Ms)); ++Index; Step = 0; Timer = 0;
	}
}

// M4: the same checks the headless test makes, on the traffic that is actually on screen.
void ASaltTestDirector::TickTraffic(float Dt)
{
	const ASaltTraffic* T = nullptr; for (TActorIterator<ASaltTraffic> It(GetWorld()); It; ++It) { T = *It; } if (!T) { Finish(false); return; } const dc::TrafficSim& S = T->GetSim(); const int32 N = static_cast<int32>(S.Cars.size());
	if (LastLane.empty()) { for (const auto& C : S.Cars) { LastLane.push_back(C.Lane); } Still.SetNumZeroed(N); Require(N >= 50, FString::Printf(TEXT("%d cars on the road"), N)); }
	MeasureFrame(Dt);
	for (int32 I = 0; I < N; ++I)
	{
		const dc::TrafficCar& C = S.Cars[I]; const dc::Lane& L = S.Lanes[static_cast<size_t>(C.Lane)]; if (C.Lane != LastLane[I] && L.bConnector && S.Signal(L.Node, L.Arm) == dc::Light::Red) { ++Reds; } LastLane[I] = C.Lane;
		Still[I] = C.V < .2 ? Still[I] + Dt : 0; MaxWait = FMath::Max(MaxWait, Still[I]); for (int32 K = I + 1; K < N; ++K) { const dc::Vec2 D = S.Cars[K].P.XY() - C.P.XY(); Overlaps += std::fabs(D.Dot(C.Dir)) < 3.4 && std::fabs(D.Cross(C.Dir)) < 1.4; }
	}
	if (Total > 600.f) { Require(Reds == 0, FString::Printf(TEXT("%d red lights run"), Reds)); Require(Overlaps == 0, FString::Printf(TEXT("%d overlapping samples"), Overlaps)); Require(MaxWait < 120, FString::Printf(TEXT("longest wait %.0f s"), MaxWait)); Report.Set("reds", Reds).Set("overlaps", Overlaps).Set("maxWait", MaxWait); Finish(Fails == 0); }
}

// M6: half an hour on the grand loop with the clock and weather running.
bool ASaltTestDirector::StartLoop()
{
	const USaltWorldSubsystem* W = USaltWorldSubsystem::Get(this); ASaltCarPawn* C = Car(); for (const dc::RaceDef& R : dc::LoadRaces(W->World))
	{
		if (R.Id != "grand_loop") { continue; } dc::Path P; if (!W->Roads.MakePath(R.Nodes, true, P)) { return false; } TSharedPtr<dc::RaceLine> L = MakeShared<dc::RaceLine>(); L->Build(W->Roads, P, C->GetSpec(), .5);
		dc::Vec2 D; const dc::Vec3 S = L->Line.At(0, &D); C->PlaceAt(Salt::ToUE(S), FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X))); C->SetAutopilot(L, .7f, 0); for (TActorIterator<ASaltTraffic> It(GetWorld()); It; ++It) { C->Traffic = &It->NearbyAsRivals(); } return true;
	}
	return false;
}
void ASaltTestDirector::TickSoak(float Dt)
{
	ASaltCarPawn* C = Car(); USaltWorldSubsystem* W = USaltWorldSubsystem::Get(this); if (!C) { return; } if (Step == 0) { if (Timer < 6.f) { return; } W->Sky.MinutesPerDay = 12; Require(StartLoop(), TEXT("grand loop started")); Step = 1; Timer = 0; Report.Set("startMB", static_cast<double>(FPlatformMemory::GetStats().UsedPhysical / 1048576)); }
	MeasureFrame(Dt); if (Timer > 150.f) { Timer = 0; ++Index; W->Sky.SetWeather(static_cast<dc::Weather>(Index % 5), false); UE_LOG(LogSalt, Display, TEXT("Soak %.0f min, %.1f km, mean %.1f ms, %d hitches"), Total / 60, C->Brain.Progress / 1000, FrameSum / Frames, Hitches); }
	if (Total > 1800.f) { Report.Set("km", C->Brain.Progress / 1000).Set("endMB", static_cast<double>(FPlatformMemory::GetStats().UsedPhysical / 1048576)); Require(C->Brain.Progress > 15000, TEXT("autopilot kept moving")); Require(FrameSum / Frames < 17.5, FString::Printf(TEXT("mean frame %.1f ms"), FrameSum / Frames)); Finish(Fails == 0); }
}
