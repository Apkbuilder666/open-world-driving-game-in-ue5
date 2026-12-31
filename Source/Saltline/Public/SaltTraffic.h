#pragma once
#include "CoreMinimal.h"
#include "DcRace.h"
#include "DcTraffic.h"
#include "GameFramework/Actor.h"
#include "MassEntityQuery.h"
#include "MassEntityTypes.h"
#include "SaltTraffic.generated.h"

class UBoxComponent;
class UInstancedStaticMeshComponent;

/** Which simulated car an entity mirrors, and what it looks like. */
USTRUCT() struct FSaltCarFragment : public FMassFragment { GENERATED_BODY() int32 Index = 0; int32 Model = 0; int32 Paint = 0; };
/** Smoothed pose, written by the car and pedestrian passes and read by the renderer. */
USTRUCT() struct FSaltPoseFragment : public FMassFragment { GENERATED_BODY() FTransform Pose = FTransform::Identity; float WheelSpin = 0; float Speed = 0; bool bBraking = false; };
USTRUCT() struct FSaltWalkerFragment : public FMassFragment { GENERATED_BODY() int32 Loop = 0; int32 Look = 0; float Along = 0; float Speed = 1.3f; float Side = 0; float Pause = 0; };

/**
 * Traffic and pedestrians. Junction decisions come from dc::TrafficSim at a fixed 30 Hz; Mass holds the agents and
 * updates their poses in parallel; instanced meshes draw them. Cars near the player get a kinematic collision box.
 */
UCLASS(Blueprintable)
class SALTLINE_API ASaltTraffic : public AActor
{
	GENERATED_BODY()
public:
	ASaltTraffic();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float Dt) override;

	UPROPERTY(EditAnywhere, Category = "Traffic", meta = (ClampMin = "0", ClampMax = "200")) int32 NumCars = 50;
	UPROPERTY(EditAnywhere, Category = "Traffic", meta = (ClampMin = "0", ClampMax = "400")) int32 NumWalkers = 120;
	UPROPERTY(EditAnywhere, Category = "Traffic") float NearMetres = 160.f;
	UPROPERTY(EditAnywhere, Category = "Traffic") float FarMetres = 520.f;
	/** The M4 test pins cars in place across the map instead of recycling them round the player. */
	UPROPERTY(EditAnywhere, Category = "Traffic") bool bRecycle = true;

	const std::vector<dc::Rival>& NearbyAsRivals() const { return Nearby; }
	const dc::TrafficSim& GetSim() const { return Sim; }
	/** Cars the simulation should brake for: player and rivals. */
	std::vector<dc::Obstacle> Obstacles;

private:
	void BuildMeshes();
	void BuildSignals();
	void UpdateSignals();
	void UpdateBlockers(const FVector& Eye);

	UPROPERTY(Transient) TArray<TObjectPtr<UInstancedStaticMeshComponent>> CarParts;       // 3 per model: body, glass, wheels
	UPROPERTY(Transient) TArray<TObjectPtr<UInstancedStaticMeshComponent>> WalkerParts;
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> SignalMesh;
	UPROPERTY(Transient) TArray<TObjectPtr<UBoxComponent>> Blockers;

	dc::TrafficSim Sim;
	TArray<dc::CarSpec> Models;
	TArray<FMassEntityHandle> Entities;
	FMassEntityQuery CarQuery, WalkerQuery;
	TArray<TPair<int32, int32>> SignalArms;
	TArray<TArray<FVector>> Loops;
	TArray<TArray<float>> LoopLength;
	std::vector<dc::Rival> Nearby;
	double Accum = 0;
	float RecycleTimer = 0;
	bool bReady = false;
};
