#include "SaltCarPawn.h"
#include "Camera/CameraComponent.h"
#include "Components/BoxComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "SaltAssets.h"
#include "SaltAudio.h"
#include "SaltSettings.h"
#include "SaltWorld.h"

// ---------------------------------------------------------------- wheels
USaltWheel::USaltWheel(const FObjectInitializer& Init) : Super(Init)
{
	bAffectedByBrake = true;
	SweepShape = ESweepShape::Shapecast;          // rolls over kerbs instead of snagging on them
	SweepType = ESweepType::ComplexSweep;         // roads are Nanite meshes with per-triangle collision
	ExternalTorqueCombineMethod = ETorqueCombineMethod::None;
}
USaltWheelFront::USaltWheelFront(const FObjectInitializer& Init) : Super(Init) { AxleType = EAxleType::Front; bAffectedBySteering = true; bAffectedByHandbrake = false; }
USaltWheelRear::USaltWheelRear(const FObjectInitializer& Init) : Super(Init) { AxleType = EAxleType::Rear; bAffectedBySteering = false; bAffectedByHandbrake = true; }

void USaltWheel::Init(UChaosWheeledVehicleMovementComponent* Sim, int32 Index)
{
	if (const USaltMovement* M = Cast<USaltMovement>(Sim))
	{
		const dc::CarSpec& S = M->Spec;
		const bool bFront = Index < 2;
		WheelRadius = S.WheelRadius * 100.0;
		WheelWidth = S.WheelWidth * 100.0;
		WheelMass = 22.f;
		FrictionForceMultiplier = S.TyreMu;
		CorneringStiffness = 1000.0 * S.TyreMu;
		SideSlipModifier = 0.88f;
		SlipThreshold = 20.f; SkidThreshold = 20.f;
		bAffectedByEngine = bFront ? S.RearSplit < 1.0 : S.RearSplit > 0.0;
		MaxSteerAngle = bFront ? S.MaxSteerDeg : 0.f;
		MaxBrakeTorque = S.BrakeTorque * (bFront ? S.BrakeFrontBias : 1.0 - S.BrakeFrontBias) * 0.5;
		MaxHandBrakeTorque = bFront ? 0.f : S.HandbrakeTorque * 0.5;
		SpringRate = S.SpringRate / 100.0;          // Chaos works in N/cm here: 50 kN/m is entered as 500
		SpringPreload = 50.f;
		SuspensionDampingRatio = S.DampingRatio;
		SuspensionMaxRaise = S.SuspensionTravel * 50.0;
		SuspensionMaxDrop = S.SuspensionTravel * 50.0;
		SuspensionSmoothing = 2;
		RollbarScaling = S.AntiRoll;
		WheelLoadRatio = 0.5f;
		bABSEnabled = true; bTractionControlEnabled = bAffectedByEngine;
	}
	Super::Init(Sim, Index);
}

// ---------------------------------------------------------------- movement
USaltMovement::USaltMovement(const FObjectInitializer& Init) : Super(Init)
{
	WheelSetups.SetNum(4);
	for (int32 I = 0; I < 4; ++I) { WheelSetups[I].WheelClass = I < 2 ? USaltWheelFront::StaticClass() : USaltWheelRear::StaticClass(); }
	bReverseAsBrake = true;
	SetRequiresControllerForInputs(false);         // rivals have no controller
	SteeringInputRate.RiseRate = 3.2f; SteeringInputRate.FallRate = 5.0f;
	ThrottleInputRate.RiseRate = 7.f; ThrottleInputRate.FallRate = 10.f;
	BrakeInputRate.RiseRate = 8.f; BrakeInputRate.FallRate = 12.f;
}

