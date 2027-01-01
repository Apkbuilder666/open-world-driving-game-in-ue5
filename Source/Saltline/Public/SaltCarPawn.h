#pragma once
#include "CoreMinimal.h"
#include "ChaosVehicleWheel.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "DcCareer.h"
#include "DcRace.h"
#include "GameFramework/Pawn.h"
#include "SaltCarPawn.generated.h"

class UBoxComponent;
class UCameraComponent;
class USaltCarAsset;
class USaltEngineAudio;
class USpotLightComponent;
class UStaticMeshComponent;

UCLASS()
class SALTLINE_API USaltWheel : public UChaosVehicleWheel
{
	GENERATED_BODY()
public:
	USaltWheel(const FObjectInitializer& Init);
	/** Copies the owning car's numbers in before Chaos builds the wheel. */
	virtual void Init(UChaosWheeledVehicleMovementComponent* InVehicleSim, int32 InWheelIndex) override;
};
UCLASS() class SALTLINE_API USaltWheelFront : public USaltWheel { GENERATED_BODY() public: USaltWheelFront(const FObjectInitializer& Init); };
UCLASS() class SALTLINE_API USaltWheelRear : public USaltWheel { GENERATED_BODY() public: USaltWheelRear(const FObjectInitializer& Init); };

/** Adds access to the parts of the Chaos component that have no setter. */
UCLASS()
class SALTLINE_API USaltMovement : public UChaosWheeledVehicleMovementComponent
{
	GENERATED_BODY()
public:
	USaltMovement(const FObjectInitializer& Init);
	void Configure(const dc::CarSpec& Spec, float BoxCentreCm, float DriveScale, float DragScale);
	dc::CarSpec Spec;
	float BoxCentre = 60.f;
};

UENUM(BlueprintType) enum class ESaltCamera : uint8 { Chase, Hood, Cockpit, Count };

UCLASS(Blueprintable)
class SALTLINE_API ASaltCarPawn : public APawn
{
	GENERATED_BODY()
public:
	ASaltCarPawn(const FObjectInitializer& Init);

	/** Builds the car: meshes, mass, engine, tyres. Safe to call again to change car or upgrades. */
	bool Setup(USaltCarAsset* Asset, const dc::Upgrades& Up, const dc::Damage& InDamage, int32 PaintIndex, bool bIsPlayer);
	virtual void Tick(float Dt) override;
	virtual void BeginPlay() override;

	void SetControls(float InThrottle, float InBrake, float InSteer, bool bInHandbrake);
	void ShiftBy(int32 Delta);
	void CycleCamera();
	void SetCameraActive(bool bActive);
	/** Drives itself along a line; used by rivals and the test director. */
	void SetAutopilot(TSharedPtr<dc::RaceLine> Line, float Skill, float StartProgress);
	void PlaceAt(const FVector& Ground, float YawDeg);
	void SetFrozen(bool bFreeze) { bFrozen = bFreeze; }

	float SpeedMs() const;
	float Rpm() const;
	int32 Gear() const;
	float MaxSlip() const { return Slip; }
	double AccelG() const { return LastG; }
	/** Worst impact since the last call, 0-1. */
	double TakeImpact() { const double V = PendingImpact; PendingImpact = 0; return V; }
	bool AnyWheelOnGround() const;
	const dc::CarSpec& GetSpec() const { return Spec; }
	USaltCarAsset* GetAsset() const { return CarAsset; }
	dc::Damage Damage;
	dc::RacerBrain Brain;
	bool HasAutopilot() const { return Auto.IsValid(); }
	const std::vector<dc::Rival>* Traffic = nullptr;
	double OdometerKm = 0;
	/** Test runway only: dc::Surface to use everywhere, or -1 to ask the road network. */
	int32 ForceSurface = -1;

	/** Feel tuning, meant to be edited in a Blueprint child. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Camera") float ChaseDistance = 560.f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Camera") float ChaseHeight = 165.f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Camera") float ChaseLag = 7.f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Camera") float FovAtRest = 72.f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Camera") float FovAtSpeed = 92.f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Camera") float FovSpeedKmh = 240.f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Assists") float YawDamping = 2.2f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Car") TObjectPtr<UBoxComponent> Chassis;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Car") TObjectPtr<USaltMovement> Movement;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Car") TObjectPtr<UCameraComponent> Camera;

private:
	UFUNCTION() void OnHit(UPrimitiveComponent* HitComp, AActor* Other, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit);
	void UpdateTyres();
	void UpdateStability(float Dt);
	void UpdateVisuals(float Dt);
	void UpdateCamera(float Dt);
	void SetScalar(FName Name, float V);

	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> BodyMesh;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> GlassMesh;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> InteriorMesh;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> SteeringMesh;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> WheelMesh;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> CaliperMesh;
	UPROPERTY(Transient) TArray<TObjectPtr<USpotLightComponent>> Headlights;
	UPROPERTY(Transient) TObjectPtr<USaltEngineAudio> Audio;
	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Mids;
	UPROPERTY(Transient) TObjectPtr<USaltCarAsset> CarAsset;

	dc::CarSpec Spec;
	TSharedPtr<dc::RaceLine> Auto;
	ESaltCamera View = ESaltCamera::Chase;
	FVector Eye = FVector::ZeroVector, Hood = FVector::ZeroVector;
	float SteeringTilt = 20.f, ZC = 60.f, Throttle = 0, Brake = 0, Steer = 0, Slip = 0, TyreTimer = 0, CamYaw = 0, CamPitch = 0, Dirt = 0, StuckTime = 0;
	double PendingImpact = 0, LastG = 0;
	FVector LastVel = FVector::ZeroVector;
	bool bHandbrake = false, bPlayer = false, bFrozen = false, bCamReady = false;
};
