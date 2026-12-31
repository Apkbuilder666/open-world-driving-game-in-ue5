#include "SaltEvents.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "SaltAssets.h"
#include "SaltCarPawn.h"
#include "SaltCore.h"
#include "SaltGameInstance.h"
#include "SaltTraffic.h"
#include "SaltWorld.h"

ASaltEvents::ASaltEvents()
{
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	for (int32 I = 0; I < 2; ++I)
	{
		UStaticMeshComponent* G = CreateDefaultSubobject<UStaticMeshComponent>(FName(*FString::Printf(TEXT("Gate%d"), I)));
		G->SetupAttachment(GetRootComponent()); G->SetCollisionEnabled(ECollisionEnabled::NoCollision); G->SetVisibility(false); Gates.Add(G);
	}
	Marker = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Marker"));
	Marker->SetupAttachment(GetRootComponent()); Marker->SetCollisionEnabled(ECollisionEnabled::NoCollision); Marker->SetVisibility(false); Marker->SetCastShadow(false);
}

void ASaltEvents::BeginPlay()
{
	Super::BeginPlay();
	if (const USaltWorldSubsystem* W = USaltWorldSubsystem::Get(this)) { Races = dc::LoadRaces(W->World); Deliveries = dc::LoadDeliveries(W->World); }
	for (UStaticMeshComponent* G : Gates) { G->SetStaticMesh(Salt::Load<UStaticMesh>(TEXT("/Game/Props/SM_gate.SM_gate"))); }
	Marker->SetStaticMesh(Salt::Load<UStaticMesh>(TEXT("/Game/Props/SM_arrow.SM_arrow")));
}

ASaltCarPawn* ASaltEvents::Player() const { return Cast<ASaltCarPawn>(UGameplayStatics::GetPlayerPawn(this, 0)); }
void ASaltEvents::ClearRivals() { for (ASaltCarPawn* R : Rivals) { if (IsValid(R)) { R->Destroy(); } } Rivals.Reset(); }
void ASaltEvents::ShowGate(int32 S, const FVector& At, float Yaw, bool b) { Gates[S]->SetVisibility(b); if (b) { Gates[S]->SetWorldLocationAndRotation(At, FRotator(0, Yaw, 0)); } }

void ASaltEvents::Cancel()
{
	ClearRivals(); Mode = ESaltMode::FreeRoam; Delivery.Cancel(); Race = dc::RaceSession(); Route = dc::Path();
	ShowGate(0, FVector::ZeroVector, 0, false); ShowGate(1, FVector::ZeroVector, 0, false); Marker->SetVisibility(false);
	if (ASaltCarPawn* P = Player()) { P->SetFrozen(false); }
}
void ASaltEvents::Restart() { const std::string Id = LastId; const ESaltMode M = Mode; if (M == ESaltMode::Delivery) { StartDelivery(Id); } else if (M != ESaltMode::FreeRoam) { StartRace(Id); } }

bool ASaltEvents::StartRace(const std::string& Id)
{
	Cancel();
	const USaltWorldSubsystem* W = USaltWorldSubsystem::Get(this); USaltGameInstance* Gi = GetGameInstance<USaltGameInstance>(); ASaltCarPawn* Me = Player();
	const auto It = std::find_if(Races.begin(), Races.end(), [&](const dc::RaceDef& R) { return R.Id == Id; });
	if (!W || !Gi || !Me || It == Races.end()) { return false; }
	dc::RaceDef Def = *It; float Skill = 0.88f;
	if (const USaltMissionAsset* A = Gi->FindMission(Id)) { Skill = A->RivalSkill; if (A->RewardOverride > 0) { Def.Reward = A->RewardOverride; } }
	dc::Path P;
	if (!W->Roads.MakePath(Def.Nodes, Def.IsLoop(), P)) { return false; }
	const int32 Total = 1 + Def.Rivals;
	if (!Race.Start(Def, P, Total, Total - 1, 3.0)) { return false; }
	PlayerLine.Build(W->Roads, P, Me->GetSpec(), W->Sky.Wetness); Par = PlayerLine.ParTime() * (Def.IsLoop() ? Def.Laps : 1);

	// Rivals: cars close to the player's in price, never the same car twice in a row.
	const TArray<TObjectPtr<USaltCarAsset>>& Cars = Gi->GetCars(); const int32 Mine = Cars.IndexOfByPredicate([&](const USaltCarAsset* C) { return C->Spec.Id == Me->GetSpec().Id; });
	for (int32 I = 0; I < Def.Rivals; ++I)
	{
		USaltCarAsset* A = Cars[FMath::Clamp(Mine + (I % 3) - 1, 0, Cars.Num() - 1)];
		FActorSpawnParameters Sp; Sp.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ASaltCarPawn* R = GetWorld()->SpawnActor<ASaltCarPawn>(ASaltCarPawn::StaticClass(), FTransform(FVector(0, 0, 50000.0 + I * 1000.0)), Sp);
		if (!R || !R->Setup(A, dc::Upgrades(), dc::Damage(), I * 5 + 1, false)) { continue; }
		TSharedPtr<dc::RaceLine> L = MakeShared<dc::RaceLine>(); L->Build(W->Roads, P, R->GetSpec(), W->Sky.Wetness);
		dc::Vec2 D; const dc::Vec3 G = Race.GridSlot(I, D);
		R->PlaceAt(Salt::ToUE(G), FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X))); R->SetAutopilot(L, Skill - 0.012f * I, Race.StartLine - 10.f); R->SetFrozen(true); R->Traffic = &RivalView; Rivals.Add(R);
	}
	dc::Vec2 D; const dc::Vec3 G = Race.GridSlot(Total - 1, D);
	Me->PlaceAt(Salt::ToUE(G), FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X))); Me->SetFrozen(true);
	Mode = Def.Kind == "timetrial" ? ESaltMode::TimeTrial : ESaltMode::Race; LastId = Id; Route = P; LastCount = 4;
	Say(Salt::ToStr(Def.Name), Mode == ESaltMode::TimeTrial ? FString::Printf(TEXT("Gold %.1f s"), Par * 1.12) : FString::Printf(TEXT("%d lap%s, %d rivals"), Def.Laps, Def.Laps > 1 ? TEXT("s") : TEXT(""), Def.Rivals));
	return true;
}

