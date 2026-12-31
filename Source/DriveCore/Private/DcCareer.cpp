#include "DcCareer.h"
#include <cstdio>

namespace dc
{
static int* LevelRef(Upgrades& U, Part P)
{
	switch (P) { case Part::Engine: return &U.Engine; case Part::Gearbox: return &U.Gearbox; case Part::Tyres: return &U.Tyres; case Part::Brakes: return &U.Brakes; case Part::Weight: return &U.Weight; case Part::Aero: return &U.Aero; default: return nullptr; }
}
const char* PartName(Part P) { static const char* N[] = {"Engine", "Gearbox", "Tyres", "Brakes", "Weight", "Aero"}; return P < Part::Count ? N[static_cast<int>(P)] : ""; }

void Career::NewGame() { *this = Career(); Money = 12000; OwnedCar C; C.Id = "kestane_vanta"; Cars.push_back(C); }
bool Career::Owns(const std::string& Id) const { for (const OwnedCar& C : Cars) { if (C.Id == Id) { return true; } } return false; }
bool Career::Buy(const CarSpec& S) { if (S.Id.empty() || Owns(S.Id) || Money < S.Price) { return false; } Money -= S.Price; OwnedCar C; C.Id = S.Id; Cars.push_back(C); CurrentCar = static_cast<int>(Cars.size()) - 1; return true; }
bool Career::Sell(int I, const CarSpec& S)
{
	if (Cars.size() < 2 || I < 0 || I >= static_cast<int>(Cars.size()) || Cars[static_cast<size_t>(I)].Id != S.Id) { return false; }
	Money += S.Price * 6 / 10; Cars.erase(Cars.begin() + I); if (CurrentCar > I || CurrentCar >= static_cast<int>(Cars.size())) { --CurrentCar; } CurrentCar = std::max(0, CurrentCar); return true;
}
bool Career::Select(int I) { if (I < 0 || I >= static_cast<int>(Cars.size())) { return false; } CurrentCar = I; return true; }
int Career::LevelOf(Part P) const { Upgrades U = Current().Up; const int* L = LevelRef(U, P); return L ? *L : 0; }
int Career::UpgradeCost(const CarSpec& S, Part P) const
{
	const int L = LevelOf(P); if (P >= Part::Count || L >= 3) { return -1; }
	static const double Share[] = {0.11, 0.05, 0.05, 0.04, 0.07, 0.05}; const double Base = std::max(S.Price, 22000) * Share[static_cast<int>(P)];
	return static_cast<int>(std::lround(Base * (1.0 + 0.8 * L) / 50.0)) * 50;
}
bool Career::BuyUpgrade(const CarSpec& S, Part P) { const int C = UpgradeCost(S, P); if (C < 0 || Money < C || Current().Id != S.Id) { return false; } Money -= C; ++*LevelRef(Current().Up, P); return true; }
int Career::RepairCost(const CarSpec& S) const { const Damage& D = Current().Dmg; return static_cast<int>(std::lround(std::max(S.Price, 15000) * (0.05 * D.Engine + 0.025 * D.Suspension + 0.03 * D.Body))); }
bool Career::Repair(const CarSpec& S) { const int C = RepairCost(S); if (Money < C) { return false; } Money -= C; Current().Dmg = Damage(); return true; }

int Career::FinishRace(const RaceDef& R, int Place, double Time, int MedalWon)
{
	RaceRecord& Rec = Races[R.Id]; double Share = 0;
	if (R.Kind == "timetrial") { static const double M[] = {0.05, 0.4, 0.7, 1.0}; Share = MedalWon > Rec.Medal ? M[Clamp(MedalWon, 0, 3) > 0 ? MedalWon : 0] : 0.05; }
	else { static const double M[] = {1.0, 0.6, 0.4, 0.2, 0.12}; Share = Place >= 1 && Place <= 5 ? M[Place - 1] : 0.05; if (Rec.Runs > 0) { Share *= 0.7; } }
	++Rec.Runs; if (Time > 0 && (Rec.BestTime < 0 || Time < Rec.BestTime)) { Rec.BestTime = Time; } if (Place > 0 && (Rec.BestPlace == 0 || Place < Rec.BestPlace)) { Rec.BestPlace = Place; } Rec.Medal = std::max(Rec.Medal, MedalWon);
	const int Pay = static_cast<int>(R.Reward * Share); Money += Pay; Xp += 50 + Pay / 20; return Pay;
}
int Career::FinishDelivery(const std::string& Id, int Pay) { ++Deliveries[Id]; Money += Pay; Xp += 30 + Pay / 20; return Pay; }

static uint32_t Checksum(const std::string& S) { uint32_t H = 2166136261u; for (const char C : S) { H = (H ^ static_cast<unsigned char>(C)) * 16777619u; } return H; }

std::string Career::Save() const
{
	Json J = Json::MakeObject(); J.Set("version", SaveVersion).Set("money", static_cast<double>(Money)).Set("xp", Xp).Set("current", CurrentCar).Set("time", TimeOfDay).Set("played", PlaySeconds);
	if (bHasLastPos) { J.Set("pos", Json::MakeArray().Push(LastPos.X).Push(LastPos.Y).Push(LastPos.Z).Push(LastYaw)); }
	Json Cs = Json::MakeArray();
	for (const OwnedCar& C : Cars)
	{
		Json O = Json::MakeObject(); O.Set("id", C.Id).Set("paint", C.Paint).Set("odo", C.Odometer);
		O.Set("up", Json::MakeArray().Push(C.Up.Engine).Push(C.Up.Gearbox).Push(C.Up.Tyres).Push(C.Up.Brakes).Push(C.Up.Weight).Push(C.Up.Aero)); O.Set("dmg", Json::MakeArray().Push(C.Dmg.Engine).Push(C.Dmg.Suspension).Push(C.Dmg.Body)); Cs.Push(O);
	}
	J.Set("cars", Cs); Json Rs = Json::MakeObject(); for (const auto& R : Races) { Rs.Set(R.first, Json::MakeArray().Push(R.second.BestTime).Push(R.second.BestPlace).Push(R.second.Medal).Push(R.second.Runs)); } J.Set("races", Rs);
	Json Ds = Json::MakeObject(); for (const auto& D : Deliveries) { Ds.Set(D.first, D.second); } J.Set("deliveries", Ds);
	const std::string Body = J.Dump(); char H[32]; std::snprintf(H, sizeof(H), "SALT1 %08x\n", Checksum(Body)); return H + Body;
}

bool Career::Load(const std::string& T, std::string* Error)
{
	const auto Fail = [&](const char* M) { if (Error) { *Error = M; } return false; };
	if (T.size() < 16 || T.compare(0, 6, "SALT1 ") != 0 || T[14] != '\n') { return Fail("not a save file"); }
	const std::string Body = T.substr(15); char H[16]; std::snprintf(H, sizeof(H), "%08x", Checksum(Body)); if (T.compare(6, 8, H) != 0) { return Fail("save file is damaged"); }
	Json J; if (!Json::Parse(Body, J, Error)) { return false; }
	const int V = J["version"].AsInt(); if (V < 1 || V > SaveVersion) { return Fail("save is from a newer version of the game"); }
	Career N; N.Money = static_cast<int64_t>(Clamp(J["money"].AsNum(), 0, 1e12)); N.Xp = std::max(0, J["xp"].AsInt()); N.TimeOfDay = Clamp(J["time"].AsNum(10), 0, 24); N.PlaySeconds = J["played"].AsNum();
	const Json& P = J["pos"]; if (P.Size() == 4) { N.LastPos = {P[size_t(0)].AsNum(), P[1].AsNum(), P[2].AsNum()}; N.LastYaw = P[3].AsNum(); N.bHasLastPos = true; }
	for (size_t I = 0; I < J["cars"].Size(); ++I)
	{
		const Json& O = J["cars"][I]; OwnedCar C; C.Id = O["id"].AsStr(); if (C.Id.empty() || N.Owns(C.Id)) { continue; }
		C.Paint = O["paint"].AsInt(); C.Odometer = O["odo"].AsNum(); const Json& U = O["up"]; const auto L = [&](size_t K) { return static_cast<int>(Clamp(U[K].AsInt(), 0, 3)); };
		C.Up.Engine = L(0); C.Up.Gearbox = L(1); C.Up.Tyres = L(2); C.Up.Brakes = L(3); C.Up.Weight = L(4); C.Up.Aero = V >= 2 ? L(5) : 0;
		const Json& D = O["dmg"]; C.Dmg.Engine = Clamp(D[size_t(0)].AsNum(), 0, 1); C.Dmg.Suspension = Clamp(D[1].AsNum(), 0, 1); C.Dmg.Body = Clamp(D[2].AsNum(), 0, 1); N.Cars.push_back(C);
	}
	if (N.Cars.empty()) { return Fail("save has no cars"); }
	N.CurrentCar = static_cast<int>(Clamp(J["current"].AsInt(), 0, static_cast<double>(N.Cars.size()) - 1));
	for (const auto& KV : J["races"].Items()) { RaceRecord R; R.BestTime = KV.second[size_t(0)].AsNum(-1); R.BestPlace = KV.second[1].AsInt(); R.Medal = static_cast<int>(Clamp(KV.second[2].AsInt(), 0, 3)); R.Runs = KV.second[3].AsInt(); N.Races[KV.first] = R; }
	for (const auto& KV : J["deliveries"].Items()) { N.Deliveries[KV.first] = KV.second.AsInt(); }
	*this = N; return true;
}

std::vector<DeliveryDef> LoadDeliveries(const Json& W)
{
	std::vector<DeliveryDef> Out; const Json& M = W["missions"];
	for (size_t I = 0; I < M.Size(); ++I) { DeliveryDef D; D.Id = M[I]["id"].AsStr(); D.Name = M[I]["name"].AsStr(); D.Cargo = M[I]["cargo"].AsStr(); D.From = M[I]["from"].AsInt(-1); D.To = M[I]["to"].AsInt(-1); D.Pay = M[I]["pay"].AsInt(); D.TimeLimit = M[I]["timeLimit"].AsNum(120); D.Fragility = M[I]["fragility"].AsNum(.2); Out.push_back(D); }
	return Out;
}
void DeliveryRun::Start(const DeliveryDef& D, const Vec3& A, const Vec3& B) { *this = DeliveryRun(); Def = D; Pickup = A; Drop = B; State = DeliveryState::GoToPickup; TimeLeft = D.TimeLimit; }
void DeliveryRun::Update(double Dt, const Vec2& Pos, double Speed, double G, double Impact)
{
	const bool bAt = (Pos - Goal().XY()).Len() < 14.0 && Speed < 1.5;
	const auto Dwell = [&](DeliveryState Next) { Hold = bAt ? Hold + Dt : 0.0; if (Hold >= 1.5) { Hold = 0; State = Next; } };
	switch (State)
	{
	case DeliveryState::GoToPickup: if (bAt) { State = DeliveryState::Loading; Hold = 0; } break;
	case DeliveryState::Loading: if (!bAt) { State = DeliveryState::GoToPickup; } else { Dwell(DeliveryState::Driving); } break;
	case DeliveryState::Driving:
	case DeliveryState::Unloading:
		TimeLeft -= Dt; CargoHealth -= Def.Fragility * (std::max(0.0, G - 0.75) * 0.22 * Dt + Impact * 1.4);
		if (CargoHealth <= 0) { CargoHealth = 0; State = DeliveryState::Failed; FailReason = "The cargo is ruined"; }
		else if (TimeLeft <= 0) { TimeLeft = 0; State = DeliveryState::Failed; FailReason = "Out of time"; }
		else if (State == DeliveryState::Driving) { if (bAt) { State = DeliveryState::Unloading; Hold = 0; } }
		else if (!bAt) { State = DeliveryState::Driving; }
		else { Dwell(DeliveryState::Done); }
		break;
	default: break;
	}
}
int DeliveryRun::Payout() const { return State == DeliveryState::Done ? static_cast<int>(Def.Pay * (0.4 + 0.6 * CargoHealth) * (1.0 + 0.4 * Clamp(TimeLeft / std::max(Def.TimeLimit, 1.0), 0.0, 1.0))) : 0; }
}
