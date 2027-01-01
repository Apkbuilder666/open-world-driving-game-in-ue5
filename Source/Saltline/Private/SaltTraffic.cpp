#include "SaltTraffic.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "MassEntityManager.h"
#include "MassEntitySubsystem.h"
#include "MassExecutionContext.h"
#include "SaltCore.h"
#include "SaltWorld.h"

static const TCHAR* GTrafficModels[] = { TEXT("orlo_pip"), TEXT("morrow_eighty"), TEXT("brannock_fell"), TEXT("tidal_ebb"), TEXT("orlo_skirr"), TEXT("brannock_tor"), TEXT("kestane_lido"), TEXT("kestane_vanta") };
static constexpr int32 GNumModels = UE_ARRAY_COUNT(GTrafficModels);
static constexpr int32 GNumWalkers = 4;
static constexpr int32 GCarData = 5;       // custom data: paint r g b, brake light, headlight
static constexpr double GStep = 1.0 / 30.0;

ASaltTraffic::ASaltTraffic()
{
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

static UInstancedStaticMeshComponent* MakeIsm(AActor* Owner, const FString& Path, int32 NumData, bool bShadow)
{
	UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(Owner);
	C->SetupAttachment(Owner->GetRootComponent()); C->SetMobility(EComponentMobility::Movable);
	C->SetStaticMesh(Salt::Load<UStaticMesh>(Path)); C->SetNumCustomDataFloats(NumData);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision); C->SetCastShadow(bShadow);
	C->RegisterComponent();
	return C;
}

void ASaltTraffic::BuildMeshes()
{
	for (int32 I = 0; I < GNumModels; ++I)
	{
		dc::CarSpec Spec; dc::Json J; std::string Err;
		if (Salt::LoadDataJson(FString::Printf(TEXT("Cars/%s.json"), GTrafficModels[I]), J)) { dc::CarSpec::FromJson(J, Spec, &Err); }
		Models.Add(Spec);
		for (const TCHAR* Part : { TEXT("Body"), TEXT("Glass"), TEXT("Wheel") }) { const FString N = FString::Printf(TEXT("SM_%s_%s"), GTrafficModels[I], Part); CarParts.Add(MakeIsm(this, FString::Printf(TEXT("/Game/Cars/%s.%s"), *N, *N), GCarData, FCString::Strcmp(Part, TEXT("Glass")) != 0)); }
	}
	for (int32 I = 0; I < GNumWalkers; ++I) { WalkerParts.Add(MakeIsm(this, FString::Printf(TEXT("/Game/Props/SM_ped_%d.SM_ped_%d"), I, I), 2, true)); }
}

void ASaltTraffic::BuildSignals()
{
	const USaltWorldSubsystem* W = USaltWorldSubsystem::Get(this);
	SignalMesh = MakeIsm(this, TEXT("/Game/Props/SM_signal.SM_signal"), 3, true);
	const dc::Json& L = W->Instances["signal"];
	for (size_t I = 0; I < L.Size(); ++I)
	{
		SignalMesh->AddInstance(FTransform(FRotator(0, L[I][3].AsNum(), 0), FVector(L[I][size_t(0)].AsNum(), L[I][1].AsNum(), L[I][2].AsNum()) * 100.0), true);
		SignalArms.Emplace(L[I][5].AsInt(), L[I][6].AsInt());
	}
}