bool ASaltEvents::StartDelivery(const std::string& Id)
{
	Cancel();
	const USaltWorldSubsystem* W = USaltWorldSubsystem::Get(this);
	const auto It = std::find_if(Deliveries.begin(), Deliveries.end(), [&](const dc::DeliveryDef& D) { return D.Id == Id; });
	if (!W || It == Deliveries.end()) { return false; }
	// Stops sit at the kerb a little way from the junction, not in the middle of it.
	const auto Stop = [&](int N) { const dc::RoadNode& Node = W->Roads.Nodes[static_cast<size_t>(N)]; const int Arm = Node.Arms[0]; const dc::RoadEdge& E = W->Roads.Edges[static_cast<size_t>(Arm / 2)]; const double Want = 34.0; dc::Vec3 Best = Node.P; double Err = 1e9; for (size_t K = 1; K < E.Pts.size(); ++K) { const double S = Arm % 2 ? E.Length() - E.Pts[K].S : E.Pts[K].S; if (std::fabs(S - Want) < Err) { Err = std::fabs(S - Want); const dc::Vec2 T = (E.Pts[K].P.XY() - E.Pts[K - 1].P.XY()).Norm().Right(); const double O = (Arm % 2 ? 1 : -1) * (E.HalfWidth() - 1.8); Best = { E.Pts[K].P.X + T.X * O, E.Pts[K].P.Y + T.Y * O, E.Pts[K].P.Z }; } } return Best; };
	Delivery.Start(*It, Stop(It->From), Stop(It->To)); Mode = ESaltMode::Delivery; LastId = Id; RouteTimer = 0;
	Say(Salt::ToStr(It->Name), FString::Printf(TEXT("Pick up: %s"), *Salt::ToStr(It->Cargo)));
	return true;
}

void ASaltEvents::FinishRace()
{
	USaltGameInstance* Gi = GetGameInstance<USaltGameInstance>(); const dc::Racer& R = Race.Racers[static_cast<size_t>(Race.Player)];
	const bool bTrial = Mode == ESaltMode::TimeTrial; const int Place = Race.Position(Race.Player), M = bTrial ? dc::Medal(R.FinishTime, Par) : 0;
	const int Pay = Gi->Career.FinishRace(Race.Def, Place, R.FinishTime, M); Gi->SaveCareer();
	static const TCHAR* Medals[] = { TEXT("No medal"), TEXT("Bronze"), TEXT("Silver"), TEXT("Gold") };
	const FString T = FString::Printf(TEXT("%d:%05.2f"), static_cast<int32>(R.FinishTime) / 60, FMath::Fmod(R.FinishTime, 60.0));
	const FString Head = bTrial ? FString(Medals[M]) : FString::Printf(TEXT("Finished %d of %d"), Place, static_cast<int32>(Race.Racers.size()));
	Cancel(); Say(Head, FString::Printf(TEXT("%s   +%d cr"), *T, Pay), 7.f);
}

