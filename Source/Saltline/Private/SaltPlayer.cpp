#include "SaltPlayer.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/BoxComponent.h"
#include "EngineUtils.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "SaltAssets.h"
#include "SaltCarPawn.h"
#include "SaltCore.h"
#include "SaltEvents.h"
#include "SaltGameInstance.h"
#include "SaltScreen.h"
#include "SaltSettings.h"
#include "SaltSky.h"
#include "SaltTests.h"
#include "SaltTraffic.h"
#include "SaltWorld.h"
#include "UnrealClient.h"

// ---------------------------------------------------------------- game mode
ASaltGameMode::ASaltGameMode()
{
	PlayerControllerClass = ASaltPlayerController::StaticClass();
	DefaultPawnClass = nullptr;
	CarClass = TSoftClassPtr<ASaltCarPawn>(FSoftObjectPath(TEXT("/Game/Blueprints/BP_PlayerCar.BP_PlayerCar_C")));
}
UClass* ASaltGameMode::ResolveCarClass() const { UClass* C = CarClass.LoadSynchronous(); return C ? C : ASaltCarPawn::StaticClass(); }

void ASaltGameMode::StartPlay()
{
	// The map can carry its own copies for tuning; anything missing is spawned here.
	UWorld* W = GetWorld();
	const auto Ensure = [W](UClass* C) { for (TActorIterator<AActor> It(W, C); It; ++It) { return; } W->SpawnActor<AActor>(C); };
	Ensure(ASaltSky::StaticClass()); Ensure(ASaltTraffic::StaticClass()); Ensure(ASaltEvents::StaticClass());
	Super::StartPlay();
	if (ASaltTestDirector::IsRequested()) { W->SpawnActor<ASaltTestDirector>(); }
}

// ---------------------------------------------------------------- controller
ASaltPlayerController::ASaltPlayerController() { bShouldPerformFullTickWhenPaused = true; bShowMouseCursor = false; }

ASaltCarPawn* ASaltPlayerController::Car() const { return Cast<ASaltCarPawn>(GetPawn()); }
ASaltEvents* ASaltPlayerController::Events() const { for (TActorIterator<ASaltEvents> It(GetWorld()); It; ++It) { return *It; } return nullptr; }

void ASaltPlayerController::BeginPlay()
{
	Super::BeginPlay();
	if (USaltUserSettings* S = USaltUserSettings::Get()) { S->ApplySettings(false); }
	if (GEngine && GEngine->GameViewport) { SAssignNew(ScreenWidget, SSaltScreen).Owner(this); GEngine->GameViewport->AddViewportWidgetContent(ScreenWidget.ToSharedRef(), 10); }
	if (const USaltGameInstance* Gi = GetGameInstance<USaltGameInstance>()) { if (USaltWorldSubsystem* W = USaltWorldSubsystem::Get(this)) { W->Sky.Hour = Gi->Career.TimeOfDay; } }
	RespawnCar(false);
	if (!ASaltTestDirector::IsRequested()) { OpenMenu([this](FSaltMenuPage& P) { MainPage(P); }); }
}

void ASaltPlayerController::EndPlay(const EEndPlayReason::Type Reason)
{
	if (ScreenWidget.IsValid() && GEngine && GEngine->GameViewport) { GEngine->GameViewport->RemoveViewportWidgetContent(ScreenWidget.ToSharedRef()); }
	ScreenWidget.Reset();
	Super::EndPlay(Reason);
}

void ASaltPlayerController::RespawnCar(bool bAtGarage)
{
	USaltGameInstance* Gi = GetGameInstance<USaltGameInstance>(); const USaltWorldSubsystem* W = USaltWorldSubsystem::Get(this); const ASaltGameMode* Gm = GetWorld()->GetAuthGameMode<ASaltGameMode>();
	if (!Gi || !W || !Gm) { return; }
	dc::OwnedCar& Own = Gi->Career.Current(); USaltCarAsset* Asset = Gi->FindCar(Own.Id);
	if (!Asset) { UE_LOG(LogSalt, Error, TEXT("Unknown car %s"), *Salt::ToStr(Own.Id)); return; }
	FVector At; float Yaw = 0; ASaltCarPawn* Old = Car();
	const auto Curb = [&](const dc::Vec2& P) { const dc::RoadHit H = W->Roads.Nearest(P, 400.0); if (H.Edge < 0) { return; } const dc::RoadEdge& E = W->Roads.Edges[static_cast<size_t>(H.Edge)]; const double S = FMath::Clamp(H.S, E.TrimA + 12.0, FMath::Max(E.Length() - E.TrimB - 12.0, E.TrimA + 12.0)); size_t K = 1; while (K + 1 < E.Pts.size() && E.Pts[K].S < S) { ++K; } const dc::Vec2 T = (E.Pts[K].P.XY() - E.Pts[K - 1].P.XY()).Norm(), R = T.Right(); const double O = E.HalfWidth() - 1.7; At = Salt::ToUE(dc::Vec3(E.Pts[K].P.X + R.X * O, E.Pts[K].P.Y + R.Y * O, E.Pts[K].P.Z)); Yaw = FMath::RadiansToDegrees(FMath::Atan2(T.Y, T.X)); };
	if (Old && !bAtGarage) { At = Old->GetActorLocation() - FVector(0, 0, 60); Yaw = Old->GetActorRotation().Yaw; }
	else if (!bAtGarage && Gi->Career.bHasLastPos) { At = Salt::ToUE(Gi->Career.LastPos); Yaw = Gi->Career.LastYaw; }
	else { const int N = FMath::Clamp(W->World["garage"]["node"].AsInt(0), 0, static_cast<int32>(W->Roads.Nodes.size()) - 1); Curb(W->Roads.Nodes[static_cast<size_t>(N)].P.XY()); }
	if (Old) { UnPossess(); Old->Destroy(); }
	FActorSpawnParameters Sp; Sp.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ASaltCarPawn* C = GetWorld()->SpawnActor<ASaltCarPawn>(Gm->ResolveCarClass(), FTransform(FRotator(0, Yaw, 0), At + FVector(0, 0, 100)), Sp);
	if (!C || !C->Setup(Asset, Own.Up, Own.Dmg, Own.Paint, true)) { return; }
	C->PlaceAt(At, Yaw); Possess(C); C->SetCameraActive(true); SetViewTarget(C); Tape.Reset();
}

