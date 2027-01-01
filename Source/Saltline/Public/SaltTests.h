#pragma once
#include "CoreMinimal.h"
#include "DcRace.h"
#include "GameFramework/Actor.h"
#include "SaltTests.generated.h"

class ASaltCarPawn;
class ASaltPlayerController;

/**
 * Runs the milestone pass tests inside the real game and exits:
 *   -SaltTest=Handling  M1  0-100, 100-0 and top speed of every car, against target, plus suggested calibration
 *   -SaltTest=Drive     M2  drives every road, counting hitches, falls and failures
 *   -SaltTest=Shots     M3  noon, sunset, night and rain screenshots with frame and GPU times
 *   -SaltTest=Traffic   M4  ten minutes of 50-car traffic, checked for red lights, overlaps and jams
 *   -SaltTest=Soak      M6  thirty minutes of autopilot through changing weather
 * Results go to Saved/SaltTests/<name>.json. Process exit code is 0 on pass, 1 on fail.
 */
UCLASS()
class SALTLINE_API ASaltTestDirector : public AActor
{
	GENERATED_BODY()
public:
	ASaltTestDirector();
	static bool IsRequested();
	virtual void BeginPlay() override;
	virtual void Tick(float Dt) override;

private:
	void Finish(bool bPass);
	void Require(bool bOk, const FString& What);
	void MeasureFrame(float Dt);
	void TickHandling(float Dt); void TickDrive(float Dt); void TickShots(float Dt); void TickTraffic(float Dt); void TickSoak(float Dt);
	bool NextRoad(); bool StartLoop();
	ASaltCarPawn* Car() const;

	UPROPERTY(Transient) TObjectPtr<ASaltCarPawn> TestCar;
	FString Name; dc::Json Report, Rows; int32 Step = 0, Index = 0, Fails = 0; float Timer = 0, Total = 0; bool bDone = false;
	double Zero100 = 0, Top = 0, BrakeFrom = 0; FVector BrakeAt = FVector::ZeroVector; bool bTrap = false;
	int64 Frames = 0; int32 Hitches = 0; double FrameSum = 0, GpuSum = 0, WorstMs = 0, WorstGpu = 0; int32 Falls = 0; std::vector<int> LastLane;
	int32 Reds = 0, Overlaps = 0; float MaxWait = 0; TArray<float> Still; double PathLength = 0;
};