void ASaltTraffic::BeginPlay()
{
	Super::BeginPlay();
	const USaltWorldSubsystem* W = USaltWorldSubsystem::Get(this);
	UMassEntitySubsystem* Mass = GetWorld()->GetSubsystem<UMassEntitySubsystem>();
	if (!W || !W->IsReady() || !Mass) { UE_LOG(LogSalt, Error, TEXT("Traffic disabled: world data or Mass missing")); return; }
	Sim.Build(W->Roads);
	const int32 Made = Sim.Spawn(NumCars, 2026);
	BuildMeshes(); BuildSignals();

	for (size_t I = 0; I < W->World["walks"].Size(); ++I)
	{
		const dc::Json& P = W->World["walks"][I];
		TArray<FVector> Pts; TArray<float> Len; float S = 0;
		for (size_t K = 0; K < P.Size(); ++K) { const FVector V(P[K][size_t(0)].AsNum() * 100, P[K][1].AsNum() * 100, P[K][2].AsNum() * 100); if (Pts.Num()) { S += FVector::Dist(V, Pts.Last()); } Pts.Add(V); Len.Add(S); }
		if (Pts.Num() > 3) { Loops.Add(MoveTemp(Pts)); LoopLength.Add(MoveTemp(Len)); }
	}

	FMassEntityManager& Em = Mass->GetMutableEntityManager();
	const FMassArchetypeHandle CarType = Em.CreateArchetype({ FSaltCarFragment::StaticStruct(), FSaltPoseFragment::StaticStruct() });
	const FMassArchetypeHandle WalkerType = Em.CreateArchetype({ FSaltWalkerFragment::StaticStruct(), FSaltPoseFragment::StaticStruct() });
	for (int32 I = 0; I < Made; ++I)
	{
		const FMassEntityHandle E = Em.CreateEntity(CarType);
		FSaltCarFragment& F = Em.GetFragmentDataChecked<FSaltCarFragment>(E);
		F.Index = I; F.Model = Sim.Cars[I].Model % GNumModels; F.Paint = Sim.Cars[I].Paint;
		Sim.Cars[I].Length = Models[F.Model].Length; Sim.Cars[I].Width = Models[F.Model].Width;
		Entities.Add(E);
	}
	FRandomStream Rand(77);
	for (int32 I = 0; I < NumWalkers && Loops.Num(); ++I)
	{
		const FMassEntityHandle E = Em.CreateEntity(WalkerType);
		FSaltWalkerFragment& F = Em.GetFragmentDataChecked<FSaltWalkerFragment>(E);
		F.Loop = Rand.RandHelper(Loops.Num()); F.Look = Rand.RandHelper(GNumWalkers); F.Along = Rand.FRandRange(0.f, LoopLength[F.Loop].Last());
		F.Speed = Rand.FRandRange(1.05f, 1.6f) * (Rand.FRand() < 0.5f ? -1.f : 1.f); F.Side = Rand.FRandRange(-60.f, 60.f);
		Entities.Add(E);
	}
	const TSharedRef<FMassEntityManager> Shared = Em.AsShared();
	CarQuery.Initialize(Shared);
	CarQuery.AddRequirement<FSaltCarFragment>(EMassFragmentAccess::ReadOnly);
	CarQuery.AddRequirement<FSaltPoseFragment>(EMassFragmentAccess::ReadWrite);
	WalkerQuery.Initialize(Shared);
	WalkerQuery.AddRequirement<FSaltWalkerFragment>(EMassFragmentAccess::ReadWrite);
	WalkerQuery.AddRequirement<FSaltPoseFragment>(EMassFragmentAccess::ReadWrite);

	for (int32 I = 0; I < 14; ++I)
	{
		UBoxComponent* B = NewObject<UBoxComponent>(this);
		B->SetupAttachment(GetRootComponent()); B->SetMobility(EComponentMobility::Movable); B->SetCollisionProfileName(TEXT("SaltCar"));
		B->SetCollisionEnabled(ECollisionEnabled::NoCollision); B->RegisterComponent(); Blockers.Add(B);
	}
	bReady = true;
	UE_LOG(LogSalt, Log, TEXT("Traffic: %d cars, %d walkers, %d signals"), Made, Entities.Num() - Made, SignalArms.Num());
}

void ASaltTraffic::EndPlay(const EEndPlayReason::Type Reason)
{
	if (UMassEntitySubsystem* Mass = GetWorld() ? GetWorld()->GetSubsystem<UMassEntitySubsystem>() : nullptr) { if (Entities.Num()) { Mass->GetMutableEntityManager().BatchDestroyEntities(Entities); } }
	Entities.Reset();
	Super::EndPlay(Reason);
}

void ASaltTraffic::UpdateSignals()
{
	for (int32 I = 0; I < SignalArms.Num(); ++I)
	{
		const dc::Light L = Sim.Signal(SignalArms[I].Key, SignalArms[I].Value);
		const float D[3] = { L == dc::Light::Red ? 1.f : 0.f, L == dc::Light::Amber ? 1.f : 0.f, L == dc::Light::Green ? 1.f : 0.f };
		SignalMesh->SetCustomData(I, TArrayView<const float>(D, 3), I + 1 == SignalArms.Num());
	}
}