void ASaltPlayerController::ResetToRoad()
{
	ASaltCarPawn* C = Car(); const USaltWorldSubsystem* W = USaltWorldSubsystem::Get(this); if (!C || !W) { return; }
	const dc::RoadHit H = W->Roads.Nearest(Salt::ToCore2(C->GetActorLocation()), 600.0); if (H.Edge < 0) { return; }
	const FVector F = C->GetActorForwardVector(); const dc::Vec2 D = H.Dir.X * F.X + H.Dir.Y * F.Y < 0 ? H.Dir * -1.0 : H.Dir; const dc::Vec2 R = D.Right(); const double O = W->Roads.Edges[static_cast<size_t>(H.Edge)].HalfWidth() * 0.45;
	C->PlaceAt(Salt::ToUE(dc::Vec3(H.P.X + R.X * O, H.P.Y + R.Y * O, H.P.Z)), FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X)));
}

// ---------------------------------------------------------------- input
void ASaltPlayerController::SetupInputComponent() { Super::SetupInputComponent(); Bind(); }

void ASaltPlayerController::Bind()
{
	UEnhancedInputComponent* In = Cast<UEnhancedInputComponent>(InputComponent);
	if (!In) { UE_LOG(LogSalt, Error, TEXT("Enhanced Input is not the default input component")); return; }
	DriveKeys = NewObject<UInputMappingContext>(this); MenuKeys = NewObject<UInputMappingContext>(this);
	const auto Act = [this](const TCHAR* Name, EInputActionValueType Type) { UInputAction* A = NewObject<UInputAction>(this, Name); A->ValueType = Type; A->bTriggerWhenPaused = true; Actions.Add(Name, A); return A; };
	const auto Negate = [this](FEnhancedActionKeyMapping& M) { M.Modifiers.Add(NewObject<UInputModifierNegate>(this)); };
	const auto Dead = [this](FEnhancedActionKeyMapping& M, float Lo) { UInputModifierDeadZone* D = NewObject<UInputModifierDeadZone>(this); D->LowerThreshold = Lo; M.Modifiers.Add(D); };
	const auto SwizzleY = [this](FEnhancedActionKeyMapping& M) { M.Modifiers.Add(NewObject<UInputModifierSwizzleAxis>(this)); };

	UInputAction* T = Act(TEXT("Throttle"), EInputActionValueType::Axis1D); DriveKeys->MapKey(T, EKeys::W); DriveKeys->MapKey(T, EKeys::Up); DriveKeys->MapKey(T, EKeys::Gamepad_RightTriggerAxis);
	UInputAction* B = Act(TEXT("Brake"), EInputActionValueType::Axis1D); DriveKeys->MapKey(B, EKeys::S); DriveKeys->MapKey(B, EKeys::Down); DriveKeys->MapKey(B, EKeys::Gamepad_LeftTriggerAxis);
	UInputAction* S = Act(TEXT("Steer"), EInputActionValueType::Axis1D); DriveKeys->MapKey(S, EKeys::D); DriveKeys->MapKey(S, EKeys::Right); Negate(DriveKeys->MapKey(S, EKeys::A)); Negate(DriveKeys->MapKey(S, EKeys::Left)); Dead(DriveKeys->MapKey(S, EKeys::Gamepad_LeftX), 0.12f);
	UInputAction* L = Act(TEXT("Look"), EInputActionValueType::Axis2D); DriveKeys->MapKey(L, EKeys::Mouse2D); Dead(DriveKeys->MapKey(L, EKeys::Gamepad_Right2D), 0.15f);
	UInputAction* M = Act(TEXT("Move"), EInputActionValueType::Axis2D); Dead(DriveKeys->MapKey(M, EKeys::Gamepad_Left2D), 0.15f); DriveKeys->MapKey(M, EKeys::D); Negate(DriveKeys->MapKey(M, EKeys::A)); SwizzleY(DriveKeys->MapKey(M, EKeys::W)); { FEnhancedActionKeyMapping& K = DriveKeys->MapKey(M, EKeys::S); Negate(K); SwizzleY(K); }
	In->BindAction(T, ETriggerEvent::Triggered, this, &ASaltPlayerController::OnThrottle); In->BindAction(T, ETriggerEvent::Completed, this, &ASaltPlayerController::OnThrottle);
	In->BindAction(B, ETriggerEvent::Triggered, this, &ASaltPlayerController::OnBrake); In->BindAction(B, ETriggerEvent::Completed, this, &ASaltPlayerController::OnBrake);
	In->BindAction(S, ETriggerEvent::Triggered, this, &ASaltPlayerController::OnSteer); In->BindAction(S, ETriggerEvent::Completed, this, &ASaltPlayerController::OnSteer);
	In->BindAction(L, ETriggerEvent::Triggered, this, &ASaltPlayerController::OnLook); In->BindAction(L, ETriggerEvent::Completed, this, &ASaltPlayerController::OnLook);
	In->BindAction(M, ETriggerEvent::Triggered, this, &ASaltPlayerController::OnMove); In->BindAction(M, ETriggerEvent::Completed, this, &ASaltPlayerController::OnMove);
	UInputAction* H = Act(TEXT("Handbrake"), EInputActionValueType::Boolean); DriveKeys->MapKey(H, EKeys::SpaceBar); DriveKeys->MapKey(H, EKeys::Gamepad_FaceButton_Bottom); In->BindAction(H, ETriggerEvent::Triggered, this, &ASaltPlayerController::OnHandbrake); In->BindAction(H, ETriggerEvent::Completed, this, &ASaltPlayerController::OnHandbrake);

	const auto Press = [&](UInputMappingContext* Ctx, const TCHAR* Name, std::initializer_list<FKey> Keys, void (ASaltPlayerController::*Fn)()) { UInputAction* A = Act(Name, EInputActionValueType::Boolean); for (const FKey& K : Keys) { Ctx->MapKey(A, K); } In->BindAction(A, ETriggerEvent::Started, this, Fn); };
	Press(DriveKeys, TEXT("Pause"), { EKeys::Escape, EKeys::Gamepad_Special_Right }, &ASaltPlayerController::OnPause);
	Press(DriveKeys, TEXT("Camera"), { EKeys::C, EKeys::Gamepad_FaceButton_Top }, &ASaltPlayerController::OnCamera);
	Press(DriveKeys, TEXT("Reset"), { EKeys::R, EKeys::Gamepad_Special_Left }, &ASaltPlayerController::OnReset);
	Press(DriveKeys, TEXT("ShiftUp"), { EKeys::E, EKeys::Gamepad_RightShoulder }, &ASaltPlayerController::OnUp);
	Press(DriveKeys, TEXT("ShiftDown"), { EKeys::Q, EKeys::Gamepad_LeftShoulder }, &ASaltPlayerController::OnDown);
	Press(DriveKeys, TEXT("Photo"), { EKeys::P, EKeys::Gamepad_DPad_Up }, &ASaltPlayerController::OnPhoto);
	Press(DriveKeys, TEXT("Replay"), { EKeys::V, EKeys::Gamepad_DPad_Down }, &ASaltPlayerController::OnReplay);
	Press(MenuKeys, TEXT("NavUp"), { EKeys::Up, EKeys::W, EKeys::Gamepad_DPad_Up, EKeys::Gamepad_LeftStick_Up }, &ASaltPlayerController::OnNavUp);
	Press(MenuKeys, TEXT("NavDown"), { EKeys::Down, EKeys::S, EKeys::Gamepad_DPad_Down, EKeys::Gamepad_LeftStick_Down }, &ASaltPlayerController::OnNavDown);
	Press(MenuKeys, TEXT("NavLeft"), { EKeys::Left, EKeys::A, EKeys::Gamepad_DPad_Left, EKeys::Gamepad_LeftStick_Left }, &ASaltPlayerController::OnNavLeft);
	Press(MenuKeys, TEXT("NavRight"), { EKeys::Right, EKeys::D, EKeys::Gamepad_DPad_Right, EKeys::Gamepad_LeftStick_Right }, &ASaltPlayerController::OnNavRight);
	Press(MenuKeys, TEXT("Accept"), { EKeys::Enter, EKeys::SpaceBar, EKeys::Gamepad_FaceButton_Bottom }, &ASaltPlayerController::OnAccept);
	Press(MenuKeys, TEXT("Back"), { EKeys::Escape, EKeys::BackSpace, EKeys::Gamepad_FaceButton_Right }, &ASaltPlayerController::MenuBack);
	if (UEnhancedInputLocalPlayerSubsystem* Sys = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer())) { Sys->AddMappingContext(DriveKeys, 0); }
}