void USaltMovement::Configure(const dc::CarSpec& S, float BoxCentreCm, float DriveScale, float DragScale)
{
	Spec = S; BoxCentre = BoxCentreCm;
	Mass = S.Mass;
	bEnableCenterOfMassOverride = true;
	CenterOfMassOverride = FVector(S.Wheelbase * (S.FrontWeight - 0.5) * 100.0, 0.0, S.CgHeight * 100.0 - BoxCentre);
	InertiaTensorScale = FVector(1.0, 1.0, 1.0);
	DragCoefficient = S.DragCd * DragScale; DragArea = S.FrontalArea; DownforceCoefficient = S.DownforceCl;
	ChassisWidth = S.Width * 100.0; ChassisHeight = S.Height * 100.0;
	for (int32 I = 0; I < 4; ++I)
	{
		WheelSetups[I].BoneName = NAME_None;
		WheelSetups[I].AdditionalOffset = FVector(S.Wheelbase * (I < 2 ? 50.0 : -50.0), S.Track * (I % 2 ? 50.0 : -50.0), S.WheelRadius * 100.0 - BoxCentre);
	}
	const double Peak = FMath::Max(S.PeakTorque(), 1.0);
	EngineSetup.MaxTorque = Peak * DriveScale;
	EngineSetup.MaxRPM = S.RedlineRpm; EngineSetup.EngineIdleRPM = FMath::Max(S.IdleRpm, 100.0);
	EngineSetup.EngineBrakeEffect = 0.10f; EngineSetup.EngineRevUpMOI = S.EngineInertia * 30.0; EngineSetup.EngineRevDownRate = 900.f;
	FRichCurve* Curve = EngineSetup.TorqueCurve.GetRichCurve();
	Curve->Reset();
	for (const dc::Vec2& K : S.Torque.Keys) { Curve->AddKey(K.X, K.Y / Peak); }
	TransmissionSetup.bUseAutomaticGears = true; TransmissionSetup.bUseAutoReverse = true;
	TransmissionSetup.ForwardGearRatios.Reset(); for (const double G : S.Gears) { TransmissionSetup.ForwardGearRatios.Add(G); }
	TransmissionSetup.ReverseGearRatios = { static_cast<float>(S.ReverseRatio) };
	TransmissionSetup.FinalRatio = S.FinalDrive; TransmissionSetup.ChangeUpRPM = S.ShiftUpRpm; TransmissionSetup.ChangeDownRPM = S.ShiftDownRpm;
	TransmissionSetup.GearChangeTime = S.ShiftTime; TransmissionSetup.TransmissionEfficiency = S.DriveEfficiency;
	DifferentialSetup.DifferentialType = S.Layout == dc::Drive::Front ? EVehicleDifferential::FrontWheelDrive : S.Layout == dc::Drive::Rear ? EVehicleDifferential::RearWheelDrive : EVehicleDifferential::AllWheelDrive;
	DifferentialSetup.FrontRearSplit = S.RearSplit;
	SteeringSetup.SteeringType = ESteeringType::AngleRatio; SteeringSetup.AngleRatio = 0.75f;
	FRichCurve* SteerCurve = SteeringSetup.SteeringCurve.GetRichCurve();
	SteerCurve->Reset();
	for (int32 Mph = 0; Mph <= 200; Mph += 10) { SteerCurve->AddKey(static_cast<float>(Mph), static_cast<float>(S.SteerScale(Mph * 0.44704))); }
	RecreatePhysicsState();                        // rebuilds the Chaos vehicle with the new numbers
}

// ---------------------------------------------------------------- pawn
ASaltCarPawn::ASaltCarPawn(const FObjectInitializer& Init) : Super(Init)
{
	PrimaryActorTick.bCanEverTick = true;
	Chassis = CreateDefaultSubobject<UBoxComponent>(TEXT("Chassis"));
	SetRootComponent(Chassis);
	Chassis->SetBoxExtent(FVector(215, 88, 48));
	Chassis->SetCollisionProfileName(TEXT("SaltCar"));
	Chassis->SetSimulatePhysics(true);
	Chassis->SetNotifyRigidBodyCollision(true);
	Chassis->BodyInstance.bUseCCD = true;
	Chassis->SetGenerateOverlapEvents(false);
	Chassis->SetHiddenInGame(true, false);

	Movement = CreateDefaultSubobject<USaltMovement>(TEXT("Movement"));
	Movement->SetUpdatedComponent(Chassis);

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(Chassis);
	Camera->SetUsingAbsoluteLocation(true); Camera->SetUsingAbsoluteRotation(true);
	Camera->bUsePawnControlRotation = false;

	const auto Mesh = [this](const FString& Name)
	{
		UStaticMeshComponent* M = CreateDefaultSubobject<UStaticMeshComponent>(FName(*Name));
		M->SetupAttachment(Chassis);
		M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		return M;
	};
	BodyMesh = Mesh(TEXT("BodyMesh")); GlassMesh = Mesh(TEXT("GlassMesh")); InteriorMesh = Mesh(TEXT("InteriorMesh")); SteeringMesh = Mesh(TEXT("SteeringMesh"));
	GlassMesh->SetCastShadow(false);
	for (int32 I = 0; I < 4; ++I) { WheelMesh.Add(Mesh(FString::Printf(TEXT("Wheel%d"), I))); CaliperMesh.Add(Mesh(FString::Printf(TEXT("Caliper%d"), I))); }
	for (int32 I = 0; I < 2; ++I)
	{
		USpotLightComponent* L = CreateDefaultSubobject<USpotLightComponent>(FName(*FString::Printf(TEXT("Headlight%d"), I)));
		L->SetupAttachment(Chassis);
		L->SetInnerConeAngle(12.f); L->SetOuterConeAngle(34.f); L->SetAttenuationRadius(7000.f);
		L->SetIntensityUnits(ELightUnits::Candelas); L->SetIntensity(0.f); L->SetLightColor(FLinearColor(1.f, 0.94f, 0.84f));
		L->SetVolumetricScatteringIntensity(0.4f); L->SetVisibility(false);
		Headlights.Add(L);
	}
	Audio = CreateDefaultSubobject<USaltEngineAudio>(TEXT("Audio"));
	Audio->SetupAttachment(Chassis);
	AutoPossessPlayer = EAutoReceiveInput::Disabled;
	AutoPossessAI = EAutoPossessAI::Disabled;
}

