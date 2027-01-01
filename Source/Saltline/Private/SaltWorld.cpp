#include "SaltWorld.h"
#include "Engine/World.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Materials/MaterialParameterCollection.h"
#include "SaltCore.h"

USaltWorldSubsystem* USaltWorldSubsystem::Get(const UObject* Context)
{
	const UWorld* W = Context ? Context->GetWorld() : nullptr;
	return W ? W->GetSubsystem<USaltWorldSubsystem>() : nullptr;
}

void USaltWorldSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	std::string Err;
	bReady = Salt::LoadDataJson(TEXT("world.json"), World) && Roads.Load(World, &Err) && Salt::LoadDataJson(TEXT("instances.json"), Instances);
	if (!bReady) { UE_LOG(LogSalt, Error, TEXT("Road data failed to load: %s"), *Salt::ToStr(Err)); }
	Mpc = Salt::Load<UMaterialParameterCollection>(TEXT("/Game/Materials/MPC_World.MPC_World"));
	UE_LOG(LogSalt, Log, TEXT("World ready: %d junctions, %d roads"), static_cast<int32>(Roads.Nodes.size()), static_cast<int32>(Roads.Edges.size()));
}

void USaltWorldSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	Sky.Step(DeltaTime);
	if (!Mpc) { return; }
	const auto Put = [this](const TCHAR* Name, double V) { UKismetMaterialLibrary::SetScalarParameterValue(this, Mpc, FName(Name), static_cast<float>(V)); };
	Put(TEXT("Wetness"), Sky.Wetness); Put(TEXT("Puddles"), Sky.Puddles); Put(TEXT("Rain"), Sky.Now.Rain); Put(TEXT("Night"), Sky.Sun().LampLevel); Put(TEXT("Wind"), Sky.Now.Wind);
}
