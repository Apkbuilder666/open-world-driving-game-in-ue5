// Milestone 1 gate for the reference model: every car within 10% of its target figures.
#include "DcVehicle.h"
#include "Test.h"
#include <filesystem>
using namespace dc;

int main(int Argc, char** Argv)
{
	const std::string Dir = Argc > 1 ? Argv[1] : "Content/Data/Cars";
	std::vector<CarSpec> Cars;
	for (const auto& E : std::filesystem::directory_iterator(Dir))
	{
		Json J; std::string Err; CarSpec S;
		CHECK(Json::Parse(ReadAll(E.path().string()), J, &Err), "%s %s", E.path().c_str(), Err.c_str());
		CHECK(CarSpec::FromJson(J, S, &Err), "%s", Err.c_str());
		Cars.push_back(S);
	}
	std::sort(Cars.begin(), Cars.end(), [](const CarSpec& A, const CarSpec& B) { return A.Id < B.Id; });
	CHECK(Cars.size() >= 9, "need 9+ cars, have %zu", Cars.size());

	std::printf("%-15s %5s | %-17s | %-17s | %-15s | %-13s | wet stop | gravel 0-100\n", "car", "kW", "0-100 s (target)", "100-0 m (target)", "top km/h", "lateral g");
	for (const CarSpec& S : Cars)
	{
		const AccelResult A = MeasureAcceleration(S);
		const double B = MeasureBraking(S), G = MeasureLateralG(S);
		const double Wet = MeasureBraking(S, Surface::WetAsphalt), GravelT = MeasureAcceleration(S, Surface::Gravel, Assists(), 40).ZeroTo100;
		std::printf("%-15s %5.0f | %5.2f (%4.1f) %+4.0f%% | %5.1f (%4.1f) %+4.0f%% | %3.0f (%3.0f) %+3.0f%% | %.2f (%.2f) | %5.1f | %5.1f\n", S.Id.c_str(), S.PeakPowerKw(),
			A.ZeroTo100, S.Target.ZeroTo100, 100 * (A.ZeroTo100 / S.Target.ZeroTo100 - 1), B, S.Target.Brake100To0, 100 * (B / S.Target.Brake100To0 - 1),
			A.TopSpeedKmh, S.Target.TopSpeedKmh, 100 * (A.TopSpeedKmh / S.Target.TopSpeedKmh - 1), G, S.Target.LateralG, Wet, GravelT);
		const auto Within = [](double V, double T) { return T > 0 && std::fabs(V / T - 1.0) <= 0.10; };
		CHECK(Within(A.ZeroTo100, S.Target.ZeroTo100), "%s 0-100 %.2f vs %.2f", S.Id.c_str(), A.ZeroTo100, S.Target.ZeroTo100);
		CHECK(Within(B, S.Target.Brake100To0), "%s braking %.1f vs %.1f", S.Id.c_str(), B, S.Target.Brake100To0);
		CHECK(Within(A.TopSpeedKmh, S.Target.TopSpeedKmh), "%s top speed %.0f vs %.0f", S.Id.c_str(), A.TopSpeedKmh, S.Target.TopSpeedKmh);
		CHECK(Within(G, S.Target.LateralG), "%s lateral %.2f vs %.2f", S.Id.c_str(), G, S.Target.LateralG);
		CHECK(Wet > B * 1.15 && Wet < B * 1.9, "%s wet stop %.1f vs dry %.1f", S.Id.c_str(), Wet, B);
		CHECK(GravelT > A.ZeroTo100, "%s faster on gravel", S.Id.c_str());

		Assists Off; Off.bAbs = false; Off.bTraction = Off.bStability = false;
		CHECK(MeasureBraking(S, Surface::WetAsphalt, Off) > Wet * 1.02, "%s ABS does not help in the wet", S.Id.c_str());
		Vehicle Lock(S); Lock.Aids = Off; Lock.Vel = {28, 0}; for (WheelState& W : Lock.Wheels) { W.Omega = 28 / S.WheelRadius; }
		DriverInput Full; Full.Brake = 1; Lock.Step(0.8, Full);
		CHECK(Lock.Wheels[0].Omega < 5.0, "%s brakes too weak to lock a wheel", S.Id.c_str());

		// Full-lock stab at speed must not spin the car (speed-sensitive steering).
		Vehicle Stab(S); Stab.Vel = {45, 0}; for (WheelState& W : Stab.Wheels) { W.Omega = 45 / S.WheelRadius; } Stab.Gear = static_cast<int>(S.Gears.size());
		DriverInput Hard; Hard.Steer = 1; Hard.Throttle = 0.2;
		double MaxSlip = 0; for (int I = 0; I < 500; ++I) { Stab.Step(0.005, Hard); MaxSlip = std::max(MaxSlip, std::fabs(std::atan2(Stab.Vel.Y, Stab.Vel.X))); }
		CHECK(MaxSlip < 0.35, "%s spins at 162 km/h, body slip %.2f rad", S.Id.c_str(), MaxSlip);
		CHECK(Stab.Yaw != 0 && std::isfinite(Stab.Pos.X), "%s bad state", S.Id.c_str());

		Upgrades U; U.Engine = U.Tyres = U.Weight = U.Gearbox = U.Brakes = 3;
		const CarSpec Up = ApplyUpgrades(S, U);
		CHECK(MeasureAcceleration(Up, Surface::DryAsphalt, Assists(), 30).ZeroTo100 < A.ZeroTo100, "%s upgrades slower", S.Id.c_str());
		CHECK(MeasureBraking(Up) < B, "%s upgrades brake worse", S.Id.c_str());
		Vehicle Hurt(S); Hurt.Dmg.Impact(20, true);
		CHECK(Hurt.Dmg.PowerScale() < 0.95 && Hurt.Dmg.GripScale() < 1.0, "damage has no effect");
	}
	{   // Rest is rest; uphill parked with brake must not creep or produce NaN.
		Vehicle V(Cars[0]); DriverInput In; In.Brake = 1; V.Step(5.0, In, 0.08);
		CHECK(V.Speed() < 0.05 && V.Pos.Len() < 0.3, "parked car moved %.2f m at %.2f m/s", V.Pos.Len(), V.Speed());
		Damage D; CHECK(D.Impact(1.0, true) == 0.0, "gentle touch caused damage");
	}
	{   // Malformed data is refused, not half-loaded.
		Json J; std::string Err; CarSpec S;
		CHECK(!Json::Parse("{\"a\":1,}", J, &Err) && !Json::Parse("[1 2]", J, &Err) && !Json::Parse("", J, &Err) && !Json::Parse("{} x", J, &Err), "bad JSON accepted");
		CHECK(Json::Parse("{\"id\":\"x\",\"torque\":[[0,1]]}", J, &Err) && !CarSpec::FromJson(J, S, &Err), "bad car accepted");
		CHECK(Json::Parse("{\"s\":\"a\\u00e9\\n\\\"\",\"n\":-1.5e2,\"b\":[true,null]}", J, &Err), "%s", Err.c_str());
		Json K; CHECK(Json::Parse(J.Dump(), K, &Err) && K.Dump() == J.Dump() && K["n"].AsNum() == -150, "JSON round trip");
	}
	TEST_MAIN_END;
}