void ASaltCarPawn::BeginPlay()
{
	Super::BeginPlay();
	Chassis->OnComponentHit.AddDynamic(this, &ASaltCarPawn::OnHit);
}

static FVector JsonVec(const dc::Json& J) { return FVector(J[size_t(0)].AsNum() * 100.0, J[1].AsNum() * 100.0, J[2].AsNum() * 100.0); }

bool ASaltCarPawn::Setup(USaltCarAsset* Asset, const dc::Upgrades& Up, const dc::Damage& InDamage, int32 PaintIndex, bool bIsPlayer)
{
	if (!Asset || !Asset->Resolve()) { return false; }
	CarAsset = Asset; bPlayer = bIsPlayer; Damage = InDamage;
	Spec = dc::ApplyUpgrades(Asset->Spec, Up);
	Spec.TyreMu *= Asset->GripScale;

	// Collision box: from sill height to just under the roof, so kerbs meet the wheels and not the box.
	const float Bottom = FMath::Max(Spec.WheelRadius * 0.75, 0.22) * 100.f, Top = Spec.Height * 92.f;
	ZC = (Bottom + Top) * 0.5f;
	Chassis->SetBoxExtent(FVector(Spec.Length * 48.0, Spec.Width * 46.0, (Top - Bottom) * 0.5f));

	dc::Json Geo;
	Salt::LoadDataJson(TEXT("car_geometry.json"), Geo);
	const dc::Json& G = Geo[Spec.Id.c_str()];
	const FVector Down(0, 0, -ZC);
	const auto Dress = [&](UStaticMeshComponent* C, const TSoftObjectPtr<UStaticMesh>& M, const FVector& At) { C->SetStaticMesh(M.LoadSynchronous()); C->SetRelativeLocation(At); };
	Dress(BodyMesh, Asset->Body, Down); Dress(GlassMesh, Asset->Glass, Down); Dress(InteriorMesh, Asset->Interior, Down);
	Dress(SteeringMesh, Asset->Steering, Down + JsonVec(G["steering"]["pos"]));
	SteeringTilt = G["steering"]["tilt"].AsNum(20);
	Eye = Down + JsonVec(G["eye"]); Hood = Down + JsonVec(G["hood"]);
	for (int32 I = 0; I < 4; ++I) { WheelMesh[I]->SetStaticMesh(Asset->Wheel.LoadSynchronous()); CaliperMesh[I]->SetStaticMesh(Asset->Caliper.LoadSynchronous()); }
	for (int32 I = 0; I < 2; ++I) { FVector P = JsonVec(G["headlight"]); P.Y *= I ? 1 : -1; P.X += 12; Headlights[I]->SetRelativeLocation(Down + P); Headlights[I]->SetRelativeRotation(FRotator(-2.5f, I ? 1.5f : -1.5f, 0)); Headlights[I]->SetCastShadows(bPlayer && I == 0); }

	static const FLinearColor Paints[] = {
		{0.30f, 0.012f, 0.010f}, {0.010f, 0.055f, 0.20f}, {0.42f, 0.20f, 0.012f}, {0.015f, 0.12f, 0.065f}, {0.35f, 0.36f, 0.38f}, {0.010f, 0.010f, 0.012f},
		{0.62f, 0.61f, 0.58f}, {0.14f, 0.028f, 0.17f}, {0.20f, 0.065f, 0.018f}, {0.035f, 0.17f, 0.20f}, {0.50f, 0.075f, 0.012f}, {0.10f, 0.115f, 0.13f}};
	Mids.Reset();
	TArray<UStaticMeshComponent*> Dyn = { BodyMesh, GlassMesh };
	for (UStaticMeshComponent* W : WheelMesh) { Dyn.Add(W); }
	for (UStaticMeshComponent* C : Dyn)
	{
		for (int32 I = 0; I < C->GetNumMaterials(); ++I) { if (UMaterialInstanceDynamic* M = C->CreateDynamicMaterialInstance(I)) { Mids.Add(M); M->SetVectorParameterValue(TEXT("PaintColor"), Paints[FMath::Abs(PaintIndex) % UE_ARRAY_COUNT(Paints)]); } }
	}
	Movement->Configure(Spec, ZC, Asset->DriveTorqueScale, Asset->DragScale);
	if (const USaltUserSettings* S = USaltUserSettings::Get(); S && bPlayer)
	{
		for (int32 I = 0; I < 4; ++I) { Movement->SetABSEnabled(I, S->bAbs); Movement->SetTractionControlEnabled(I, S->bTraction); }
		Movement->SetUseAutomaticGears(!S->bManualGears);
	}
	Audio->Configure(Spec, bPlayer);
	bCamReady = false; Dirt = 0.15f;
	return true;
}

