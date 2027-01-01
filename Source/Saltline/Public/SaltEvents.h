#pragma once
#include "CoreMinimal.h"
#include "DcCareer.h"
#include "GameFramework/Actor.h"
#include "SaltEvents.generated.h"

class ASaltCarPawn;
class ASaltTraffic;
class UStaticMeshComponent;

UENUM() enum class ESaltMode : uint8 { FreeRoam, Race, TimeTrial, Delivery };

/** Runs whichever event is active: spawns rivals, moves the gates, pays out. */
UCLASS()
class SALTLINE_API ASaltEvents : public AActor
{
	GENERATED_BODY()
public:
	ASaltEvents();
	virtual void BeginPlay() override;
	virtual void Tick(float Dt) override;

	bool StartRace(const std::string& Id);
	bool StartDelivery(const std::string& Id);
	void Cancel();
	void Restart();

	ESaltMode Mode = ESaltMode::FreeRoam;
	dc::RaceSession Race;
	dc::DeliveryRun Delivery;
	dc::RaceLine PlayerLine;               // racing line for the player's car: par time and map route
	std::vector<dc::RaceDef> Races;
	std::vector<dc::DeliveryDef> Deliveries;
	double Par = 0;
	/** GPS line for the minimap, refreshed as the player drives. */
	dc::Path Route;
	FString Banner, SubBanner;
	float BannerTime = 0;
	void Say(const FString& A, const FString& B = FString(), float Seconds = 4.f) { Banner = A; SubBanner = B; BannerTime = Seconds; }

private:
	ASaltCarPawn* Player() const;
	void ClearRivals();
	void ShowGate(int32 Slot, const FVector& At, float Yaw, bool bShow);
	void FinishRace();
	UPROPERTY(Transient) TArray<TObjectPtr<ASaltCarPawn>> Rivals;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Gates;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Marker;
	std::vector<dc::Rival> RivalView;
	std::vector<dc::Vec2> Positions;
	std::string LastId;
	float RouteTimer = 0;
	int32 LastCount = 0;
};
