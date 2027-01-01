#include "DcTraffic.h"

namespace dc
{
static constexpr double GreenTime = 11.0, AmberTime = 3.0, AllRed = 2.5;
static constexpr double CycleSlot = GreenTime + AmberTime + AllRed;
static size_t U(int I) { return static_cast<size_t>(I); }

static void Finish(Lane& L, double LatAccel)
{
	L.S.assign(1, 0.0);
	for (size_t I = 1; I < L.P.size(); ++I) { L.S.push_back(L.S.back() + (L.P[I].XY() - L.P[I - 1].XY()).Len()); }
	L.VMax.assign(L.P.size(), L.Speed);
	for (size_t I = 1; I + 1 < L.P.size(); ++I)
	{
		const Vec2 A = (L.P[I].XY() - L.P[I - 1].XY()), B = (L.P[I + 1].XY() - L.P[I].XY());
		const double K = std::fabs(WrapAngle(std::atan2(B.Y, B.X) - std::atan2(A.Y, A.X))) / std::max(0.5 * (A.Len() + B.Len()), 0.1);
		L.VMax[I] = std::min(L.Speed, std::sqrt(LatAccel / std::max(K, 1e-5)));
	}
	if (L.bConnector) { double M = L.Speed; for (const double V : L.VMax) { M = std::min(M, V); } for (double& V : L.VMax) { V = std::max(M, 4.0); } }
	for (size_t I = L.P.size() - 1; I-- > 0;) { L.VMax[I] = std::min(L.VMax[I], std::sqrt(L.VMax[I + 1] * L.VMax[I + 1] + 2.0 * 2.0 * (L.S[I + 1] - L.S[I]))); }
}

void TrafficSim::Build(const RoadNetwork& Net)
{
	Lanes.clear(); Cars.clear(); Phases.assign(Net.Nodes.size(), Phase()); NodeConnectors.assign(Net.Nodes.size(), {}); Time = 0;
	std::vector<std::vector<std::vector<int>>> In(Net.Nodes.size()), Out(Net.Nodes.size());   // [node][arm][lane, inner first]
	for (size_t N = 0; N < Net.Nodes.size(); ++N) { In[N].resize(Net.Nodes[N].Arms.size()); Out[N].resize(Net.Nodes[N].Arms.size()); }
	const auto ArmIndex = [&](int Node, int Arm) { const auto& A = Net.Nodes[U(Node)].Arms; return static_cast<int>(std::find(A.begin(), A.end(), Arm) - A.begin()); };
	for (size_t E = 0; E < Net.Edges.size(); ++E)
	{
		const RoadEdge& R = Net.Edges[E]; const int Id = static_cast<int>(E);
		for (int Dir = 0; Dir < 2; ++Dir)
		{
			const int ToNode = Dir ? R.A : R.B, FromNode = Dir ? R.B : R.A;
			for (int L = 0; L < R.Lanes; ++L)
			{
				Lane N; N.Speed = R.Speed * 0.92; N.Edge = Id; N.Node = ToNode; N.Arm = ArmIndex(ToNode, Id * 2 + (Dir ? 0 : 1));
				const double Off = (L + 0.5) * R.LaneWidth;
				const size_t Cnt = R.Pts.size();
				const auto Add = [&](const Vec3& P, Vec2 T) { const Vec2 Rt = T.Right(); N.P.push_back({P.X + Rt.X * Off, P.Y + Rt.Y * Off, P.Z}); };
				const double S0 = Dir ? R.TrimB : R.TrimA, S1 = R.Length() - (Dir ? R.TrimA : R.TrimB);
				const auto Sample = [&](double D)
				{
					const double S = Dir ? R.Length() - D : D; size_t K = 0; while (K + 2 < Cnt && R.Pts[K + 1].S < S) { ++K; }
					const double T = Clamp((S - R.Pts[K].S) / std::max(R.Pts[K + 1].S - R.Pts[K].S, 1e-9), 0.0, 1.0);
					const Vec2 T0 = (R.Pts[std::min(K + 1, Cnt - 1)].P.XY() - R.Pts[K ? K - 1 : 0].P.XY()).Norm(), T1 = (R.Pts[std::min(K + 2, Cnt - 1)].P.XY() - R.Pts[K].P.XY()).Norm();
					const Vec2 Tan = (T0 * (1 - T) + T1 * T).Norm();
					Add(R.Pts[K].P + (R.Pts[K + 1].P - R.Pts[K].P) * T, Dir ? Tan * -1.0 : Tan);
				};
				const int M = std::max(2, static_cast<int>((S1 - S0) / 4.0));
				for (int K = 0; K <= M; ++K) { Sample(Lerp(S0, S1, static_cast<double>(K) / M)); }
				Finish(N, 2.6);
				const int LaneId = static_cast<int>(Lanes.size()); Lanes.push_back(N);
				In[U(ToNode)][U(N.Arm)].push_back(LaneId); Out[U(FromNode)][U(ArmIndex(FromNode, Id * 2 + (Dir ? 1 : 0)))].push_back(LaneId);
			}
		}
	}
	FirstConnector = static_cast<int>(Lanes.size());
	const auto EndDir = [&](int L) { const Lane& A = Lanes[U(L)]; return (A.P.back().XY() - A.P[A.P.size() - 2].XY()).Norm(); };
	const auto StartDir = [&](int L) { const Lane& A = Lanes[U(L)]; return (A.P[1].XY() - A.P[0].XY()).Norm(); };
	for (size_t N = 0; N < Net.Nodes.size(); ++N)
	{
		const int Arms = static_cast<int>(Net.Nodes[N].Arms.size());
		for (int A = 0; A < Arms; ++A)
		{
			const auto& Inbound = In[N][U(A)]; const int Count = static_cast<int>(Inbound.size());
			for (int Pass = 0; Pass < 2; ++Pass)              // second pass: lanes left without any exit take every exit
			{
				for (int L = 0; L < Count; ++L)
				{
					const int F = Inbound[U(L)];
					if (Pass == 1 && !Lanes[U(F)].Next.empty()) { continue; }
					for (int B = 0; B < Arms; ++B)
					{
						if (B == A) { continue; }
						const auto& Outbound = Out[N][U(B)]; const int OC = static_cast<int>(Outbound.size());
						const Vec2 D0 = EndDir(F), D1 = StartDir(Outbound[0]); const double Turn = std::atan2(D0.Cross(D1), D0.Dot(D1));
						const bool bLeft = Turn < -0.7, bRight = Turn > 0.7;
						if (Pass == 0 && Count > 1 && ((bLeft && L != 0) || (bRight && L != Count - 1))) { continue; }
						const int T = Outbound[U(bLeft ? 0 : bRight ? OC - 1 : std::min(L, OC - 1))];
						Lane C; C.bConnector = true; C.From = F; C.To = T; C.Turn = Turn; C.Node = static_cast<int>(N); C.Arm = A; C.Speed = std::min(Lanes[U(F)].Speed, Lanes[U(T)].Speed);
						const Vec3 P0 = Lanes[U(F)].P.back(), P3 = Lanes[U(T)].P.front(); const double H = (P3.XY() - P0.XY()).Len() * 0.38; const Vec2 E1 = StartDir(T);
						const Vec3 P1{P0.X + D0.X * H, P0.Y + D0.Y * H, P0.Z}, P2{P3.X - E1.X * H, P3.Y - E1.Y * H, P3.Z};
						for (int K = 0; K <= 14; ++K) { const double t = K / 14.0, u = 1 - t; C.P.push_back(P0 * (u * u * u) + P1 * (3 * u * u * t) + P2 * (3 * u * t * t) + P3 * (t * t * t)); }
						Finish(C, 2.6);
						const int Id = static_cast<int>(Lanes.size()); Lanes.push_back(C); Lanes[U(F)].Next.push_back(Id); NodeConnectors[N].push_back(Id);
					}
				}
			}
		}
		const auto& Cs = NodeConnectors[N];
		for (size_t I = 0; I < Cs.size(); ++I)
		{
			for (size_t K = I + 1; K < Cs.size(); ++K)
			{
				Lane& A = Lanes[U(Cs[I])]; Lane& B = Lanes[U(Cs[K])];
				if (A.From == B.From) { continue; }              // same queue: handled by car following
				double D = 1e9; for (const Vec3& P : A.P) { for (const Vec3& Q : B.P) { D = std::min(D, (P.XY() - Q.XY()).Len()); } }
				if (D < 2.9) { A.Conflicts.push_back(Cs[K]); B.Conflicts.push_back(Cs[I]); }
			}
		}
		if (Net.Nodes[N].bSignal)
		{   // Opposite arms share a green; anything else gets its own.
			Phase& Ph = Phases[N]; Ph.OfArm.assign(U(Arms), -1); Ph.Offset = Net.Nodes[N].P.X * 0.031 + Net.Nodes[N].P.Y * 0.047;
			for (int A = 0; A < Arms; ++A)
			{
				if (Ph.OfArm[U(A)] >= 0 || In[N][U(A)].empty()) { continue; }
				Ph.OfArm[U(A)] = Ph.Count;
				for (int B = A + 1; B < Arms; ++B) { if (Ph.OfArm[U(B)] < 0 && !In[N][U(B)].empty() && EndDir(In[N][U(A)][0]).Dot(EndDir(In[N][U(B)][0])) < -0.87) { Ph.OfArm[U(B)] = Ph.Count; break; } }
				++Ph.Count;
			}
		}
	}
}

Light TrafficSim::Signal(int Node, int Arm) const
{
	const Phase& P = Phases[U(Node)];
	if (P.Count < 2 || Arm < 0) { return Light::Green; }
	const double Cycle = CycleSlot * P.Count; double T = std::fmod(Time + P.Offset, Cycle); if (T < 0) { T += Cycle; }
	if (static_cast<int>(T / CycleSlot) != P.OfArm[U(Arm)]) { return Light::Red; }
	T = std::fmod(T, CycleSlot);
	return T < GreenTime ? Light::Green : (T < GreenTime + AmberTime ? Light::Amber : Light::Red);
}

void TrafficSim::Place(TrafficCar& C) const
{
	const Lane& L = Lanes[U(C.Lane)]; size_t I = static_cast<size_t>(std::upper_bound(L.S.begin(), L.S.end(), C.S) - L.S.begin()); I = std::min(std::max<size_t>(I, 1), L.S.size() - 1) - 1;
	const double T = Clamp((C.S - L.S[I]) / std::max(L.S[I + 1] - L.S[I], 1e-9), 0.0, 1.0);
	C.P = L.P[I] + (L.P[I + 1] - L.P[I]) * T;
	const auto Tan = [&](size_t K) { const size_t A = K ? K - 1 : 0, B = std::min(K + 1, L.P.size() - 1); return (L.P[B].XY() - L.P[A].XY()).Norm(); };
	C.Dir = (Tan(I) * (1 - T) + Tan(I + 1) * T).Norm();
	C.Pitch = std::atan2(L.P[I + 1].Z - L.P[I].Z, std::max(L.S[I + 1] - L.S[I], 1e-6));
}

void TrafficSim::ChooseNext(TrafficCar& C)
{
	const Lane& L = Lanes[U(C.Lane)]; double Sum = 0;
	const auto Weight = [&](int N) { return std::fabs(Lanes[U(N)].Turn) < 0.7 ? 2.2 : 1.0; };
	for (const int N : L.Next) { Sum += Weight(N); }
	double R = Random.Unit() * Sum; C.Next = L.Next.empty() ? -1 : L.Next.back();
	for (const int N : L.Next) { R -= Weight(N); if (R <= 0) { C.Next = N; break; } }
}

bool TrafficSim::TryPlace(TrafficCar& C, int Id, const Vec2& Around, double MinDist, double MaxDist)
{
	for (int Try = 0; Try < 60; ++Try)
	{
		const int L = Random.Index(FirstConnector); Lane& Ln = Lanes[U(L)];
		if (Ln.Length() < 24.0) { continue; }
		C.Lane = L; C.S = Random.Range(8.0, Ln.Length() - 10.0); Place(C);
		const double D = (C.P.XY() - Around).Len();
		if (MaxDist > 0 && (D > MaxDist || D < MinDist)) { continue; }
		bool bFree = true; for (const int O : Ln.Cars) { bFree &= std::fabs(Cars[U(O)].S - C.S) > 14.0; }
		if (!bFree) { continue; }
		// No car may still be turning into the start of this lane when we appear there.
		if (C.S < 22.0) { continue; }
		C.V = Ln.Speed * 0.6; C.Tail = -1; C.bGranted = false; C.Waited = 0; ChooseNext(C); Ln.Cars.push_back(Id);
		return true;
	}
	C.Lane = -1;
	return false;
}

int TrafficSim::Spawn(int Count, uint64_t Seed, Vec2 Around, double MaxDist)
{
	Random = Rng(Seed); int Made = 0;
	for (int I = 0; I < Count; ++I)
	{
		TrafficCar C; C.Eager = Random.Range(0.88, 1.04); C.Model = Random.Index(8); C.Paint = Random.Index(12); C.Length = 4.6; C.Width = 1.9;
		if (TryPlace(C, static_cast<int>(Cars.size()), Around, 0.0, MaxDist)) { Cars.push_back(C); ++Made; }
	}
	return Made;
}

int TrafficSim::Recycle(const Vec2& Viewer, double MinDist, double MaxDist)
{
	int Moved = 0;
	for (size_t I = 0; I < Cars.size(); ++I)
	{
		TrafficCar& C = Cars[I];
		if (Lanes[U(C.Lane)].bConnector || C.Tail >= 0 || (C.P.XY() - Viewer).Len() <= MaxDist) { continue; }
		const TrafficCar Old = C; auto& List = Lanes[U(C.Lane)].Cars; List.erase(std::find(List.begin(), List.end(), static_cast<int>(I)));
		if (TryPlace(C, static_cast<int>(I), Viewer, MinDist, MaxDist)) { ++Moved; }
		else { C = Old; Lanes[U(C.Lane)].Cars.push_back(static_cast<int>(I)); }
	}
	return Moved;
}

double TrafficSim::GapAhead(int Me, double& LeadV) const
{
	const TrafficCar& C = Cars[U(Me)]; const Lane& L = Lanes[U(C.Lane)]; double Best = 1e9; LeadV = 0;
	const auto Scan = [&](const Lane& Ln, double Base, double MinS)
	{
		for (const int O : Ln.Cars)
		{
			const TrafficCar& T = Cars[U(O)];
			if (O == Me || T.S <= MinS) { continue; }
			const double G = Base + T.S - 0.5 * (T.Length + C.Length);
			if (G < Best) { Best = G; LeadV = T.V; }
		}
	};
	Scan(L, -C.S, C.S);
	if (L.bConnector)
	{   // Cars from the same queue taking another exit still matter until the paths split.
		for (const int Sib : Lanes[U(L.From)].Next) { if (Sib != C.Lane && C.S < 9.0) { for (const int O : Lanes[U(Sib)].Cars) { const TrafficCar& T = Cars[U(O)]; if (T.S > C.S && T.S < 12.0) { const double G = T.S - C.S - 0.5 * (T.Length + C.Length); if (G < Best) { Best = G; LeadV = T.V; } } } } }
		Scan(Lanes[U(L.To)], L.Length() - C.S, -1.0);
	}
	else if (C.Next >= 0 && L.Length() - C.S < 70.0)
	{
		const double Base = L.Length() - C.S;
		for (const int Sib : L.Next) { const Lane& X = Lanes[U(Sib)]; for (const int O : X.Cars) { const TrafficCar& T = Cars[U(O)]; if (Sib == C.Next || T.S < 12.0) { const double G = Base + T.S - 0.5 * (T.Length + C.Length); if (G < Best) { Best = G; LeadV = T.V; } } } }
		Scan(Lanes[U(Lanes[U(C.Next)].To)], Base + Lanes[U(C.Next)].Length(), -1.0);
	}
	return Best;
}

bool TrafficSim::MayEnter(const TrafficCar& C, double Dist) const
{
	const Lane& Conn = Lanes[U(C.Next)];
	const Light Li = Signal(Conn.Node, Conn.Arm);
	const bool bCanStop = C.V * C.V / (2.0 * 3.4) < Dist;
	if (Li != Light::Green && (bCanStop || C.V < 3.0)) { return false; }   // creeping over on amber would finish on red
	if (Li == Light::Red) { return false; }
	const auto Busy = [&](int K) { return !Lanes[U(K)].Cars.empty(); };
	for (const int K : Conn.Conflicts) { if (Busy(K)) { return false; } }
	for (const int K : NodeConnectors[U(Conn.Node)])
	{   // Reservations and tails on crossing paths.
		if (std::find(Conn.Conflicts.begin(), Conn.Conflicts.end(), K) == Conn.Conflicts.end()) { continue; }
		for (const int O : Lanes[U(Lanes[U(K)].From)].Cars) { const TrafficCar& T = Cars[U(O)]; if (&T != &C && T.bGranted && T.Next == K) { return false; } }
		for (const int O : Lanes[U(Lanes[U(K)].To)].Cars) { if (Cars[U(O)].Tail == K) { return false; } }
	}
	if (Phases[U(Conn.Node)].Count >= 2 && Conn.Turn < -0.7 && C.Waited < 14.0)
	{   // Unprotected left: give way to oncoming traffic that will reach the junction within about 3.5 s.
		for (const int K : Conn.Conflicts)
		{
			const Lane& X = Lanes[U(K)];
			if (Signal(X.Node, X.Arm) != Light::Green || X.Turn < -0.7) { continue; }
			for (const int O : Lanes[U(X.From)].Cars) { const TrafficCar& T = Cars[U(O)]; if (T.Next == K && Lanes[U(X.From)].Length() - T.S < std::max(9.0, T.V * 3.5)) { return false; } }
		}
	}
	// Keep the junction clear: only enter if there is room to leave it.
	const Lane& Exit = Lanes[U(Conn.To)]; double Room = Exit.Length();
	for (const int O : Exit.Cars) { const TrafficCar& T = Cars[U(O)]; Room = std::min(Room, T.S - T.Length * 0.5 + (T.V > 3.0 ? T.V * 2.0 : 0.0)); }
	for (const int K : NodeConnectors[U(Conn.Node)]) { if (Lanes[U(K)].To == Conn.To) { Room -= 7.0 * static_cast<double>(Lanes[U(K)].Cars.size()); } }
	return Room > C.Length + 2.5;
}

void TrafficSim::Step(double Dt, const std::vector<Obstacle>& Obstacles)
{
	Time += Dt;
	for (size_t I = 0; I < Cars.size(); ++I)
	{
		TrafficCar& C = Cars[I]; const Lane& L = Lanes[U(C.Lane)];
		size_t K = static_cast<size_t>(std::upper_bound(L.S.begin(), L.S.end(), C.S) - L.S.begin()); K = std::min(K, L.S.size() - 1);
		double Want = std::min(L.VMax[K], L.VMax[K ? K - 1 : 0]) * C.Eager, LeadV = 0, Gap = GapAhead(static_cast<int>(I), LeadV);
		if (!L.bConnector && C.Next >= 0)
		{
			const double ToEnd = L.Length() - C.S, Dist = ToEnd - C.Length * 0.5 - 0.6; const double Vc = Lanes[U(C.Next)].VMax[0];
			Want = std::min(Want, std::sqrt(Vc * Vc + 2.0 * 2.0 * std::max(ToEnd, 0.0)));
			if (Dist < std::max(14.0, C.V * C.V / 5.0 + 8.0))
			{
				if (Dist > -0.6 || !C.bGranted) { C.bGranted = MayEnter(C, Dist); }
				C.Waited = C.bGranted ? 0.0 : C.Waited + (C.V < 0.5 ? Dt : 0.0);
				if (!C.bGranted && Dist < Gap) { Gap = Dist; LeadV = 0; }
			}
		}
		for (const Obstacle& O : Obstacles)
		{
			const Vec2 D = O.P - C.P.XY(); const double F = D.Dot(C.Dir), Lt = std::fabs(C.Dir.Cross(D));
			if (F > 0 && F < 45 && Lt < O.Radius + C.Width * 0.5 + 0.25) { const double G = F - O.Radius - C.Length * 0.5; if (G < Gap) { Gap = G; LeadV = O.V.Dot(C.Dir); } }
		}
		// Intelligent Driver Model.
		const double Am = 1.9, B = 2.4, S0 = 2.0, T = 1.25;
		const double Star = S0 + std::max(0.0, C.V * T + C.V * (C.V - LeadV) / (2.0 * std::sqrt(Am * B)));
		const double Free = C.V <= Want ? 1.0 - std::pow(C.V / std::max(Want, 0.5), 4.0) : -std::min(3.0, (C.V - Want) * 1.6);
		C.A = Clamp(Am * (Free - (Gap < 1e8 ? std::pow(Star / std::max(Gap, 0.1), 2.0) : 0.0)), -7.5, Am);
		if (Gap < 0.6 && C.V < 1.0) { C.A = -7.5; }
	}
	for (size_t I = 0; I < Cars.size(); ++I)
	{
		TrafficCar& C = Cars[I]; const double V1 = std::max(0.0, C.V + C.A * Dt); C.S += 0.5 * (C.V + V1) * Dt; C.V = V1;
		if (C.Tail >= 0 && !Lanes[U(C.Lane)].bConnector && C.S > C.Length * 0.5 + 0.8) { C.Tail = -1; }
		while (C.S > Lanes[U(C.Lane)].Length())
		{
			Lane& L = Lanes[U(C.Lane)]; const int To = L.bConnector ? L.To : C.Next;
			if (To < 0) { C.S = L.Length(); C.V = 0; break; }
			C.S -= L.Length(); L.Cars.erase(std::find(L.Cars.begin(), L.Cars.end(), static_cast<int>(I)));
			if (L.bConnector) { C.Tail = C.Lane; } else { C.bGranted = false; C.Next = -1; }
			C.Lane = To; Lanes[U(To)].Cars.push_back(static_cast<int>(I));
			if (!Lanes[U(To)].bConnector) { ChooseNext(C); }
		}
		Place(C);
	}
}
}