void ASaltPlayerController::OnThrottle(const FInputActionValue& V) { Throttle = V.Get<float>(); }
void ASaltPlayerController::OnBrake(const FInputActionValue& V) { Brake = V.Get<float>(); }
void ASaltPlayerController::OnSteer(const FInputActionValue& V) { Steer = V.Get<float>(); }
void ASaltPlayerController::OnLook(const FInputActionValue& V) { Look = V.Get<FVector2D>(); }
void ASaltPlayerController::OnMove(const FInputActionValue& V) { Move = V.Get<FVector2D>(); }
void ASaltPlayerController::OnHandbrake(const FInputActionValue& V) { bHand = V.Get<bool>(); }
void ASaltPlayerController::OnPause() { if (Screen == ESaltScreen::Photo) { EnterPhoto(false); } else if (Screen == ESaltScreen::Replay) { EnterReplay(false); } else { OpenMenu([this](FSaltMenuPage& P) { PausePage(P); }); } }
void ASaltPlayerController::OnCamera() { if (ASaltCarPawn* C = Car(); C && Screen == ESaltScreen::Driving) { C->CycleCamera(); } }
void ASaltPlayerController::OnReset() { if (Screen == ESaltScreen::Driving) { ResetToRoad(); } }
void ASaltPlayerController::OnUp() { if (Screen == ESaltScreen::Photo) { PhotoFstop = FMath::Min(PhotoFstop * 1.41f, 22.f); } else if (ASaltCarPawn* C = Car()) { C->ShiftBy(1); } }
void ASaltPlayerController::OnDown() { if (Screen == ESaltScreen::Photo) { PhotoFstop = FMath::Max(PhotoFstop / 1.41f, 1.4f); } else if (ASaltCarPawn* C = Car()) { C->ShiftBy(-1); } }
void ASaltPlayerController::OnPhoto() { EnterPhoto(Screen != ESaltScreen::Photo); }
void ASaltPlayerController::OnReplay() { if (Screen == ESaltScreen::Photo) { FScreenshotRequest::RequestScreenshot(FString(), false, true); } else { EnterReplay(Screen != ESaltScreen::Replay); } }