void ASaltTraffic::UpdateBlockers(const FVector& Eye)
{
	TArray<TPair<double, int32>> Close; Nearby.clear();
	for (int32 I = 0; I < static_cast<int32>(Sim.Cars.size()); ++I)
	{
		const dc::TrafficCar& C = Sim.Cars[I]; const double D = FVector::DistSquared2D(Salt::ToUE(C.P), Eye);
		if (D < FMath::Square(9000.0)) { Close.Emplace(D, I); Nearby.push_back({ C.P.XY(), C.Dir * C.V }); }
	}
	Close.Sort([](const TPair<double, int32>& A, const TPair<double, int32>& B) { return A.Key < B.Key; });
	for (int32 I = 0; I < Blockers.Num(); ++I)
	{
		const bool bUse = I < Close.Num();
		Blockers[I]->SetCollisionEnabled(bUse ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
		if (!bUse) { continue; }
		const dc::TrafficCar& C = Sim.Cars[Close[I].Value]; const dc::CarSpec& M = Models[C.Model % GNumModels];
		Blockers[I]->SetBoxExtent(FVector(M.Length * 49, M.Width * 47, M.Height * 40), false);
		Blockers[I]->SetWorldLocationAndRotation(Salt::ToUE(C.P) + FVector(0, 0, M.Height * 55), FRotator(FMath::RadiansToDegrees(C.Pitch), FMath::RadiansToDegrees(FMath::Atan2(C.Dir.Y, C.Dir.X)), 0));
	}
}

void ASaltTraffic::Tick(float Dt)
{
	Super::Tick(Dt);
	if (!bReady) { return; }
	const APlayerCameraManager* Cam = UGameplayStatics::GetPlayerCameraManager(this, 0);
	const FVector Eye = Cam ? Cam->GetCameraLocation() : FVector::ZeroVector;
	Accum = FMath::Min(Accum + Dt, 0.2);
	while (Accum >= GStep) { Sim.Step(GStep, Obstacles); Accum -= GStep; }
	RecycleTimer += Dt;
	if (bRecycle && RecycleTimer > 0.5f) { RecycleTimer = 0; Sim.Recycle(Salt::ToCore2(Eye), NearMetres, FarMetres); }

	FMassEntityManager& Em = GetWorld()->GetSubsystem<UMassEntitySubsystem>()->GetMutableEntityManager();
	FMassExecutionContext Context = Em.CreateExecutionContext(Dt);
	const float Ahead = static_cast<float>(Accum);
	CarQuery.ParallelForEachEntityChunk(Context, [this, Dt, Ahead](FMassExecutionContext& C)
	{
		const TConstArrayView<FSaltCarFragment> Cars = C.GetFragmentView<FSaltCarFragment>();
		const TArrayView<FSaltPoseFragment> Poses = C.GetMutableFragmentView<FSaltPoseFragment>();
		for (int32 I = 0; I < C.GetNumEntities(); ++I)
		{
			const dc::TrafficCar& T = Sim.Cars[Cars[I].Index]; FSaltPoseFragment& P = Poses[I];
			const FVector At = Salt::ToUE(T.P) + FVector(T.Dir.X, T.Dir.Y, FMath::Sin(T.Pitch)) * (T.V * Ahead * 100.0);     // extrapolate between 30 Hz steps
			const FQuat Rot(FRotator(FMath::RadiansToDegrees(T.Pitch), FMath::RadiansToDegrees(FMath::Atan2(T.Dir.Y, T.Dir.X)), 0));
			const bool bJump = FVector::DistSquared(P.Pose.GetLocation(), At) > FMath::Square(800.0);
			P.Pose = FTransform(bJump ? Rot : FQuat::Slerp(P.Pose.GetRotation(), Rot, FMath::Min(1.0, Dt * 14.0)), At);
			P.Speed = T.V; P.bBraking = T.A < -0.6 || T.V < 0.3;
			P.WheelSpin = FMath::Fmod(P.WheelSpin + FMath::RadiansToDegrees(T.V * Dt / Models[Cars[I].Model].WheelRadius), 360.f);
		}
	});
	WalkerQuery.ParallelForEachEntityChunk(Context, [this, Dt](FMassExecutionContext& C)
	{
		const TArrayView<FSaltWalkerFragment> Walkers = C.GetMutableFragmentView<FSaltWalkerFragment>();
		const TArrayView<FSaltPoseFragment> Poses = C.GetMutableFragmentView<FSaltPoseFragment>();
		for (int32 I = 0; I < C.GetNumEntities(); ++I)
		{
			FSaltWalkerFragment& W = Walkers[I]; const TArray<FVector>& P = Loops[W.Loop]; const TArray<float>& L = LoopLength[W.Loop];
			W.Along = FMath::Fmod(W.Along + W.Speed * Dt * 100.f + L.Last(), L.Last());
			const int32 K = FMath::Clamp(Algo::UpperBound(L, W.Along), 1, L.Num() - 1);
			const FVector D = (P[K] - P[K - 1]).GetSafeNormal2D();
			const FVector At = FMath::Lerp(P[K - 1], P[K], (W.Along - L[K - 1]) / FMath::Max(L[K] - L[K - 1], 1.f)) + FVector(-D.Y, D.X, 0) * W.Side;
			const FQuat Rot = (D * FMath::Sign(W.Speed)).ToOrientationQuat();
			Poses[I].Pose = FTransform(FQuat::Slerp(Poses[I].Pose.GetRotation(), Rot, FMath::Min(1.f, Dt * 5.f)), At); Poses[I].Speed = FMath::Abs(W.Speed);
		}
	});

	// Hand poses to the renderer, grouped by mesh.
	static const FLinearColor Paints[] = { {0.55f,0.55f,0.54f}, {0.02f,0.02f,0.022f}, {0.30f,0.31f,0.33f}, {0.62f,0.61f,0.58f}, {0.02f,0.05f,0.14f}, {0.22f,0.015f,0.012f}, {0.10f,0.11f,0.12f}, {0.05f,0.10f,0.08f}, {0.28f,0.22f,0.14f}, {0.03f,0.12f,0.20f}, {0.40f,0.16f,0.03f}, {0.45f,0.44f,0.40f} };
	TArray<TArray<FTransform>> Bodies, Wheels, People; TArray<TArray<float>> Data, WheelData; Bodies.SetNum(GNumModels); Wheels.SetNum(GNumModels); Data.SetNum(GNumModels); WheelData.SetNum(GNumModels); People.SetNum(GNumWalkers);
	const USaltWorldSubsystem* W = USaltWorldSubsystem::Get(this); const float Lights = W && (W->Sky.Sun().LampLevel > 0.25 || W->Sky.Now.Rain > 0.3) ? 1.f : 0.f;
	CarQuery.ForEachEntityChunk(Context, [&](FMassExecutionContext& C)
	{
		const TConstArrayView<FSaltCarFragment> Cars = C.GetFragmentView<FSaltCarFragment>(); const TConstArrayView<FSaltPoseFragment> Poses = C.GetFragmentView<FSaltPoseFragment>();
		for (int32 I = 0; I < C.GetNumEntities(); ++I)
		{
			const int32 M = Cars[I].Model; const dc::CarSpec& S = Models[M]; const FTransform& T = Poses[I].Pose; const FLinearColor& Col = Paints[Cars[I].Paint % UE_ARRAY_COUNT(Paints)];
			const float D[GCarData] = { Col.R, Col.G, Col.B, Poses[I].bBraking ? 1.f : Lights * 0.22f, Lights }; Bodies[M].Add(T); Data[M].Append(D, GCarData);
			for (int32 K = 0; K < 4; ++K)
			{
				const bool bLeft = K % 2 == 0; const FVector Off(S.Wheelbase * (K < 2 ? 50 : -50), S.Track * (bLeft ? -50 : 50), S.WheelRadius * 100);
				Wheels[M].Add(FTransform(FQuat(FRotator(0, bLeft ? 180 : 0, 0)) * FQuat(FRotator(Poses[I].WheelSpin * (bLeft ? 1.f : -1.f), 0, 0)), Off) * T); WheelData[M].Append(D, GCarData);
			}
		}
	});
	TArray<TArray<float>> Gait; Gait.SetNum(GNumWalkers);
	WalkerQuery.ForEachEntityChunk(Context, [&](FMassExecutionContext& C)
	{
		const TConstArrayView<FSaltWalkerFragment> Ws = C.GetFragmentView<FSaltWalkerFragment>(); const TConstArrayView<FSaltPoseFragment> Poses = C.GetFragmentView<FSaltPoseFragment>();
		for (int32 I = 0; I < C.GetNumEntities(); ++I) { People[Ws[I].Look].Add(Poses[I].Pose); Gait[Ws[I].Look].Add(FMath::Abs(Ws[I].Along) / 70.f); Gait[Ws[I].Look].Add(FMath::Frac(Ws[I].Side * 0.37f)); }
	});
	const auto Push = [](UInstancedStaticMeshComponent* C, const TArray<FTransform>& T, const TArray<float>& D)
	{
		if (!C) { return; }
		if (C->GetInstanceCount() != T.Num()) { C->ClearInstances(); if (T.Num()) { C->AddInstances(T, false, true); } }
		else if (T.Num()) { C->BatchUpdateInstancesTransforms(0, T, true, false, false); }
		const int32 N = C->NumCustomDataFloats;
		for (int32 I = 0; N > 0 && I < T.Num(); ++I) { C->SetCustomData(I, TArrayView<const float>(D.GetData() + I * N, N), false); }
		C->MarkRenderStateDirty();
	};
	for (int32 M = 0; M < GNumModels; ++M) { Push(CarParts[M * 3], Bodies[M], Data[M]); Push(CarParts[M * 3 + 1], Bodies[M], Data[M]); Push(CarParts[M * 3 + 2], Wheels[M], WheelData[M]); }
	for (int32 M = 0; M < GNumWalkers; ++M) { Push(WalkerParts[M], People[M], Gait[M]); }
	UpdateSignals(); UpdateBlockers(Eye);
}
