#include "DcVehicle.h"

namespace dc
{
const SurfaceGrip& GetSurfaceGrip(Surface S)
{
	static const SurfaceGrip Table[] = {
		{1.00, 0.82, 0.012, 0.11},   // dry asphalt
		{0.72, 0.66, 0.014, 0.09},   // wet asphalt
		{0.58, 0.92, 0.032, 0.25},   // gravel
		{0.45, 0.85, 0.060, 0.22},   // grass
	};
	return Table[std::min<size_t>(static_cast<size_t>(S), 3)];
}

bool CarSpec::FromJson(const Json& J, CarSpec& Out, std::string* Error)
{
	CarSpec S;
	const auto Fail = [&](const std::string& M) { if (Error) { *Error = (S.Id.empty() ? "car" : S.Id) + ": " + M; } return false; };
	S.Id = J["id"].AsStr();
	if (S.Id.empty()) { return Fail("missing id"); }
	S.Name = J["name"].AsStr(S.Id); S.Maker = J["maker"].AsStr(); S.Class = J["class"].AsStr(); S.Blurb = J["blurb"].AsStr();
	S.Price = J["price"].AsInt();
	const std::string L = J["drive"].AsStr("RWD");
	if (L == "FWD") { S.Layout = Drive::Front; S.RearSplit = 0.0; }
	else if (L == "AWD") { S.Layout = Drive::All; S.RearSplit = Clamp(J["rearSplit"].AsNum(0.6), 0.05, 0.95); }
	else if (L == "RWD") { S.Layout = Drive::Rear; S.RearSplit = 1.0; }
	else { return Fail("drive must be FWD, RWD or AWD"); }
	S.bElectric = J["electric"].AsBool(); S.Cylinders = J["cylinders"].AsInt(4);
#define DC_READ(Field, Key) S.Field = J[Key].AsNum(S.Field)
	DC_READ(Mass, "mass"); DC_READ(CgHeight, "cgHeight"); DC_READ(FrontWeight, "frontWeight"); DC_READ(Wheelbase, "wheelbase");
	DC_READ(Track, "track"); DC_READ(Length, "length"); DC_READ(Width, "width"); DC_READ(Height, "height");
	DC_READ(WheelRadius, "wheelRadius"); DC_READ(WheelWidth, "wheelWidth"); DC_READ(DragCd, "dragCd"); DC_READ(FrontalArea, "frontalArea");
	DC_READ(DownforceCl, "downforceCl"); DC_READ(IdleRpm, "idleRpm"); DC_READ(RedlineRpm, "redlineRpm"); DC_READ(EngineInertia, "engineInertia");
	DC_READ(LaunchRpm, "launchRpm"); DC_READ(ReverseRatio, "reverseRatio"); DC_READ(FinalDrive, "finalDrive"); DC_READ(ShiftTime, "shiftTime");
	DC_READ(ShiftUpRpm, "shiftUpRpm"); DC_READ(ShiftDownRpm, "shiftDownRpm"); DC_READ(DriveEfficiency, "driveEfficiency"); DC_READ(TyreMu, "tyreMu");
	DC_READ(BrakeTorque, "brakeTorque"); DC_READ(BrakeFrontBias, "brakeFrontBias"); DC_READ(HandbrakeTorque, "handbrakeTorque");
	DC_READ(SpringRate, "springRate"); DC_READ(DampingRatio, "dampingRatio"); DC_READ(AntiRoll, "antiRoll"); DC_READ(SuspensionTravel, "suspensionTravel");
	DC_READ(MaxSteerDeg, "maxSteerDeg");
#undef DC_READ
	for (size_t I = 0; I < J["torque"].Size(); ++I) { S.Torque.Keys.emplace_back(J["torque"][I][size_t(0)].AsNum(), J["torque"][I][1].AsNum()); }
	for (size_t I = 0; I < J["gears"].Size(); ++I) { S.Gears.push_back(J["gears"][I].AsNum()); }
	const Json& T = J["target"];
	S.Target = {T["zeroTo100"].AsNum(), T["brake100"].AsNum(), T["topSpeed"].AsNum(), T["lateralG"].AsNum()};
	if (S.Torque.Keys.size() < 2) { return Fail("torque curve needs at least 2 points"); }
	for (size_t I = 1; I < S.Torque.Keys.size(); ++I) { if (S.Torque.Keys[I].X <= S.Torque.Keys[I - 1].X) { return Fail("torque curve rpm must increase"); } }
	if (S.Gears.empty()) { return Fail("no gears"); }
	for (size_t I = 1; I < S.Gears.size(); ++I) { if (S.Gears[I] >= S.Gears[I - 1]) { return Fail("gear ratios must fall"); } }
	if (S.Mass < 400 || S.WheelRadius < 0.2 || S.Wheelbase < 1.5 || S.FinalDrive <= 0) { return Fail("dimension or mass out of range"); }
	if (S.ShiftUpRpm > S.RedlineRpm) { return Fail("shiftUpRpm above redline"); }
	Out = S;
	return true;
}

double CarSpec::PeakPowerKw() const
{
	double P = 0.0;
	for (double R = IdleRpm; R <= RedlineRpm; R += 50.0) { P = std::max(P, Torque.Eval(R) * R * Pi / 30.0 / 1000.0); }
	return P;
}

double CarSpec::SteerScale(double V) const
{
	// Kinematic angle for the grip-limited corner, plus a slip allowance that shrinks with speed.
	const double Lock = MaxSteerDeg * Pi / 180.0;
	const double Allowance = Lerp(0.12, 0.05, Clamp((V - 15.0) / 35.0, 0.0, 1.0));
	const double Useful = std::atan(Wheelbase * TyreMu * Gravity * 1.15 / std::max(V * V, 1.0)) + Allowance;
	return Clamp(Useful / Lock, 0.08, 1.0);
}

CarSpec ApplyUpgrades(const CarSpec& Stock, const Upgrades& U)
{
	const auto Lv = [](int L) { return Clamp(L, 0, 3); };
	CarSpec S = Stock;
	for (Vec2& K : S.Torque.Keys) { K.Y *= 1.0 + 0.08 * Lv(U.Engine); }
	S.ShiftTime *= 1.0 - 0.22 * Lv(U.Gearbox);
	S.TyreMu *= 1.0 + 0.045 * Lv(U.Tyres);
	S.BrakeTorque *= 1.0 + 0.10 * Lv(U.Brakes);
	S.Mass *= 1.0 - 0.035 * Lv(U.Weight);
	S.DownforceCl += 0.12 * Lv(U.Aero);
	S.DragCd += 0.008 * Lv(U.Aero);
	return S;
}

double Damage::Impact(double Dv, bool bFrontal)
{
	if (Dv < 2.5) { return 0.0; }                       // parking knocks do nothing
	const double Sev = Clamp((Dv - 2.5) / 25.0, 0.0, 1.0);
	Body = std::min(1.0, Body + Sev);
	Suspension = std::min(1.0, Suspension + 0.6 * Sev);
	Engine = std::min(1.0, Engine + (bFrontal ? 0.7 : 0.15) * Sev);
	return Sev;
}

Vehicle::Vehicle(const CarSpec& InSpec) : Spec(InSpec) { Rpm = Spec.IdleRpm; }

void Vehicle::Step(double Dt, const DriverInput& In, double Grade)
{
	const int N = std::max(1, static_cast<int>(std::ceil(Dt * 1000.0 - 1e-6)));
	for (int I = 0; I < N; ++I) { SubStep(Dt / N, In, Grade); }
}

void Vehicle::SubStep(double Dt, const DriverInput& In, double Grade)
{
	const double M = Spec.Mass, R = Spec.WheelRadius, L = Spec.Wheelbase;
	const double Lf = L * (1.0 - Spec.FrontWeight), Lr = L * Spec.FrontWeight, Ht = Spec.Track * 0.5;
	const double V = Vel.Len();
	const double Q = 0.5 * 1.225 * V * V;

	// Wheel loads: static, aero, and load transfer from last step's acceleration.
	const double Down = Q * Spec.DownforceCl * Spec.FrontalArea;
	const double LongT = M * AccelX * Spec.CgHeight / L, LatT = M * AccelY * Spec.CgHeight / Spec.Track;
	const double Nf = M * Gravity * std::cos(Grade) * Spec.FrontWeight + Down * 0.45 - LongT;
	const double Nr = M * Gravity * std::cos(Grade) * (1.0 - Spec.FrontWeight) + Down * 0.55 + LongT;
	const double FrontRoll = 0.55;                       // front anti-roll takes a little more, for safe understeer
	Wheels[0].Load = std::max(0.0, Nf * 0.5 + LatT * FrontRoll);
	Wheels[1].Load = std::max(0.0, Nf * 0.5 - LatT * FrontRoll);
	Wheels[2].Load = std::max(0.0, Nr * 0.5 + LatT * (1.0 - FrontRoll));
	Wheels[3].Load = std::max(0.0, Nr * 0.5 - LatT * (1.0 - FrontRoll));

	// Drivetrain. The clutch slips below launch rpm, then locks.
	const int NumGears = static_cast<int>(Spec.Gears.size());
	const double Ratio = (Gear < 0 ? -Spec.ReverseRatio : Spec.Gears[static_cast<size_t>(std::max(Gear, 1) - 1)]) * Spec.FinalDrive;
	const double Wf = 0.5 * (Wheels[0].Omega + Wheels[1].Omega), Wr = 0.5 * (Wheels[2].Omega + Wheels[3].Omega);
	const double ShaftOmega = Lerp(Wf, Wr, Spec.RearSplit);
	const double CoupledRpm = std::fabs(ShaftOmega * Ratio) * 30.0 / Pi;
	const double Floor = Spec.bElectric ? 0.0 : Lerp(Spec.IdleRpm, Spec.LaunchRpm, In.Throttle);
	const bool bClutchSlipping = CoupledRpm < Floor;
	Rpm = std::min(Spec.RedlineRpm * 1.02, std::max(CoupledRpm, Floor));

	double Throttle = In.Throttle;
	// Shift decisions use road speed as well as wheel speed, otherwise wheelspin makes the box hunt.
	const double RoadRpm = std::fabs(Vel.X / R * Ratio) * 30.0 / Pi;
	if (ShiftTimer > 0.0) { ShiftTimer -= Dt; Throttle = 0.0; }
	else if (Gear > 0)
	{
		if (CoupledRpm > Spec.ShiftUpRpm && RoadRpm > Spec.ShiftUpRpm * 0.80 && Gear < NumGears) { ++Gear; ShiftTimer = Spec.ShiftTime; }
		else if (Gear > 1 && RoadRpm < Spec.ShiftDownRpm * (0.75 + 0.55 * In.Throttle))
		{
			const double Next = RoadRpm * Spec.Gears[static_cast<size_t>(Gear - 2)] / Spec.Gears[static_cast<size_t>(Gear - 1)];
			// 0.74 sits below the 0.80 upshift gate, so the box can never hunt.
			if (Next < Spec.ShiftUpRpm * 0.74) { --Gear; ShiftTimer = Spec.ShiftTime; }
		}
	}
	if (CoupledRpm > Spec.RedlineRpm) { Throttle = 0.0; }

	// Traction control: trims torque as the worst driven wheel passes peak slip.
	double Worst = 0.0;
	for (int I = 0; I < 4; ++I)
	{
		const bool bDriven = I < 2 ? Spec.RearSplit < 1.0 : Spec.RearSplit > 0.0;
		if (bDriven) { Worst = std::max(Worst, std::fabs(Wheels[I].SlipRatio) / GetSurfaceGrip(Wheels[I].Ground).PeakSlip); }
	}
	const double Want = Aids.bTraction && In.Throttle > 0.0 ? Clamp((Worst - 0.95) * 1.6, 0.0, 0.95) : 0.0;
	TractionCut += (Want - TractionCut) * std::min(1.0, Dt / (Want > TractionCut ? 0.012 : 0.09));

	const double Te = Spec.Torque.Eval(Rpm) * Throttle * (1.0 - TractionCut) * Dmg.PowerScale();
	const double EngineBrake = In.Throttle < 0.05 && !bClutchSlipping && ShiftTimer <= 0.0 ? 0.10 * Spec.PeakTorque() * CoupledRpm / Spec.RedlineRpm : 0.0;
	const double AxleTorque = Te * Ratio * Spec.DriveEfficiency - EngineBrake * std::fabs(Ratio) * Sign(ShaftOmega);

	const double Steer = Clamp(In.Steer + Dmg.SteerPull(), -1.0, 1.0) * Spec.SteerScale(std::fabs(Vel.X)) * Spec.MaxSteerDeg * Pi / 180.0;
	// Stability control: if the car yaws faster than the tyres can turn it, brake the outer front wheel.
	int StabilityWheel = -1;
	double StabilityTorque = 0.0;
	if (Aids.bStability && !In.bHandbrake && Vel.X > 8.0)
	{
		const double Limit = Spec.TyreMu * GetSurfaceGrip(Wheels[0].Ground).Mu * Gravity / Vel.X * 1.05;
		const double Slip = std::atan2(Vel.Y, Vel.X);
		const double Over = std::max(std::fabs(YawRate) / Limit - 1.0, std::fabs(Slip) > 0.09 && Slip * YawRate < 0.0 ? (std::fabs(Slip) - 0.09) * 12.0 : 0.0);
		if (Over > 0.0) { StabilityWheel = YawRate > 0.0 ? 0 : 1; StabilityTorque = Clamp(Over, 0.0, 1.0) * Spec.BrakeTorque * 0.4; }
		if (Over > 0.25) { TractionCut = std::max(TractionCut, 0.6); }
	}
	const double Rx[4] = {Lf, Lf, -Lr, -Lr}, Ry[4] = {-Ht, Ht, -Ht, Ht};
	double Fx = 0, Fy = 0, Mz = 0, Roll = 0;

	for (int I = 0; I < 4; ++I)
	{
		WheelState& W = Wheels[I];
		const SurfaceGrip& G = GetSurfaceGrip(W.Ground);
		const double A = I < 2 ? Steer : 0.0, Ca = std::cos(A), Sa = std::sin(A);
		const double Px = Vel.X - YawRate * Ry[I], Py = Vel.Y + YawRate * Rx[I];
		const double Vx = Px * Ca + Py * Sa, Vy = -Px * Sa + Py * Ca;
		const double Ref = std::max({std::fabs(Vx), std::fabs(W.Omega * R) * 0.6, 2.5});
		W.SlipRatio = (W.Omega * R - Vx) / Ref;
		W.SlipAngle = std::atan2(Vy, std::max(std::fabs(Vx), 2.5));

		const double PeakAngle = 0.13;                   // 7.5 degrees
		const double Sx = W.SlipRatio / G.PeakSlip, Sy = std::tan(W.SlipAngle) / PeakAngle;
		const double S = std::sqrt(Sx * Sx + Sy * Sy);
		const double Shape = S < 1.0 ? 1.5 * S - 0.5 * S * S * S : G.Slide + (1.0 - G.Slide) * std::exp(-(S - 1.0) * 0.55);
		const double LoadRef = M * Gravity * 0.25;
		const double Mu = Spec.TyreMu * G.Mu * Dmg.GripScale() * Clamp(1.0 - 0.07 * (W.Load / LoadRef - 1.0), 0.75, 1.1);
		const double F = Mu * Shape * W.Load;
		const double Dir = S > 1e-6 ? 1.0 / S : 0.0;
		W.Fx = F * Sx * Dir; W.Fy = -F * Sy * Dir;

		// Wheel spin: drive, brake (cannot reverse the wheel), ground reaction.
		const double Share = I < 2 ? (1.0 - Spec.RearSplit) * 0.5 : Spec.RearSplit * 0.5;
		const double Iw = 0.5 * 22.0 * R * R + (bClutchSlipping || ShiftTimer > 0.0 ? 0.0 : Spec.EngineInertia * Ratio * Ratio * Share);
		double Brake = In.Brake * Spec.BrakeTorque * (I < 2 ? Spec.BrakeFrontBias : 1.0 - Spec.BrakeFrontBias) * 0.5;
		if (Aids.bAbs)
		{
			const double Over = std::fabs(Vx) > 2.0 ? Clamp((-W.SlipRatio / G.PeakSlip - 0.9) * 1.5, 0.0, 0.9) : 0.0;
			W.AbsRelease += (Over - W.AbsRelease) * std::min(1.0, Dt / (Over > W.AbsRelease ? 0.006 : 0.03));
			Brake *= 1.0 - W.AbsRelease;
		}
		if (I == StabilityWheel) { Brake += StabilityTorque; }
		if (In.bHandbrake && I >= 2) { Brake += Spec.HandbrakeTorque * 0.5; }
		W.Omega += (AxleTorque * Share - W.Fx * R) / Iw * Dt;
		const double Stop = Brake / Iw * Dt;
		W.Omega = std::fabs(W.Omega) <= Stop ? 0.0 : W.Omega - Sign(W.Omega) * Stop;

		const double Bx = W.Fx * Ca - W.Fy * Sa, By = W.Fx * Sa + W.Fy * Ca;
		Fx += Bx; Fy += By; Mz += Rx[I] * By - Ry[I] * Bx;
		Roll += G.Rolling * W.Load;
	}

	const double Drag = 0.5 * 1.225 * Spec.DragCd * Spec.FrontalArea * Dmg.DragScale();
	Fx -= Drag * V * Vel.X + Roll * Clamp(Vel.X * 2.0, -1.0, 1.0) + M * Gravity * std::sin(Grade);
	Fy -= Drag * V * Vel.Y;

	const double Ax = Fx / M, Ay = Fy / M;
	const double Alpha = std::min(1.0, Dt / 0.08);       // springs and dampers delay load transfer
	AccelX += (Ax - AccelX) * Alpha; AccelY += (Ay - AccelY) * Alpha;
	Vel = {Vel.X + (Ax + YawRate * Vel.Y) * Dt, Vel.Y + (Ay - YawRate * Vel.X) * Dt};
	const double Izz = M * (Lf * Lr) * 1.05;
	YawRate += Mz / Izz * Dt;
	if (In.Throttle < 0.01 && In.Brake > 0.1 && Vel.Len() < 0.15) { Vel = {}; YawRate = 0; for (WheelState& W : Wheels) { W.Omega = 0; } }
	Yaw = WrapAngle(Yaw + YawRate * Dt);
	const double C = std::cos(Yaw), Sn = std::sin(Yaw);
	Pos = Pos + Vec2(Vel.X * C - Vel.Y * Sn, Vel.X * Sn + Vel.Y * C) * Dt;
}

AccelResult MeasureAcceleration(const CarSpec& Spec, Surface S, Assists A, double MaxTime)
{
	Vehicle Car(Spec); Car.Aids = A; Car.SetSurface(S);
	DriverInput In; In.Throttle = 1.0;
	AccelResult Out;
	const double Dt = 1.0 / 200.0;
	for (double T = Dt; T <= MaxTime; T += Dt)
	{
		Car.Step(Dt, In);
		const double Kmh = Car.Speed() * 3.6;
		Out.TopSpeedKmh = std::max(Out.TopSpeedKmh, Kmh);
		if (Out.ZeroTo100 < 0 && Kmh >= 100.0) { Out.ZeroTo100 = T; }
		if (Out.QuarterMile < 0 && Car.Pos.Len() >= 402.3) { Out.QuarterMile = T; }
	}
	return Out;
}

double MeasureBraking(const CarSpec& Spec, Surface S, Assists A, double FromKmh)
{
	Vehicle Car(Spec); Car.Aids = A; Car.SetSurface(S);
	Car.Vel = {FromKmh / 3.6, 0.0};
	for (WheelState& W : Car.Wheels) { W.Omega = Car.Vel.X / Spec.WheelRadius; }
	Car.Gear = static_cast<int>(Spec.Gears.size());
	DriverInput In; In.Brake = 1.0;
	for (int I = 0; I < 30 * 200 && Car.Speed() > 0.1; ++I) { Car.Step(1.0 / 200.0, In); }
	return Car.Pos.Len();
}

double MeasureLateralG(const CarSpec& Spec, Surface S)
{
	// Constant 80 km/h with a slowly increasing steer angle; best 0.25 s average counts.
	Vehicle Car(Spec); Car.SetSurface(S);
	Car.Vel = {80.0 / 3.6, 0.0};
	for (WheelState& W : Car.Wheels) { W.Omega = Car.Vel.X / Spec.WheelRadius; }
	Car.Gear = std::min(3, static_cast<int>(Spec.Gears.size()));
	double Best = 0.0, Avg = 0.0;
	for (int I = 0; I < 12 * 200; ++I)
	{
		DriverInput In;
		In.Steer = std::min(1.0, I / (10.0 * 200.0));
		In.Throttle = Clamp((80.0 / 3.6 - Car.Speed()) * 0.5 + 0.1, 0.0, 0.6);
		Car.Step(1.0 / 200.0, In);
		Avg += (std::fabs(Car.AccelY) / Gravity - Avg) * (1.0 / 50.0);
		if (std::fabs(Car.Vel.Y) < 4.0) { Best = std::max(Best, Avg); }
	}
	return Best;
}
}