void ASaltEvents::Tick(float Dt)
{
	Super::Tick(Dt);
	BannerTime = FMath::Max(0.f, BannerTime - Dt);
	ASaltCarPawn* Me = Player(); const USaltWorldSubsystem* W = USaltWorldSubsystem::Get(this); USaltGameInstance* Gi = GetGameInstance<USaltGameInstance>();
	if (!Me || !W || !Gi) { return; }
	const double Impact = Me->TakeImpact();
	RivalView.clear(); TArray<AActor*> Found; UGameplayStatics::GetAllActorsOfClass(this, ASaltTraffic::StaticClass(), Found);
	const auto AsRival = [](const ASaltCarPawn* C) { const FVector V = C->GetVelocity(); return dc::Rival{ Salt::ToCore2(C->GetActorLocation()), dc::Vec2(V.X * 0.01, V.Y * 0.01) }; };
	RivalView.push_back(AsRival(Me)); for (const ASaltCarPawn* R : Rivals) { RivalView.push_back(AsRival(R)); }
	if (Found.Num())
	{   // Traffic brakes for the player and rivals; rivals steer round traffic.
		ASaltTraffic* T = CastChecked<ASaltTraffic>(Found[0]); T->Obstacles.clear();
		for (const dc::Rival& R : RivalView) { dc::Obstacle O; O.P = R.P; O.V = R.V; O.Radius = 1.6; T->Obstacles.push_back(O); }
		if (Rivals.Num()) { const std::vector<dc::Rival>& N = T->NearbyAsRivals(); RivalView.insert(RivalView.end(), N.begin(), N.end()); }
	}

	if (Mode == ESaltMode::Race || Mode == ESaltMode::TimeTrial)
	{
		Positions.assign(Race.Racers.size(), dc::Vec2());
		for (int32 I = 0; I < Rivals.Num(); ++I) { Positions[static_cast<size_t>(I)] = Salt::ToCore2(Rivals[I]->GetActorLocation()); }
		Positions[static_cast<size_t>(Race.Player)] = Salt::ToCore2(Me->GetActorLocation());
		const bool bWas = Race.Phase == dc::RacePhase::Countdown; Race.Update(Dt, Positions);
		if (bWas)
		{
			const int32 N = FMath::CeilToInt(Race.Countdown); if (N != LastCount && N > 0) { LastCount = N; Say(FString::FromInt(N), FString(), 1.f); }
			if (Race.Phase != dc::RacePhase::Countdown) { Me->SetFrozen(false); for (ASaltCarPawn* R : Rivals) { R->SetFrozen(false); } Say(TEXT("Go"), FString(), 1.2f); }
		}
		const dc::Racer& R = Race.Racers[static_cast<size_t>(Race.Player)];
		if (R.WrongWay > 1.5) { Say(TEXT("Wrong way"), FString(), 0.3f); }
		for (int32 S = 0; S < 2; ++S)
		{
			const int I = R.NextGate + S; const bool bShow = Race.Route.bLoop || I < Race.GateCount();
			dc::Vec2 D; const dc::Vec3 P = Race.GatePos(I, &D); ShowGate(S, Salt::ToUE(P), FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X)), bShow);
		}
		if (Race.Phase == dc::RacePhase::Finished) { FinishRace(); }
	}
	else if (Mode == ESaltMode::Delivery)
	{
		const dc::DeliveryState Was = Delivery.State; Delivery.Update(Dt, Salt::ToCore2(Me->GetActorLocation()), FMath::Abs(Me->SpeedMs()), Me->AccelG(), Impact);
		const FVector Goal = Salt::ToUE(Delivery.Goal()); const float Bob = FMath::Sin(GetWorld()->GetTimeSeconds() * 2.4f) * 30.f;
		Marker->SetVisibility(true); Marker->SetWorldLocationAndRotation(Goal + FVector(0, 0, 420.f + Bob), FRotator(-90, GetWorld()->GetTimeSeconds() * 60.f, 0)); Marker->SetWorldScale3D(FVector(1.6));
		RouteTimer -= Dt; if (RouteTimer <= 0 || Was != Delivery.State) { RouteTimer = 1.f; const bool bPick = Delivery.State == dc::DeliveryState::GoToPickup || Delivery.State == dc::DeliveryState::Loading; Route = W->Roads.Guide(Salt::ToCore2(Me->GetActorLocation()), bPick ? Delivery.Def.From : Delivery.Def.To); }
		if (Was != Delivery.State && Delivery.State == dc::DeliveryState::Driving && Was == dc::DeliveryState::Loading) { Say(TEXT("Loaded"), TEXT("Deliver it in one piece")); }
		if (Delivery.State == dc::DeliveryState::Done) { const int Pay = Gi->Career.FinishDelivery(Delivery.Def.Id, Delivery.Payout()); Gi->SaveCareer(); const int32 Pc = FMath::RoundToInt(Delivery.CargoHealth * 100); Cancel(); Say(TEXT("Delivered"), FString::Printf(TEXT("Cargo %d%%   +%d cr"), Pc, Pay), 6.f); }
		else if (Delivery.State == dc::DeliveryState::Failed) { const FString Why = UTF8_TO_TCHAR(Delivery.FailReason); Cancel(); Say(TEXT("Delivery failed"), Why, 6.f); }
	}
}