void ASaltPlayerController::PlayerTick(float Dt)
{
	Super::PlayerTick(Dt);
	USaltGameInstance* Gi = GetGameInstance<USaltGameInstance>(); ASaltCarPawn* C = Car();
	if (Screen == ESaltScreen::Photo) { TickPhoto(Dt); return; }
	if (Screen == ESaltScreen::Replay) { TickReplay(Dt); return; }
	if (!C || Screen == ESaltScreen::Menu || C->HasAutopilot()) { return; }
	C->SetControls(Throttle, Brake, Steer, bHand);
	TapeTimer += Dt; if (TapeTimer >= 1.f / 30.f) { TapeTimer = 0; Tape.Add({ C->GetActorTransform(), static_cast<float>(GetWorld()->GetTimeSeconds()) }); if (Tape.Num() > 30 * 40) { Tape.RemoveAt(0, Tape.Num() - 30 * 40); } }
	// Fell out of the world, or into the sea.
	const FVector L = C->GetActorLocation(); if (L.Z < -300.0) { ResetToRoad(); }
	if (Gi)
	{
		dc::OwnedCar& Own = Gi->Career.Current(); Own.Dmg = C->Damage; Own.Odometer += FMath::Abs(C->SpeedMs()) * Dt * 0.001; Gi->Career.PlaySeconds += Dt;
		SaveTimer += Dt;
		if (SaveTimer > 60.f && FMath::Abs(C->SpeedMs()) < 60.f) { SaveTimer = 0; const USaltWorldSubsystem* W = USaltWorldSubsystem::Get(this); if (Events() && Events()->Mode == ESaltMode::FreeRoam) { Gi->Career.LastPos = Salt::ToCore(L - FVector(0, 0, 60)); Gi->Career.LastYaw = C->GetActorRotation().Yaw; Gi->Career.bHasLastPos = true; } if (W) { Gi->Career.TimeOfDay = W->Sky.Hour; } Gi->SaveCareer(); }
	}
}