void ASaltCarPawn::PlaceAt(const FVector& Ground, float YawDeg)
{
	SetActorLocationAndRotation(Ground + FVector(0, 0, ZC + 12.f), FRotator(0, YawDeg, 0), false, nullptr, ETeleportType::ResetPhysics);
	Chassis->SetPhysicsLinearVelocity(FVector::ZeroVector); Chassis->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
	Movement->ResetVehicle();
	LastVel = FVector::ZeroVector; bCamReady = false; StuckTime = 0;
}

void ASaltCarPawn::SetControls(float T, float B, float S, bool bH) { Throttle = T; Brake = B; Steer = S; bHandbrake = bH; }
void ASaltCarPawn::ShiftBy(int32 D) { if (D > 0) { Movement->SetChangeUpInput(true); } else { Movement->SetChangeDownInput(true); } }
void ASaltCarPawn::CycleCamera() { View = static_cast<ESaltCamera>((static_cast<int32>(View) + 1) % static_cast<int32>(ESaltCamera::Count)); bCamReady = false; }
void ASaltCarPawn::SetCameraActive(bool b) { Camera->SetActive(b); }
void ASaltCarPawn::SetAutopilot(TSharedPtr<dc::RaceLine> L, float Skill, float Start) { Auto = L; Brain = dc::RacerBrain(); Brain.Skill = Skill; Brain.Progress = Start; }
float ASaltCarPawn::SpeedMs() const { return Movement->GetForwardSpeed() * 0.01f; }
float ASaltCarPawn::Rpm() const { return Movement->GetEngineRotationSpeed(); }
int32 ASaltCarPawn::Gear() const { return Movement->GetCurrentGear(); }
bool ASaltCarPawn::AnyWheelOnGround() const { for (int32 I = 0; I < Movement->GetNumWheels(); ++I) { if (Movement->GetWheelState(I).bInContact) { return true; } } return false; }

void ASaltCarPawn::OnHit(UPrimitiveComponent*, AActor* Other, UPrimitiveComponent*, FVector Impulse, const FHitResult& Hit)
{
	const double Dv = Impulse.Size() * 0.01 / FMath::Max(Spec.Mass, 1.0);          // kg cm/s to m/s
	if (Hit.ImpactNormal.Z > 0.75) { return; }                                      // landing on the road is the suspension's job
	const bool bFront = FVector::DotProduct(GetActorForwardVector(), -Hit.ImpactNormal) > 0.6;
	PendingImpact = FMath::Max(PendingImpact, Damage.Impact(Dv, bFront));
}

