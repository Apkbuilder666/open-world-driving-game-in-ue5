// Player profile, garage, upgrades, delivery missions and the save format.
#pragma once
#include "DcRace.h"

namespace dc
{
struct OwnedCar { std::string Id; Upgrades Up; Damage Dmg; int Paint = 0; double Odometer = 0; };
struct RaceRecord { double BestTime = -1; int BestPlace = 0, Medal = 0, Runs = 0; };

enum class Part : uint8_t { Engine, Gearbox, Tyres, Brakes, Weight, Aero, Count };
DRIVECORE_API const char* PartName(Part P);

class DRIVECORE_API Career
{
public:
	static constexpr int SaveVersion = 2;
	void NewGame();
	bool Owns(const std::string& Id) const;
	OwnedCar& Current() { return Cars[static_cast<size_t>(CurrentCar)]; }
	const OwnedCar& Current() const { return Cars[static_cast<size_t>(CurrentCar)]; }
	bool Buy(const CarSpec& Spec);
	bool Sell(int Index, const CarSpec& Spec);
	bool Select(int Index);
	int LevelOf(Part P) const;
	int UpgradeCost(const CarSpec& Spec, Part P) const;     // -1 when already at the top level
	bool BuyUpgrade(const CarSpec& Spec, Part P);
	int RepairCost(const CarSpec& Spec) const;
	bool Repair(const CarSpec& Spec);
	/** Records a result and returns the money earned. */
	int FinishRace(const RaceDef& R, int Place, double Time, int MedalWon);
	int FinishDelivery(const std::string& Id, int Pay);
	int Level() const { return 1 + static_cast<int>(std::sqrt(Xp / 400.0)); }

	std::string Save() const;
	/** Rejects corrupt or tampered text and leaves the profile untouched. Migrates version 1. */
	bool Load(const std::string& Text, std::string* Error);

	int64_t Money = 0; int Xp = 0, CurrentCar = 0;
	double TimeOfDay = 10.0; Vec3 LastPos; double LastYaw = 0; bool bHasLastPos = false; double PlaySeconds = 0;
	std::vector<OwnedCar> Cars;
	std::map<std::string, RaceRecord> Races;
	std::map<std::string, int> Deliveries;
};

struct DeliveryDef { std::string Id, Name, Cargo; int From = 0, To = 0, Pay = 0; double TimeLimit = 120, Fragility = 0.2; };
DRIVECORE_API std::vector<DeliveryDef> LoadDeliveries(const Json& World);

enum class DeliveryState : uint8_t { Idle, GoToPickup, Loading, Driving, Unloading, Done, Failed };
class DRIVECORE_API DeliveryRun
{
public:
	void Start(const DeliveryDef& D, const Vec3& PickupPos, const Vec3& DropPos);
	void Update(double Dt, const Vec2& Pos, double Speed, double AccelG, double ImpactSeverity);
	void Cancel() { State = DeliveryState::Idle; }
	Vec3 Goal() const { return State == DeliveryState::GoToPickup || State == DeliveryState::Loading ? Pickup : Drop; }
	int Payout() const;
	DeliveryDef Def; DeliveryState State = DeliveryState::Idle; Vec3 Pickup, Drop;
	double TimeLeft = 0, CargoHealth = 1, Hold = 0; const char* FailReason = "";
};
}
