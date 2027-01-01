// Milestone 5 gate (logic): race rules, rivals, deliveries, garage economy, saves, weather, audio.
#include "DcAudio.h"
#include "DcCareer.h"
#include "DcSky.h"
#include "Test.h"
using namespace dc;
static CarSpec LoadCar(const char* Id) { Json J; CarSpec S; Json::Parse(ReadAll(std::string("Content/Data/Cars/") + Id + ".json"), J); CHECK(CarSpec::FromJson(J, S, nullptr), "car"); return S; }

int main()
{
	Json W; RoadNetwork Net; std::string Err; Json::Parse(ReadAll("Content/Data/world.json"), W); CHECK(Net.Load(W, &Err), "%s", Err.c_str()); const std::vector<RaceDef> Races = LoadRaces(W);
	{   // A whole race with eight physics cars on the grid.
		const RaceDef& D = Races[0]; Path P; Net.MakePath(D.Nodes, true, P); RaceSession S; const int N = 8; CHECK(S.Start(D, P, N, N - 1), "start");
		std::vector<CarSpec> Specs; const char* Ids[] = {"kestane_vanta", "orlo_skirr", "kestane_lido"}; for (const char* I : Ids) { Specs.push_back(LoadCar(I)); }
		std::vector<Vehicle> Cars; std::vector<RacerBrain> Br(static_cast<size_t>(N)); std::vector<RaceLine> Lines(3); for (size_t I = 0; I < 3; ++I) { Lines[I].Build(Net, P, Specs[I], 0); }
		for (int I = 0; I < N; ++I) { Cars.emplace_back(Specs[static_cast<size_t>(I % 3)]); Vec2 Dir; const Vec3 G = S.GridSlot(I, Dir); Cars.back().Pos = G.XY(); Cars.back().Yaw = std::atan2(Dir.Y, Dir.X); Br[static_cast<size_t>(I)].Skill = 0.80 + 0.02 * I; Br[static_cast<size_t>(I)].Progress = -10; }
		const double Dt = 1 / 60.0; double T = 0, Early = 0; int Touch = 0; std::vector<Vec2> Pos(static_cast<size_t>(N));
		for (; T < 900 && S.Phase != RacePhase::Finished; T += Dt)
		{
			std::vector<Rival> All; for (const Vehicle& V : Cars) { All.push_back({V.Pos, Vec2(std::cos(V.Yaw), std::sin(V.Yaw)) * V.ForwardSpeed()}); }
			for (int I = 0; I < N; ++I) { const size_t K = static_cast<size_t>(I); Vehicle& V = Cars[K]; std::vector<Rival> O = All; O.erase(O.begin() + I); DriverInput In; if (S.Phase == RacePhase::Running) { In = Br[K].Drive(Lines[K % 3], V.Spec, V.Pos, V.Yaw, V.ForwardSpeed(), Dt, &O); } else { In.Brake = 1; } V.Step(Dt, In); Pos[K] = V.Pos; for (const Rival& R : O) { Touch += (R.P - V.Pos).Len() < 1.6; } }
			if (S.Phase == RacePhase::Countdown) { Early = T; } S.Update(Dt, Pos);
		}
		const Racer& Me = S.Racers[static_cast<size_t>(N - 1)]; std::printf("race: finished %.1f s, place %d of %d, best lap %.1f s, laps %d, centre-overlap samples %d\n", Me.FinishTime, S.Position(N - 1), N, Me.BestLap, Me.Lap, Touch);
		CHECK(S.Phase == RacePhase::Finished && Me.Lap == D.Laps, "race did not finish"); CHECK(std::fabs(Early - 3.0) < 0.1, "countdown %.2f", Early); CHECK(Me.BestLap > 0 && Me.BestLap * D.Laps <= Me.FinishTime + 0.01, "lap times inconsistent");
		int Sum = 0; for (const int I : S.Order()) { Sum += S.Position(I); } CHECK(Sum == N * (N + 1) / 2, "positions not unique");
	}
	{   // Cutting the course must not count.
		const RaceDef& D = Races[0]; Path P; Net.MakePath(D.Nodes, true, P); RaceSession S; S.Start(D, P, 1, 0, 0.0); const Vec2 Start = P.At(-8).XY();
		for (int I = 0; I < 400; ++I) { const double A = I / 400.0 * 2 * Pi; S.Update(0.05, {Start + Vec2(std::cos(A) - 1, std::sin(A)) * 12.0}); } CHECK(S.Racers[0].Lap == 0, "circling the start line scored a lap");
		RaceSession B; B.Start(D, P, 1, 0, 0.0); for (int I = 0; I < 200; ++I) { B.Update(0.05, {P.At(-8 - I * 0.5).XY()}); } CHECK(B.Racers[0].Lap == 0 && B.Racers[0].WrongWay > 2, "driving backwards not detected");
		RaceSession G; G.Start(D, P, 1, 0, 0.0); double Dist = -8; while (Dist < P.Length() * D.Laps + 5) { Dist += 1.0; G.Update(1 / 30.0, {P.At(Dist).XY()}); } CHECK(G.Phase == RacePhase::Finished && G.Racers[0].Lap == 3, "clean run did not finish, lap %d gate %d", G.Racers[0].Lap, G.Racers[0].NextGate);
		CHECK(std::fabs(G.Racers[0].BestLap - P.Length() / 30.0) < 0.6, "lap time %.2f vs %.2f", G.Racers[0].BestLap, P.Length() / 30.0);
	}
	const CarSpec Vanta = LoadCar("kestane_vanta"), Pip = LoadCar("orlo_pip"), Strix = LoadCar("solenne_strix");
	{   // Garage economy.
		Career C; C.NewGame(); CHECK(C.Cars.size() == 1 && !C.Buy(Strix) && C.Buy(Pip) && !C.Buy(Pip) && C.Money == 12000 - Pip.Price, "buying"); CHECK(C.CurrentCar == 1 && C.Sell(1, Pip) && !C.Sell(0, Vanta) && C.CurrentCar == 0, "selling");
		C.Money = 200000; for (int P = 0; P < 6; ++P) { int Last = 0; for (int L = 0; L < 3; ++L) { const int K = C.UpgradeCost(Vanta, static_cast<Part>(P)); CHECK(K > Last, "upgrade price"); Last = K; CHECK(C.BuyUpgrade(Vanta, static_cast<Part>(P)), "upgrade"); } CHECK(C.UpgradeCost(Vanta, static_cast<Part>(P)) == -1 && !C.BuyUpgrade(Vanta, static_cast<Part>(P)), "over-upgrade"); }
		C.Current().Dmg.Impact(18, true); CHECK(C.RepairCost(Vanta) > 0 && C.Repair(Vanta) && C.RepairCost(Vanta) == 0, "repair"); C.Money = 0; C.Current().Dmg.Impact(18, true); CHECK(!C.Repair(Vanta) && C.Money == 0, "free repair");
		const int A = C.FinishRace(Races[0], 1, 200, 0), B = C.FinishRace(Races[0], 1, 190, 0), L = C.FinishRace(Races[0], 8, 250, 0); CHECK(A == 6000 && B < A && L < B && C.Races["grid_circuit"].BestTime == 190, "race pay %d %d %d", A, B, L);
		CHECK(C.FinishRace(Races[5], 1, 90, 3) == 3000 && C.FinishRace(Races[5], 1, 95, 3) == 150, "medal pay repeats");
		// Can the player ever reach the top car? Sum of one clean pass over all content.
		double Total = 0; for (const RaceDef& R : Races) { Total += R.Reward; } for (const DeliveryDef& D : LoadDeliveries(W)) { Total += D.Pay; } std::printf("economy: one clean pass earns %.0f, all cars cost more than that by design\n", Total);
		// Saves.
		C.LastPos = {1.5, -2.25, 30}; C.LastYaw = 0.5; C.bHasLastPos = true; C.TimeOfDay = 21.5; C.Deliveries["bread"] = 2; const std::string S = C.Save(); Career R; CHECK(R.Load(S, &Err), "%s", Err.c_str()); CHECK(R.Save() == S && R.Cars[0].Up.Aero == 3 && R.Races["grid_circuit"].Runs == 3 && R.LastPos.Y == -2.25, "save round trip");
		int Accepted = 0; for (size_t I = 0; I < S.size(); I += 3) { std::string Bad = S; Bad[I] = static_cast<char>(Bad[I] ^ 0x15); Career X; X.NewGame(); X.Money = 7; if (X.Load(Bad, &Err)) { ++Accepted; } CHECK(X.Money == 7, "failed load changed the profile"); } CHECK(Accepted == 0, "%d corrupted saves accepted", Accepted);
		for (size_t I = 0; I < S.size(); I += 7) { Career X; CHECK(!X.Load(S.substr(0, I), &Err), "truncated save accepted at %zu", I); }
	}
	for (const DeliveryDef& D : LoadDeliveries(W))
	{   // Each delivery is winnable at a sensible pace and losable by driving badly.
		const std::vector<int> R = Net.Route(D.From, D.To); double Time = 0, Len = 0; for (size_t I = 0; I + 1 < R.size(); ++I) { const RoadEdge& E = Net.Edges[static_cast<size_t>(Net.EdgeBetween(R[I], R[I + 1]))]; Time += E.Length() / (E.Speed * 1.05) + 3; Len += E.Length(); }
		std::printf("delivery %-8s %4.0f m, about %3.0f s at the limit, allowed %3.0f s\n", D.Id.c_str(), Len, Time, D.TimeLimit); CHECK(Time < D.TimeLimit && Time > D.TimeLimit * 0.35, "%s time limit unfair: needs %.0f of %.0f", D.Id.c_str(), Time, D.TimeLimit);
		DeliveryRun Q; const Vec3 A = Net.Nodes[static_cast<size_t>(D.From)].P, B = Net.Nodes[static_cast<size_t>(D.To)].P; Q.Start(D, A, B); for (int I = 0; I < 300; ++I) { Q.Update(0.05, A.XY(), 0, 0, 0); } CHECK(Q.State == DeliveryState::Driving, "pickup"); Q.Update(1, B.XY(), 20, 0.3, 0); CHECK(Q.State == DeliveryState::Driving, "drive-by delivery"); for (int I = 0; I < 60; ++I) { Q.Update(0.05, B.XY(), 0, 0, 0); } CHECK(Q.State == DeliveryState::Done && Q.Payout() > D.Pay * 0.9, "deliver, paid %d", Q.Payout());
		DeliveryRun F; F.Start(D, A, B); for (int I = 0; I < 100; ++I) { F.Update(0.05, A.XY(), 0, 0, 0); } for (int I = 0; I < 10000; ++I) { F.Update(0.05, {0, 0}, 10, 0.2, 0); } CHECK(F.State == DeliveryState::Failed && F.Payout() == 0, "timeout");
	}
	{   // A day of weather stays in range; rain wets, sun dries; noon is high and midnight is dark.
		SkyClock K; double MaxW = 0; for (int I = 0; I < 48 * 60 * 4; ++I) { K.Step(1.0); MaxW = std::max(MaxW, K.Wetness); CHECK(K.Wetness >= 0 && K.Wetness <= 1 && K.Now.Cloud <= 1 && K.Hour < 24, "sky out of range"); }
		SkyClock R; R.bAutoWeather = false; R.SetWeather(Weather::Rain, false); for (int I = 0; I < 180; ++I) { R.Step(1); } CHECK(R.Wetness > 0.95 && R.Puddles > 0.3, "rain does not wet: %.2f %.2f", R.Wetness, R.Puddles); R.SetWeather(Weather::Clear, false); for (int I = 0; I < 900; ++I) { R.Step(1); } CHECK(R.Wetness < 0.05, "road never dries: %.2f", R.Wetness);
		SkyClock N; N.Hour = 12; const SunState D = N.Sun(); N.Hour = 0; const SunState M = N.Sun(); N.Hour = 7; const SunState A = N.Sun(); CHECK(D.ElevationDeg > 60 && std::fabs(D.AzimuthDeg - 180) < 1 && M.bNight && M.LampLevel == 1 && D.LampLevel == 0 && A.AzimuthDeg < 180, "sun: noon %.0f/%.0f night %.0f morning az %.0f", D.ElevationDeg, D.AzimuthDeg, M.ElevationDeg, A.AzimuthDeg);
	}
	{   // Audio: right pitch, bounded, no clicks when inputs jump, silent electric car at rest.
		const double Sr = 48000; for (const int Cyl : {3, 4, 6, 8, 10})
		{
			EngineSynth E; EngineVoice V; V.Cylinders = Cyl; E.Init(Sr, V); EngineAudioInput In; In.Rpm = 3000; In.Load = 1; std::vector<float> B(48000); E.Render(B.data(), 24000, In); E.Render(B.data(), 48000, In);
			const auto Mag = [&](double F) { double Re = 0, Im = 0; for (size_t I = 0; I < B.size(); ++I) { Re += B[I] * std::cos(2 * Pi * F * I / Sr); Im += B[I] * std::sin(2 * Pi * F * I / Sr); } return std::sqrt(Re * Re + Im * Im) / B.size(); };
			const double Fire = 3000 / 60.0 * Cyl / 2.0, On = Mag(Fire), Between = Mag(Fire * 1.37); float Peak = 0; for (const float X : B) { Peak = std::max(Peak, std::fabs(X)); } CHECK(On > Between * 8, "%d cyl: firing tone %.4f vs %.4f", Cyl, On, Between); CHECK(Peak < 1.0f && Peak > 0.1f, "%d cyl peak %.2f", Cyl, Peak);
		}
		EngineSynth E; EngineVoice V; V.bElectric = true; V.RedlineRpm = 16500; E.Init(Sr, V); EngineAudioInput In; In.Rpm = 0; std::vector<float> B(9600); E.Render(B.data(), 9600, In); float P = 0; for (const float X : B) { P = std::max(P, std::fabs(X)); } CHECK(P < 0.02f, "electric idle noise %.3f", P);
		In.Rpm = 12000; In.Load = 1; In.Slip = 1; In.SpeedMs = 60; float Last = B.back(), Jump = 0; E.Render(B.data(), 64, In); for (int I = 0; I < 64; ++I) { Jump = std::max(Jump, std::fabs(B[static_cast<size_t>(I)] - Last)); Last = B[static_cast<size_t>(I)]; CHECK(std::isfinite(Last), "NaN audio"); } CHECK(Jump < 0.15f, "click %.2f", Jump);
	}
	TEST_MAIN_END;
}