void ASaltCarPawn::UpdateTyres()
{
	const USaltWorldSubsystem* W = USaltWorldSubsystem::Get(this);
	if (!W || !W->IsReady()) { return; }
	const FTransform T = GetActorTransform();
	float DirtGain = 0;
	for (int32 I = 0; I < 4; ++I)
	{
		const FVector P = T.TransformPosition(Movement->WheelSetups[I].AdditionalOffset);
		const dc::Surface S = ForceSurface >= 0 ? static_cast<dc::Surface>(ForceSurface) : W->Roads.SurfaceAt(Salt::ToCore2(P), W->Sky.Wetness);
		const dc::SurfaceGrip& G = dc::GetSurfaceGrip(S);
		// Physical materials on the world are all friction 1.0, so this multiplier is the whole story.
		Movement->SetWheelFrictionMultiplier(I, Spec.TyreMu * G.Mu * Damage.GripScale());
		if (S == dc::Surface::Gravel || S == dc::Surface::Grass) { DirtGain += 0.25f; }
	}
	Movement->SetMaxEngineTorque(Spec.PeakTorque() * (CarAsset ? CarAsset->DriveTorqueScale : 1.f) * Damage.PowerScale());
	const float V = FMath::Abs(SpeedMs());
	Dirt = FMath::Clamp(Dirt + (DirtGain * V * 0.00035f - W->Sky.Now.Rain * 0.0025f) * 0.05f * 10.f, 0.f, 1.f);
}

void ASaltCarPawn::UpdateStability(float Dt)
{
	const USaltUserSettings* S = USaltUserSettings::Get();
	const float V = SpeedMs();
	if ((bPlayer && S && !S->bStability) || bHandbrake || V < 8.f || !AnyWheelOnGround()) { return; }
	const FVector Av = Chassis->GetPhysicsAngularVelocityInRadians();
	const double Yaw = Av.Z, Limit = Spec.TyreMu * dc::Gravity / V * 1.1;
	if (FMath::Abs(Yaw) > Limit)
	{
		const double Excess = Yaw - FMath::Sign(Yaw) * Limit;
		Chassis->AddTorqueInRadians(FVector(0, 0, -Excess * YawDamping), NAME_None, true);
	}
}

void ASaltCarPawn::Tick(float Dt)
{
	Super::Tick(Dt);
	if (!CarAsset || Dt <= 0) { return; }
	const FVector Vel = Chassis->GetPhysicsLinearVelocity();
	const double G = ((Vel - LastVel) / Dt).Size2D() / 981.0;
	LastG = FMath::Lerp(LastG, FMath::Min(G, 4.0), 1.0 - FMath::Exp(-Dt * 8.0)); LastVel = Vel;
	OdometerKm += Vel.Size() * Dt * 1e-5;

	if (Auto.IsValid() && !bFrozen)
	{
		const dc::DriverInput In = Brain.Drive(*Auto, Spec, Salt::ToCore2(GetActorLocation()), FMath::DegreesToRadians(GetActorRotation().Yaw), SpeedMs(), Dt, Traffic);
		SetControls(In.Throttle, In.Brake, In.Steer, false);
		// Stuck or on its roof: put the car back on the line.
		StuckTime = (Brain.Stuck > 0 || GetActorUpVector().Z < 0.2f) ? StuckTime + Dt : 0.f;
		if (StuckTime > 4.f) { dc::Vec2 D; const dc::Vec3 P = Auto->Line.At(Brain.Progress + 6.0, &D); PlaceAt(Salt::ToUE(P), FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X))); }
	}
	const float Pull = static_cast<float>(Damage.SteerPull()) * FMath::Clamp(SpeedMs() / 10.f, 0.f, 1.f);
	Movement->SetThrottleInput(bFrozen ? 0.f : Throttle);
	Movement->SetBrakeInput(bFrozen ? 1.f : Brake);
	Movement->SetSteeringInput(FMath::Clamp(Steer + Pull, -1.f, 1.f));
	Movement->SetHandbrakeInput(bHandbrake || bFrozen);

	TyreTimer += Dt;
	if (TyreTimer > 0.05f) { TyreTimer = 0; UpdateTyres(); }
	UpdateStability(Dt);
	UpdateVisuals(Dt);
	UpdateCamera(Dt);
}

void ASaltCarPawn::SetScalar(FName Name, float V) { for (UMaterialInstanceDynamic* M : Mids) { M->SetScalarParameterValue(Name, V); } }