// ---------------------------------------------------------------- photo and replay
void ASaltPlayerController::EnterPhoto(bool bOn)
{
	if (bOn && Screen != ESaltScreen::Driving && Screen != ESaltScreen::Replay) { return; }
	if (bOn)
	{
		const FVector At = PlayerCameraManager->GetCameraLocation(); const FRotator R = PlayerCameraManager->GetCameraRotation();
		if (Screen == ESaltScreen::Replay) { EnterReplay(false); }
		FreeCam = GetWorld()->SpawnActor<ACameraActor>(At, R); FreeCam->GetCameraComponent()->SetConstraintAspectRatio(false); SetViewTarget(FreeCam); Screen = ESaltScreen::Photo; SetPause(true);
		if (Car()) { PhotoFocus = FVector::Dist(At, Car()->GetActorLocation()); }
	}
	else { SetPause(false); Screen = ESaltScreen::Driving; SetViewTarget(GetPawn()); if (FreeCam) { FreeCam->Destroy(); FreeCam = nullptr; } }
}
void ASaltPlayerController::TickPhoto(float Dt)
{
	if (!FreeCam) { return; }
	FRotator R = FreeCam->GetActorRotation(); R.Yaw += Look.X * 1.4f; R.Pitch = FMath::Clamp(R.Pitch + Look.Y * 1.4f, -85.f, 85.f); R.Roll = 0;
	FVector P = FreeCam->GetActorLocation() + (R.Vector() * Move.Y + FRotationMatrix(R).GetUnitAxis(EAxis::Y) * Move.X + FVector(0, 0, Throttle * 0.f)) * 900.f * Dt;
	if (Car()) { const FVector O = Car()->GetActorLocation(); P = O + (P - O).GetClampedToMaxSize(4000.0); PhotoFocus = FVector::Dist(P, O); }
	FHitResult Hit; if (GetWorld()->LineTraceSingleByObjectType(Hit, P + FVector(0, 0, 200), P - FVector(0, 0, 40), FCollisionObjectQueryParams(ECC_WorldStatic))) { P.Z = FMath::Max(P.Z, Hit.ImpactPoint.Z + 40.0); }
	FreeCam->SetActorLocationAndRotation(P, R);
	UCameraComponent* C = FreeCam->GetCameraComponent(); C->SetFieldOfView(PhotoFov);
	FPostProcessSettings& S = C->PostProcessSettings; S.bOverride_DepthOfFieldFstop = true; S.DepthOfFieldFstop = PhotoFstop; S.bOverride_DepthOfFieldFocalDistance = true; S.DepthOfFieldFocalDistance = PhotoFocus; S.bOverride_DepthOfFieldSensorWidth = true; S.DepthOfFieldSensorWidth = 36.f;
}
void ASaltPlayerController::EnterReplay(bool bOn)
{
	ASaltCarPawn* C = Car(); if (!C) { return; }
	if (bOn)
	{
		if (Screen != ESaltScreen::Driving || Tape.Num() < 60 || (Events() && Events()->Mode != ESaltMode::FreeRoam)) { return; }
		Screen = ESaltScreen::Replay; ReplayAt = 0; C->Chassis->SetSimulatePhysics(false); FreeCam = GetWorld()->SpawnActor<ACameraActor>(); SetViewTarget(FreeCam);
	}
	else
	{
		Screen = ESaltScreen::Driving; const FTransform T = Tape.Last().Pose; C->Chassis->SetSimulatePhysics(true); C->SetActorTransform(T, false, nullptr, ETeleportType::ResetPhysics);
		SetViewTarget(C); if (FreeCam) { FreeCam->Destroy(); FreeCam = nullptr; } Tape.Reset();
	}
}
void ASaltPlayerController::TickReplay(float Dt)
{
	ASaltCarPawn* C = Car(); if (!C || !FreeCam || Tape.Num() < 2) { return; }
	ReplayAt += Dt * 30.f; if (ReplayAt >= Tape.Num() - 1) { ReplayAt = 0; }
	const int32 I = FMath::Clamp(static_cast<int32>(ReplayAt), 0, Tape.Num() - 2); FTransform T; T.Blend(Tape[I].Pose, Tape[I + 1].Pose, ReplayAt - I); C->SetActorTransform(T, false, nullptr, ETeleportType::TeleportPhysics);
	// Trackside cameras: a new spot every five seconds, ahead of the car and off to one side.
	const int32 Shot = I / 150, Key = FMath::Min(Shot * 150 + 75, Tape.Num() - 1); const FTransform& K = Tape[Key].Pose; const float Sd = Shot % 2 ? 1.f : -1.f;
	FVector At = K.TransformPosition(FVector(300, Sd * (650.f + 160.f * (Shot % 3)), 90.f + 130.f * (Shot % 3)));
	FHitResult Hit; if (GetWorld()->LineTraceSingleByObjectType(Hit, At + FVector(0, 0, 1500), At - FVector(0, 0, 1500), FCollisionObjectQueryParams(ECC_WorldStatic))) { At.Z = FMath::Max(At.Z, Hit.ImpactPoint.Z + 60.0); }
	const FVector To = C->GetActorLocation() - At; FreeCam->SetActorLocationAndRotation(At, To.Rotation());
	UCameraComponent* Cc = FreeCam->GetCameraComponent(); const float Dist = To.Size(); Cc->SetFieldOfView(FMath::Clamp(2.f * FMath::RadiansToDegrees(FMath::Atan(420.f / Dist)), 14.f, 65.f));
	FPostProcessSettings& S = Cc->PostProcessSettings; S.bOverride_DepthOfFieldFstop = true; S.DepthOfFieldFstop = 2.8f; S.bOverride_DepthOfFieldFocalDistance = true; S.DepthOfFieldFocalDistance = Dist;
}

// ---------------------------------------------------------------- menus
void ASaltPlayerController::OpenMenu(TFunction<void(FSaltMenuPage&)> Build)
{
	FSaltMenuPage P; P.Rebuild = Build; Build(P); while (P.Items.IsValidIndex(P.Selected) && !P.Items[P.Selected].bEnabled) { ++P.Selected; }
	if (!P.Items.IsValidIndex(P.Selected)) { P.Selected = 0; }
	Stack.Add(MoveTemp(P)); Screen = ESaltScreen::Menu; SetPause(true); bShowMouseCursor = true;
	FInputModeGameAndUI M; M.SetHideCursorDuringCapture(false); SetInputMode(M);
	if (UEnhancedInputLocalPlayerSubsystem* S = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer())) { S->RemoveMappingContext(DriveKeys); S->AddMappingContext(MenuKeys, 1); }
	Throttle = Brake = Steer = 0; bHand = false;
}
void ASaltPlayerController::CloseMenu()
{
	Stack.Reset(); Screen = ESaltScreen::Driving; SetPause(false); bShowMouseCursor = false; SetInputMode(FInputModeGameOnly());
	if (UEnhancedInputLocalPlayerSubsystem* S = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer())) { S->RemoveMappingContext(MenuKeys); S->AddMappingContext(DriveKeys, 0); }
}
void ASaltPlayerController::MenuBack() { if (Stack.Num() > 1) { Stack.Pop(); Refresh(); } else if (Stack.Num() == 1) { CloseMenu(); } }
void ASaltPlayerController::Refresh() { if (Stack.Num()) { FSaltMenuPage& P = Stack.Last(); const int32 Keep = P.Selected; P.Items.Reset(); P.Rebuild(P); P.Selected = FMath::Clamp(Keep, 0, FMath::Max(0, P.Items.Num() - 1)); } }
void ASaltPlayerController::MenuMove(int32 D) { if (!Stack.Num() || !Stack.Last().Items.Num()) { return; } FSaltMenuPage& P = Stack.Last(); for (int32 I = 0; I < P.Items.Num(); ++I) { P.Selected = (P.Selected + D + P.Items.Num()) % P.Items.Num(); if (P.Items[P.Selected].bEnabled) { break; } } }
void ASaltPlayerController::MenuAccept()
{
	if (!Stack.Num() || !Stack.Last().Items.IsValidIndex(Stack.Last().Selected)) { return; }
	const FSaltMenuItem It = Stack.Last().Items[Stack.Last().Selected];          // copy: the callback may rebuild the page
	if (!It.bEnabled) { return; }
	const int32 Depth = Stack.Num(); if (It.Accept) { It.Accept(); } else if (It.Adjust) { It.Adjust(1); }
	if (Stack.Num() == Depth) { Refresh(); }
}
void ASaltPlayerController::MenuAdjust(int32 D) { if (!Stack.Num() || !Stack.Last().Items.IsValidIndex(Stack.Last().Selected)) { return; } const FSaltMenuItem It = Stack.Last().Items[Stack.Last().Selected]; if (It.bEnabled && It.Adjust) { It.Adjust(D); Refresh(); } }

