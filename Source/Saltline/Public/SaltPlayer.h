#pragma once
#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "SaltPlayer.generated.h"

class ACameraActor;
class ASaltCarPawn;
class ASaltEvents;
class SSaltScreen;
class UInputAction;
class UInputMappingContext;
struct FInputActionValue;

/** One row in a menu page. */
struct FSaltMenuItem
{
	FString Label, Value;
	TFunction<void()> Accept;
	TFunction<void(int32)> Adjust;          // left / right
	bool bEnabled = true;
};
struct FSaltMenuPage { FString Title, Note; TArray<FSaltMenuItem> Items; int32 Selected = 0; TFunction<void(FSaltMenuPage&)> Rebuild; };

UENUM() enum class ESaltScreen : uint8 { Driving, Menu, Photo, Replay };

UCLASS()
class SALTLINE_API ASaltPlayerController : public APlayerController
{
	GENERATED_BODY()
public:
	ASaltPlayerController();
	virtual void BeginPlay() override;
	virtual void SetupInputComponent() override;
	virtual void PlayerTick(float Dt) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	ASaltCarPawn* Car() const;
	ASaltEvents* Events() const;
	/** Rebuilds the player's car from the career: after buying, upgrading, repairing or loading. */
	void RespawnCar(bool bAtGarage);
	void ResetToRoad();

	// Menu, driven by keyboard, gamepad or mouse through the screen widget.
	void OpenMenu(TFunction<void(FSaltMenuPage&)> Build);
	void CloseMenu();
	void MenuBack();
	void MenuMove(int32 Dir);
	void MenuAccept();
	void MenuAdjust(int32 Dir);
	const FSaltMenuPage* Page() const { return Stack.Num() ? &Stack.Last() : nullptr; }
	void SelectRow(int32 I) { if (Stack.Num() && Stack.Last().Items.IsValidIndex(I)) { Stack.Last().Selected = I; } }

	ESaltScreen Screen = ESaltScreen::Driving;
	float PhotoFstop = 4.f, PhotoFocus = 800.f, PhotoFov = 45.f;
	float ReplayAt = 0;
	int32 ReplayCount() const { return Tape.Num(); }

private:
	struct FTapeFrame { FTransform Pose; float Time; };
	void Bind();
	void OnThrottle(const FInputActionValue& V); void OnBrake(const FInputActionValue& V); void OnSteer(const FInputActionValue& V); void OnLook(const FInputActionValue& V); void OnMove(const FInputActionValue& V);
	void OnHandbrake(const FInputActionValue& V);
	void OnPause(); void OnCamera(); void OnReset(); void OnUp(); void OnDown(); void OnPhoto(); void OnReplay();
	void OnNavUp() { MenuMove(-1); } void OnNavDown() { MenuMove(1); } void OnNavLeft() { MenuAdjust(-1); } void OnNavRight() { MenuAdjust(1); } void OnAccept() { MenuAccept(); }
	void EnterPhoto(bool bOn); void EnterReplay(bool bOn); void TickPhoto(float Dt); void TickReplay(float Dt);
	void Refresh();

	void MainPage(FSaltMenuPage& P); void PausePage(FSaltMenuPage& P); void GaragePage(FSaltMenuPage& P); void DealerPage(FSaltMenuPage& P); void UpgradePage(FSaltMenuPage& P);
	void EventPage(FSaltMenuPage& P); void DeliveryPage(FSaltMenuPage& P); void SettingsPage(FSaltMenuPage& P); void WorldPage(FSaltMenuPage& P); void ControlsPage(FSaltMenuPage& P);

	UPROPERTY(Transient) TObjectPtr<UInputMappingContext> DriveKeys;
	UPROPERTY(Transient) TObjectPtr<UInputMappingContext> MenuKeys;
	UPROPERTY(Transient) TMap<FName, TObjectPtr<UInputAction>> Actions;
	UPROPERTY(Transient) TObjectPtr<ACameraActor> FreeCam;
	TSharedPtr<SSaltScreen> ScreenWidget;
	TArray<FSaltMenuPage> Stack;
	TArray<FTapeFrame> Tape;
	FVector2D Look = FVector2D::ZeroVector, Move = FVector2D::ZeroVector;
	float Throttle = 0, Brake = 0, Steer = 0, TapeTimer = 0, SaveTimer = 0;
	bool bHand = false;
};

UCLASS()
class SALTLINE_API ASaltGameMode : public AGameModeBase
{
	GENERATED_BODY()
public:
	ASaltGameMode();
	virtual void StartPlay() override;
	virtual UClass* GetDefaultPawnClassForController_Implementation(AController* C) override { return nullptr; }
	/** Blueprint child of ASaltCarPawn that holds camera and assist tuning. */
	UPROPERTY(EditDefaultsOnly, Category = "Saltline") TSoftClassPtr<ASaltCarPawn> CarClass;
	UClass* ResolveCarClass() const;
};