void ASaltCarPawn::UpdateVisuals(float Dt)
{
	Slip = 0;
	for (int32 I = 0; I < 4 && I < Movement->Wheels.Num(); ++I)
	{
		UChaosVehicleWheel* W = Movement->Wheels[I];
		if (!W) { continue; }
		const FWheelStatus& St = Movement->GetWheelState(I);
		const FVector At = Movement->WheelSetups[I].AdditionalOffset + FVector(0, 0, W->GetSuspensionOffset());
		const bool bLeft = I % 2 == 0;
		const float SteerDeg = W->GetSteerAngle();
		// The mesh's outboard face is +Y, so left wheels are turned half round and spin the other way.
		WheelMesh[I]->SetRelativeLocationAndRotation(At, FQuat(FRotator(0, SteerDeg + (bLeft ? 180.f : 0.f), 0)) * FQuat(FRotator(W->GetRotationAngle() * (bLeft ? -1.f : 1.f), 0, 0)));
		CaliperMesh[I]->SetRelativeLocationAndRotation(At, FRotator(0, SteerDeg + (I < 2 ? 180.f : 0.f), 0));
		if (St.bInContact) { Slip = FMath::Max(Slip, FMath::Clamp(FMath::Max(St.SlipMagnitude, St.SkidMagnitude) / 900.f, 0.f, 1.f)); }
	}
	SteeringMesh->SetRelativeRotation(FQuat(FRotator(-SteeringTilt, 0, 0)) * FQuat(FRotator(0, 0, Movement->GetSteeringInput() * 140.f)));

	const USaltWorldSubsystem* W = USaltWorldSubsystem::Get(this);
	const float Night = W ? static_cast<float>(W->Sky.Sun().LampLevel) : 0.f;
	const bool bLights = Night > 0.25f || (W && W->Sky.Now.Rain > 0.3);
	for (USpotLightComponent* L : Headlights) { L->SetVisibility(bLights); L->SetIntensity(bLights ? 26000.f : 0.f); }
	SetScalar(TEXT("Headlight"), bLights ? 1.f : 0.15f);
	SetScalar(TEXT("Brakelight"), Movement->GetBrakeInput() > 0.05f ? 1.f : (bLights ? 0.22f : 0.f));
	SetScalar(TEXT("Reverselight"), Gear() < 0 ? 1.f : 0.f);
	SetScalar(TEXT("Dirt"), Dirt); SetScalar(TEXT("Scratches"), static_cast<float>(Damage.Body));
	Audio->Update(Rpm(), Movement->GetThrottleInput(), Slip, FMath::Abs(SpeedMs()), W ? static_cast<float>(W->Sky.Wetness) : 0.f);
}

void ASaltCarPawn::UpdateCamera(float Dt)
{
	if (!bPlayer) { return; }
	const float Kmh = FMath::Abs(SpeedMs()) * 3.6f, Fast = FMath::Clamp(Kmh / FovSpeedKmh, 0.f, 1.f);
	Camera->SetFieldOfView(FMath::Lerp(FovAtRest, FovAtSpeed, FMath::InterpEaseOut(0.f, 1.f, Fast, 1.6f)));
	const FTransform T = GetActorTransform();
	if (View != ESaltCamera::Chase)
	{
		const FVector L = View == ESaltCamera::Hood ? Hood : Eye;
		Camera->SetWorldLocationAndRotation(T.TransformPosition(L), T.TransformRotation(FQuat(FRotator(View == ESaltCamera::Cockpit ? -3.f : -2.f, 0, 0))));
		return;
	}
	// Chase: follows the direction of travel more than the nose, so slides are visible.
	const FVector Vel = Chassis->GetPhysicsLinearVelocity();
	const float Nose = GetActorRotation().Yaw;
	float Want = Nose;
	if (Vel.Size2D() > 400.f && SpeedMs() > 0) { Want = Nose + 0.45f * FMath::FindDeltaAngleDegrees(Nose, static_cast<float>(Vel.Rotation().Yaw)); }
	if (!bCamReady) { CamYaw = Want; CamPitch = GetActorRotation().Pitch; bCamReady = true; }
	CamYaw += FMath::FindDeltaAngleDegrees(CamYaw, Want) * (1.f - FMath::Exp(-Dt * ChaseLag));
	CamPitch = FMath::FInterpTo(CamPitch, GetActorRotation().Pitch * 0.7f, Dt, 4.f);
	const float Size = Spec.Length / 4.4f;
	const FVector Pivot = GetActorLocation() + FVector(0, 0, 40.f);
	const FRotator R(CamPitch - 6.f, CamYaw, 0);
	FVector At = Pivot - FRotator(CamPitch, CamYaw, 0).Vector() * (ChaseDistance * Size + 70.f * Fast) + FVector(0, 0, ChaseHeight * FMath::Sqrt(Size));
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(SaltChase), false, this);
	if (GetWorld()->SweepSingleByObjectType(Hit, Pivot, At, FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeSphere(22.f), Q)) { At = Hit.Location; }
	Camera->SetWorldLocationAndRotation(At, R);
}
