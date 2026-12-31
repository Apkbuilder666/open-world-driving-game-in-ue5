#include "DcRace.h"
#include <numeric>

namespace dc
{
static size_t U(int I) { return static_cast<size_t>(I); }

std::vector<RaceDef> LoadRaces(const Json& W)
{
	std::vector<RaceDef> Out; const Json& R = W["races"];
	for (size_t I = 0; I < R.Size(); ++I)
	{
		RaceDef D; D.Id = R[I]["id"].AsStr(); D.Name = R[I]["name"].AsStr(); D.Kind = R[I]["kind"].AsStr(); D.Laps = std::max(1, R[I]["laps"].AsInt(1)); D.Reward = R[I]["reward"].AsInt(); D.Rivals = R[I]["rivals"].AsInt();
		for (size_t K = 0; K < R[I]["nodes"].Size(); ++K) { D.Nodes.push_back(R[I]["nodes"][K].AsInt(-1)); }
		Out.push_back(D);
	}
	return Out;
}

bool RaceLine::Build(const RoadNetwork& Net, const Path& Route, const CarSpec& Car, double Wetness, double Margin)
{
	if (Route.P.size() < 4) { return false; }
	const double L = Route.Length(); const int N = std::max(8, static_cast<int>(L / 4.0)); const int M = Route.bLoop ? N : N + 1;
	std::vector<Vec3> C(U(M)); std::vector<Vec2> R(U(M)); std::vector<double> O(U(M), 0.0), W(U(M));
	for (int I = 0; I < M; ++I)
	{
		const double D = L * I / N; Vec2 A, B; C[U(I)] = Route.At(D); Route.At(D - 3.0, &A); Route.At(D + 3.0, &B); R[U(I)] = (A + B).Norm().Right();
		W[U(I)] = std::max(0.3, std::min({Route.WidthAt(D), Route.WidthAt(D - 6), Route.WidthAt(D + 6)}) - Margin - Car.Width * 0.5);
	}
	// Relax towards least curvature inside the road: cuts apexes, uses the exits.
	const auto P2 = [&](int I) { const size_t K = U(((I % M) + M) % M); return C[K].XY() + R[K] * O[K]; };
	for (int It = 0; It < 160; ++It)
	{
		for (int I = 0; I < M; ++I)
		{
			if (!Route.bLoop && (I < 2 || I > M - 3)) { continue; }
			const Vec2 T = (P2(I - 1) + P2(I + 1)) * (4.0 / 6.0) - (P2(I - 2) + P2(I + 2)) * (1.0 / 6.0);
			const double Target = (T - C[U(I)].XY()).Dot(R[U(I)]); O[U(I)] = Clamp(Lerp(O[U(I)], Target, 0.8), -W[U(I)], W[U(I)]);
		}
	}
	Line = Path(); Line.bLoop = Route.bLoop; Mu.clear();
	for (int I = 0; I <= (Route.bLoop ? M : M - 1); ++I)
	{
		const Vec2 Q = P2(I); const size_t Before = Line.P.size(); Line.Add({Q.X, Q.Y, C[U(I % M)].Z}, W[U(I % M)] + Margin);
		if (Line.P.size() > Before) { Mu.push_back(GetSurfaceGrip(Net.SurfaceAt(Q, Wetness)).Mu); }
	}
	const int K = static_cast<int>(Line.P.size()); Speed.assign(U(K), 95.0);
	for (int I = 0; I < K; ++I)
	{   // Curvature over a 16 m window.
		const auto At = [&](int J) { return Line.At(Line.S[U(I)] + J * 8.0).XY(); };
		if (!Line.bLoop && (Line.S[U(I)] < 8 || Line.S[U(I)] > Line.Length() - 8)) { continue; }
		const Vec2 A = At(0) - At(-1), B = At(1) - At(0); const double Kp = std::fabs(std::atan2(A.Cross(B), A.Dot(B))) / 8.0;
		Speed[U(I)] = std::min(95.0, std::sqrt(Car.TyreMu * Mu[U(I)] * Gravity * 0.80 / std::max(Kp, 1e-4)));
	}
	for (int Pass = 0; Pass < (Line.bLoop ? 2 : 1); ++Pass)
	{
		for (int I = K - 2; I >= 0; --I) { const double Ds = Line.S[U(I + 1)] - Line.S[U(I)]; Speed[U(I)] = std::min(Speed[U(I)], std::sqrt(Speed[U(I + 1)] * Speed[U(I + 1)] + 2 * Car.TyreMu * std::min(Mu[U(I)], Mu[U(I + 1)]) * Gravity * 0.62 * Ds)); }
		if (Line.bLoop) { Speed.back() = std::min(Speed.back(), Speed.front()); Speed.front() = Speed.back(); }
	}
	return true;
}
double RaceLine::SpeedAt(double D) const
{
	if (Speed.empty()) { return 10; }
	if (Line.bLoop) { D = std::fmod(D, Line.Length()); if (D < 0) { D += Line.Length(); } }
	const size_t I = std::min(static_cast<size_t>(std::upper_bound(Line.S.begin(), Line.S.end(), D) - Line.S.begin()), Speed.size() - 1); const size_t A = I ? I - 1 : 0;
	return Lerp(Speed[A], Speed[I], Clamp((D - Line.S[A]) / std::max(Line.S[I] - Line.S[A], 1e-9), 0.0, 1.0));
}
double RaceLine::ParTime() const
{
	double T = 0, V = 1.0;      // typical 3.2 m/s2 fading with speed, limited by the corner profile
	for (size_t I = 1; I < Line.S.size(); ++I) { const double Ds = Line.S[I] - Line.S[I - 1]; V = std::min(std::sqrt(V * V + 2 * std::max(0.25, 4.2 - 0.055 * V) * Ds), Speed[I] * 0.94); T += Ds / std::max(V, 1.0); }
	return T;
}

DriverInput RacerBrain::Drive(const RaceLine& L, const CarSpec& Car, const Vec2& Pos, double Yaw, double V, double Dt, const std::vector<Rival>* Others)
{
	double Lat = 0; Progress = L.Line.Project(Pos, Progress, 40.0, &Lat);
	if (std::fabs(Lat) > 30.0) { Progress = L.Line.Project(Pos, Progress, L.Line.Length(), &Lat); }
	const Vec2 Fwd(std::cos(Yaw), std::sin(Yaw)); double WantOffset = 0, Limit = 1e9;
	if (Others)
	{
		for (const Rival& O : *Others)
		{
			const Vec2 D = O.P - Pos; const double F = D.Dot(Fwd), Sd = Fwd.Cross(D), Vo = O.V.Dot(Fwd);
			if (F > 1.0 && F < 8.0 + V * 1.1 && std::fabs(Sd) < 2.3 && V > Vo - 1.0)
			{
				const double Room = std::max(0.0, L.Line.WidthAt(Progress) - 1.2); WantOffset = Clamp(Lat + Sd + (Sd > 0 ? -2.7 : 2.7), -Room, Room);
				if (F < 6.0 + std::max(0.0, V - Vo) * 0.9) { Limit = std::max(Vo - 0.5, 2.0); }
			}
		}
	}
	Offset += Clamp(WantOffset - Offset, -2.4 * Dt, 2.4 * Dt);
	const double Look = 5.0 + 0.36 * V; Vec2 Dir; const Vec3 T3 = L.Line.At(Progress + Look, &Dir); const Vec2 T = T3.XY() + Dir.Right() * Offset - Pos;
	const double Alpha = std::atan2(Fwd.Cross(T), Fwd.Dot(T)), Angle = std::atan(2.0 * Car.Wheelbase * std::sin(Alpha) / std::max(T.Len(), 2.0)) * (1.0 + 0.0012 * V * V);
	DriverInput In; In.Steer = Clamp(Angle / (Car.MaxSteerDeg * Pi / 180.0 * Car.SteerScale(V)), -1.0, 1.0);
	double Want = 1e9; for (double A = 0; A <= 0.45; A += 0.15) { Want = std::min(Want, L.SpeedAt(Progress + V * A)); }
	Want = std::min(Want * std::sqrt(Skill), Limit); if (std::fabs(Lat - Offset) > 2.5) { Want *= 0.8; }
	if (std::fabs(Alpha) > 1.2) { Want = std::min(Want, 5.0); }
	const double Err = Want - V; In.Throttle = Clamp(Err * 0.45 + 0.08, 0.0, 1.0) * (1.0 - 0.35 * std::fabs(In.Steer)); In.Brake = Err < -0.6 ? Clamp(-Err * 0.28, 0.0, 1.0) : 0.0; if (In.Brake > 0) { In.Throttle = 0; }
	Stuck = V < 1.0 && In.Throttle > 0.2 ? Stuck + Dt : 0.0;
	return In;
}

bool RaceSession::Start(const RaceDef& InDef, const Path& InRoute, int Num, int PlayerIndex, double Cd)
{
	if (InRoute.Length() < 200 || Num < 1 || PlayerIndex >= Num) { return false; }
	Def = InDef; Route = InRoute; Player = PlayerIndex; Clock = 0; Countdown = Cd; Phase = RacePhase::Countdown; Gates.clear();
	StartLine = Route.bLoop ? 0.0 : std::min(60.0, Route.Length() * 0.1);     // room for the grid behind the line
	const double Span = Route.Length() - StartLine; const int N = std::max(4, static_cast<int>(Span / 140.0));
	for (int I = 0; I < N; ++I) { Gates.push_back(StartLine + Span * I / (Route.bLoop ? N : N - 1)); }
	Racers.assign(U(Num), Racer()); Racers[U(Player)].bPlayer = true;
	for (int I = 0; I < Num; ++I) { Racers[U(I)].Progress = StartLine - 8.0 - (I / 2) * 9.0; }
	return true;
}
Vec3 RaceSession::GridSlot(int I, Vec2& Dir) const
{
	const Vec3 P = Route.At(StartLine - 8.0 - (I / 2) * 9.0 - (I % 2) * 4.0, &Dir); const double O = std::min(Route.WidthAt(StartLine) * 0.45, 2.2) * (I % 2 ? 1 : -1); const Vec2 R = Dir.Right();
	return {P.X + R.X * O, P.Y + R.Y * O, P.Z};
}
void RaceSession::Update(double Dt, const std::vector<Vec2>& Pos)
{
	if (Phase == RacePhase::Finished) { return; }
	if (Phase == RacePhase::Countdown) { Countdown -= Dt; if (Countdown > 0) { return; } Phase = RacePhase::Running; Dt = -Countdown; Countdown = 0; }
	Clock += Dt; const int G = GateCount(), Laps = Route.bLoop ? Def.Laps : 1;
	for (size_t I = 0; I < Racers.size() && I < Pos.size(); ++I)
	{
		Racer& R = Racers[I]; if (R.FinishTime >= 0) { continue; }
		const double Old = R.Progress; double Lat = 0; const double New = Route.Project(Pos[I], Old, 45.0, &Lat);
		R.Progress = New; R.WrongWay = New < Old - 0.02 ? R.WrongWay + Dt : (New > Old + 0.02 ? 0.0 : R.WrongWay);
		// Gates count in order and only when the car is really near the road, so cutting across the map earns nothing.
		for (int Guard = 0; Guard < 3; ++Guard)
		{
			const bool bLine = Route.bLoop && R.NextGate == G; const double At = bLine ? Route.Length() * (R.Lap + 1) : Gates[U(R.NextGate)] + (Route.bLoop ? Route.Length() * R.Lap : 0.0);
			if (New < At || std::fabs(Lat) > Route.WidthAt(New) + 9.0) { break; }
			const double Back = New - At, Frac = New > Old ? Clamp(Back / (New - Old), 0.0, 1.0) : 0.0, When = Clock - Frac * Dt;
			const bool bLapDone = bLine || (!Route.bLoop && R.NextGate == G - 1);
			if (!bLapDone) { ++R.NextGate; continue; }
			const double T = When - R.LapStart; if (R.BestLap < 0 || T < R.BestLap) { R.BestLap = T; }
			R.LapStart = When; ++R.Lap; R.NextGate = 1; if (R.Lap >= Laps) { R.FinishTime = When; break; }
		}
		// Missed a gate: hold ranking progress at that gate until the driver goes back.
		const double Cap = (R.NextGate < G ? Gates[U(R.NextGate)] : Route.Length()) + (Route.bLoop ? Route.Length() * R.Lap : 0.0) + 40.0; if (R.FinishTime < 0) { R.Progress = std::min(R.Progress, Cap); }
	}
	if (Racers[U(Player)].FinishTime >= 0) { Phase = RacePhase::Finished; }
}
std::vector<int> RaceSession::Order() const
{
	std::vector<int> O(Racers.size()); std::iota(O.begin(), O.end(), 0);
	std::stable_sort(O.begin(), O.end(), [&](int A, int B) { const Racer &X = Racers[U(A)], &Y = Racers[U(B)]; const bool Fx = X.FinishTime >= 0, Fy = Y.FinishTime >= 0; if (Fx != Fy) { return Fx; } return Fx ? X.FinishTime < Y.FinishTime : X.Progress > Y.Progress; });
	return O;
}
int RaceSession::Position(int I) const { const std::vector<int> O = Order(); return static_cast<int>(std::find(O.begin(), O.end(), I) - O.begin()) + 1; }
int Medal(double T, double Par) { return T <= 0 ? 0 : T <= Par * 1.12 ? 3 : T <= Par * 1.28 ? 2 : T <= Par * 1.5 ? 1 : 0; }
}