static FString Credits(int64 N) { return FString::Printf(TEXT("%s cr"), *FText::AsNumber(N).ToString()); }

void ASaltPlayerController::MainPage(FSaltMenuPage& P)
{
	USaltGameInstance* Gi = GetGameInstance<USaltGameInstance>(); P.Title = TEXT("Saltline"); P.Note = TEXT("An island, ten cars, no hurry.");
	P.Items.Add({ TEXT("Drive"), Gi->HasSave() ? TEXT("Continue") : TEXT("New game"), [this] { CloseMenu(); } });
	P.Items.Add({ TEXT("Garage"), FString(), [this] { OpenMenu([this](FSaltMenuPage& Q) { GaragePage(Q); }); } });
	P.Items.Add({ TEXT("Settings"), FString(), [this] { OpenMenu([this](FSaltMenuPage& Q) { SettingsPage(Q); }); } });
	P.Items.Add({ TEXT("Controls"), FString(), [this] { OpenMenu([this](FSaltMenuPage& Q) { ControlsPage(Q); }); } });
	P.Items.Add({ TEXT("Start over"), TEXT("Erases progress"), [this, Gi] { OpenMenu([this, Gi](FSaltMenuPage& Q) { Q.Title = TEXT("Start over?"); Q.Note = TEXT("Your cars, money and records will be erased."); Q.Items.Add({ TEXT("Keep my progress"), FString(), [this] { MenuBack(); } }); Q.Items.Add({ TEXT("Erase and start over"), FString(), [this, Gi] { Gi->NewCareer(); if (Events()) { Events()->Cancel(); } CloseMenu(); RespawnCar(true); } }); }); }, nullptr, Gi->HasSave() });
	P.Items.Add({ TEXT("Quit"), FString(), [this, Gi] { Gi->SaveCareer(); UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false); } });
}
void ASaltPlayerController::PausePage(FSaltMenuPage& P)
{
	USaltGameInstance* Gi = GetGameInstance<USaltGameInstance>(); ASaltEvents* E = Events(); const bool bBusy = E && E->Mode != ESaltMode::FreeRoam;
	P.Title = TEXT("Paused"); P.Note = FString::Printf(TEXT("%s   Level %d"), *Credits(Gi->Career.Money), Gi->Career.Level());
	P.Items.Add({ TEXT("Resume"), FString(), [this] { CloseMenu(); } });
	if (bBusy) { P.Items.Add({ TEXT("Restart event"), FString(), [this, E] { CloseMenu(); E->Restart(); } }); P.Items.Add({ TEXT("Leave event"), FString(), [this, E] { CloseMenu(); E->Cancel(); } }); }
	else
	{
		P.Items.Add({ TEXT("Races and time trials"), FString(), [this] { OpenMenu([this](FSaltMenuPage& Q) { EventPage(Q); }); } });
		P.Items.Add({ TEXT("Deliveries"), FString(), [this] { OpenMenu([this](FSaltMenuPage& Q) { DeliveryPage(Q); }); } });
		P.Items.Add({ TEXT("Garage"), FString(), [this] { OpenMenu([this](FSaltMenuPage& Q) { GaragePage(Q); }); } });
		P.Items.Add({ TEXT("Time and weather"), FString(), [this] { OpenMenu([this](FSaltMenuPage& Q) { WorldPage(Q); }); } });
	}
	P.Items.Add({ TEXT("Settings"), FString(), [this] { OpenMenu([this](FSaltMenuPage& Q) { SettingsPage(Q); }); } });
	P.Items.Add({ TEXT("Controls"), FString(), [this] { OpenMenu([this](FSaltMenuPage& Q) { ControlsPage(Q); }); } });
	P.Items.Add({ TEXT("Save and quit"), FString(), [this, Gi] { Gi->SaveCareer(); UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false); } });
}
void ASaltPlayerController::GaragePage(FSaltMenuPage& P)
{
	USaltGameInstance* Gi = GetGameInstance<USaltGameInstance>(); dc::Career& C = Gi->Career; const dc::CarSpec* S = Gi->CurrentSpec(); if (!S) { return; }
	P.Title = TEXT("Garage"); P.Note = FString::Printf(TEXT("%s   %s %s, %.0f kW, %.0f kg, %.0f km driven"), *Credits(C.Money), *Salt::ToStr(S->Maker), *Salt::ToStr(S->Name), S->PeakPowerKw(), S->Mass, C.Current().Odometer);
	for (int32 I = 0; I < static_cast<int32>(C.Cars.size()); ++I) { const USaltCarAsset* A = Gi->FindCar(C.Cars[I].Id); if (!A) { continue; } P.Items.Add({ Salt::ToStr(A->Spec.Maker + " " + A->Spec.Name), I == C.CurrentCar ? TEXT("Driving") : TEXT("Switch to"), [this, Gi, I] { Gi->Career.Select(I); RespawnCar(false); Gi->SaveCareer(); } }); }
	P.Items.Add({ TEXT("Upgrades"), FString(), [this] { OpenMenu([this](FSaltMenuPage& Q) { UpgradePage(Q); }); } });
	P.Items.Add({ TEXT("Paint"), FString::Printf(TEXT("< %d >"), C.Current().Paint + 1), nullptr, [this, Gi](int32 D) { int& K = Gi->Career.Current().Paint; K = (K + D + 12) % 12; RespawnCar(false); Gi->SaveCareer(); } });
	const int Fix = C.RepairCost(*S); P.Items.Add({ TEXT("Repair"), Fix > 0 ? Credits(Fix) : TEXT("No damage"), [this, Gi, S] { if (Gi->Career.Repair(*S)) { RespawnCar(false); Gi->SaveCareer(); } }, nullptr, Fix > 0 && C.Money >= Fix });
	P.Items.Add({ TEXT("Buy a car"), FString(), [this] { OpenMenu([this](FSaltMenuPage& Q) { DealerPage(Q); }); } });
	P.Items.Add({ TEXT("Sell this car"), Credits(S->Price * 6 / 10), [this, Gi, S] { if (Gi->Career.Sell(Gi->Career.CurrentCar, *S)) { RespawnCar(false); Gi->SaveCareer(); } }, nullptr, C.Cars.size() > 1 });
}
void ASaltPlayerController::DealerPage(FSaltMenuPage& P)
{
	USaltGameInstance* Gi = GetGameInstance<USaltGameInstance>(); P.Title = TEXT("Buy a car"); P.Note = Credits(Gi->Career.Money);
	for (const USaltCarAsset* A : Gi->GetCars()) { const dc::CarSpec* S = &A->Spec; const bool bOwn = Gi->Career.Owns(S->Id); P.Items.Add({ FString::Printf(TEXT("%s %s  (%s, 0-100 in %.1f s)"), *Salt::ToStr(S->Maker), *Salt::ToStr(S->Name), *Salt::ToStr(S->Class), S->Target.ZeroTo100), bOwn ? TEXT("Owned") : Credits(S->Price), [this, Gi, S] { if (Gi->Career.Buy(*S)) { RespawnCar(false); Gi->SaveCareer(); } }, nullptr, !bOwn && Gi->Career.Money >= S->Price }); }
}
void ASaltPlayerController::UpgradePage(FSaltMenuPage& P)
{
	USaltGameInstance* Gi = GetGameInstance<USaltGameInstance>(); const dc::CarSpec* S = Gi->CurrentSpec(); if (!S) { return; } P.Title = TEXT("Upgrades"); P.Note = Credits(Gi->Career.Money);
	for (int32 I = 0; I < static_cast<int32>(dc::Part::Count); ++I) { const dc::Part K = static_cast<dc::Part>(I); const int Cost = Gi->Career.UpgradeCost(*S, K); P.Items.Add({ FString::Printf(TEXT("%s  %d/3"), UTF8_TO_TCHAR(dc::PartName(K)), Gi->Career.LevelOf(K)), Cost < 0 ? TEXT("Fully upgraded") : Credits(Cost), [this, Gi, S, K] { if (Gi->Career.BuyUpgrade(*S, K)) { RespawnCar(false); Gi->SaveCareer(); } }, nullptr, Cost >= 0 && Gi->Career.Money >= Cost }); }
}
void ASaltPlayerController::EventPage(FSaltMenuPage& P)
{
	USaltGameInstance* Gi = GetGameInstance<USaltGameInstance>(); ASaltEvents* E = Events(); P.Title = TEXT("Races and time trials"); if (!E) { return; }
	static const TCHAR* Medals[] = { TEXT("-"), TEXT("Bronze"), TEXT("Silver"), TEXT("Gold") };
	for (const dc::RaceDef& R : E->Races)
	{
		const auto It = Gi->Career.Races.find(R.Id); const bool bTrial = R.Kind == "timetrial"; FString Best = Credits(R.Reward);
		if (It != Gi->Career.Races.end() && It->second.BestTime > 0) { Best = FString::Printf(TEXT("%s  %.2f s"), bTrial ? Medals[It->second.Medal] : *FString::Printf(TEXT("Best P%d"), It->second.BestPlace), It->second.BestTime); }
		P.Items.Add({ FString::Printf(TEXT("%s  (%s)"), *Salt::ToStr(R.Name), bTrial ? TEXT("time trial") : R.Laps > 1 ? *FString::Printf(TEXT("%d laps"), R.Laps) : TEXT("race")), Best, [this, E, Id = R.Id] { CloseMenu(); E->StartRace(Id); } });
	}
}
void ASaltPlayerController::DeliveryPage(FSaltMenuPage& P)
{
	USaltGameInstance* Gi = GetGameInstance<USaltGameInstance>(); ASaltEvents* E = Events(); P.Title = TEXT("Deliveries"); P.Note = TEXT("Hard cornering and knocks damage fragile cargo."); if (!E) { return; }
	for (const dc::DeliveryDef& D : E->Deliveries) { const auto It = Gi->Career.Deliveries.find(D.Id); P.Items.Add({ FString::Printf(TEXT("%s  (%s)"), *Salt::ToStr(D.Name), *Salt::ToStr(D.Cargo)), FString::Printf(TEXT("%s%s"), *Credits(D.Pay), It != Gi->Career.Deliveries.end() ? TEXT("  done") : TEXT("")), [this, E, Id = D.Id] { CloseMenu(); E->StartDelivery(Id); } }); }
}
void ASaltPlayerController::SettingsPage(FSaltMenuPage& P)
{
	USaltUserSettings* S = USaltUserSettings::Get(); if (!S) { return; } P.Title = TEXT("Settings"); P.Note = TEXT("Rendering is always native resolution, capped at 60 fps.");
	const auto Save = [this, S] { S->ApplySettings(false); S->SaveSettings(); if (ASaltCarPawn* C = Car()) { for (int32 I = 0; I < 4; ++I) { C->Movement->SetABSEnabled(I, S->bAbs); C->Movement->SetTractionControlEnabled(I, S->bTraction); } C->Movement->SetUseAutomaticGears(!S->bManualGears); } };
	const auto Flag = [&P, Save](const TCHAR* Name, bool* V) { P.Items.Add({ Name, *V ? TEXT("On") : TEXT("Off"), nullptr, [V, Save](int32) { *V = !*V; Save(); } }); };
	P.Items.Add({ TEXT("Resolution"), S->Size == ESaltResolution::QuadHD ? TEXT("2560 x 1440") : TEXT("1920 x 1080"), nullptr, [S, Save](int32) { S->Size = S->Size == ESaltResolution::QuadHD ? ESaltResolution::FullHD : ESaltResolution::QuadHD; Save(); } });
	P.Items.Add({ TEXT("Quality"), S->Preset == ESaltPreset::Ultra ? TEXT("Ultra") : TEXT("High"), nullptr, [S, Save](int32) { S->Preset = S->Preset == ESaltPreset::Ultra ? ESaltPreset::High : ESaltPreset::Ultra; Save(); } });
	P.Items.Add({ TEXT("Window"), S->GetFullscreenMode() == EWindowMode::Windowed ? TEXT("Windowed") : TEXT("Full screen"), nullptr, [S, Save](int32) { S->SetFullscreenMode(S->GetFullscreenMode() == EWindowMode::Windowed ? EWindowMode::WindowedFullscreen : EWindowMode::Windowed); Save(); } });
	Flag(TEXT("Hardware ray tracing"), &S->bHardwareRayTracing); Flag(TEXT("Motion blur"), &S->bMotionBlur); Flag(TEXT("ABS"), &S->bAbs); Flag(TEXT("Traction control"), &S->bTraction); Flag(TEXT("Stability control"), &S->bStability); Flag(TEXT("Manual gears"), &S->bManualGears); Flag(TEXT("Speed in mph"), &S->bMph);
	P.Items.Add({ TEXT("Volume"), FString::Printf(TEXT("< %d%% >"), FMath::RoundToInt(S->Volume * 100)), nullptr, [S, Save](int32 D) { S->Volume = FMath::Clamp(S->Volume + D * 0.1f, 0.f, 1.f); Save(); } });
}
void ASaltPlayerController::WorldPage(FSaltMenuPage& P)
{
	USaltWorldSubsystem* W = USaltWorldSubsystem::Get(this); if (!W) { return; } static const TCHAR* Names[] = { TEXT("Clear"), TEXT("Cloudy"), TEXT("Overcast"), TEXT("Rain"), TEXT("Storm") }; P.Title = TEXT("Time and weather");
	P.Items.Add({ TEXT("Time"), FString::Printf(TEXT("< %02d:%02d >"), static_cast<int32>(W->Sky.Hour), static_cast<int32>(W->Sky.Hour * 60) % 60), nullptr, [W](int32 D) { W->Sky.Hour = FMath::Fmod(W->Sky.Hour + D * 0.5 + 24.0, 24.0); } });
	P.Items.Add({ TEXT("Weather"), FString::Printf(TEXT("< %s >"), Names[static_cast<int32>(W->Sky.Target)]), nullptr, [W](int32 D) { W->Sky.SetWeather(static_cast<dc::Weather>((static_cast<int32>(W->Sky.Target) + D + 5) % 5), true); } });
	P.Items.Add({ TEXT("Clock"), W->Sky.MinutesPerDay > 0 ? TEXT("Running") : TEXT("Stopped"), nullptr, [W](int32) { W->Sky.MinutesPerDay = W->Sky.MinutesPerDay > 0 ? 0 : 48; } });
	P.Items.Add({ TEXT("Changing weather"), W->Sky.bAutoWeather ? TEXT("On") : TEXT("Off"), nullptr, [W](int32) { W->Sky.bAutoWeather = !W->Sky.bAutoWeather; } });
}
void ASaltPlayerController::ControlsPage(FSaltMenuPage& P)
{
	P.Title = TEXT("Controls"); static const TCHAR* Rows[][2] = { { TEXT("Accelerate, brake"), TEXT("W S    RT LT") }, { TEXT("Steer"), TEXT("A D    left stick") }, { TEXT("Handbrake"), TEXT("Space    A") }, { TEXT("Shift up, down"), TEXT("E Q    RB LB") }, { TEXT("Camera"), TEXT("C    Y") }, { TEXT("Back to road"), TEXT("R    View") }, { TEXT("Photo mode"), TEXT("P    D-pad up") }, { TEXT("Replay, or take photo"), TEXT("V    D-pad down") }, { TEXT("Pause"), TEXT("Esc    Menu") } };
	for (const auto& R : Rows) { P.Items.Add({ R[0], R[1], [] {} }); }
}
