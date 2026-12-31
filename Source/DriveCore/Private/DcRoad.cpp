#include "DcRoad.h"
#include <queue>

namespace dc
{
static constexpr double CellSize = 25.0;
int64_t RoadNetwork::Cell(double X, double Y)
{
	const int64_t A = static_cast<int64_t>(std::floor(X / CellSize)) + 100000, B = static_cast<int64_t>(std::floor(Y / CellSize)) + 100000;
	return (A << 32) | B;
}

bool RoadNetwork::Load(const Json& W, std::string* Error)
{
	const auto Fail = [&](const std::string& M) { if (Error) { *Error = "world.json: " + M; } return false; };
	Nodes.clear(); Edges.clear(); Grid.clear();
	Half = W["half"].AsNum(1000.0);
	const Json& Ns = W["nodes"]; const Json& Es = W["edges"];
	if (Ns.Size() < 2 || Es.Size() < 1) { return Fail("no roads"); }
	for (size_t I = 0; I < Ns.Size(); ++I)
	{
		RoadNode N; N.Name = Ns[I]["name"].AsStr(); N.P = {Ns[I]["p"][size_t(0)].AsNum(), Ns[I]["p"][1].AsNum(), Ns[I]["p"][2].AsNum()};
		N.bSignal = Ns[I]["signal"].AsBool(); N.bCity = Ns[I]["city"].AsBool(); Nodes.push_back(N);
	}
	for (size_t I = 0; I < Es.Size(); ++I)
	{
		const Json& J = Es[I]; RoadEdge E;
		E.A = J["a"].AsInt(-1); E.B = J["b"].AsInt(-1);
		if (E.A < 0 || E.B < 0 || E.A >= static_cast<int>(Nodes.size()) || E.B >= static_cast<int>(Nodes.size()) || E.A == E.B) { return Fail("edge " + std::to_string(I) + " has a bad node"); }
		E.Lanes = std::max(1, J["lanes"].AsInt(1)); E.LaneWidth = J["laneWidth"].AsNum(3.5); E.Side = J["side"].AsNum(1.5); E.Speed = J["speed"].AsNum(14);
		E.TrimA = J["trimA"].AsNum(9); E.TrimB = J["trimB"].AsNum(9); E.bUrban = J["urban"].AsBool(); E.Type = J["type"].AsStr(); E.bGravel = E.Type == "gravel";
		const Json& P = J["pts"];
		if (P.Size() < 2) { return Fail("edge " + std::to_string(I) + " has no shape"); }
		for (size_t K = 0; K < P.Size(); ++K)
		{
			RoadPoint R; R.P = {P[K][size_t(0)].AsNum(), P[K][1].AsNum(), P[K][2].AsNum()}; R.Camber = P[K][3].AsNum();
			if (K) { R.S = E.Pts.back().S + (R.P.XY() - E.Pts.back().P.XY()).Len(); }
			E.Pts.push_back(R);
		}
		const int Id = static_cast<int>(I);
		for (size_t K = 0; K + 1 < E.Pts.size(); ++K)
		{
			const Vec2 M = (E.Pts[K].P.XY() + E.Pts[K + 1].P.XY()) * 0.5;
			Grid[Cell(M.X, M.Y)].emplace_back(Id, static_cast<int>(K));
		}
		Nodes[static_cast<size_t>(E.A)].Arms.push_back(Id * 2); Nodes[static_cast<size_t>(E.B)].Arms.push_back(Id * 2 + 1);
		Edges.push_back(std::move(E));
	}
	return true;
}

RoadHit RoadNetwork::Nearest(const Vec2& Pos, double MaxDist) const
{
	RoadHit Best; double BestOver = 1e9;
	const int R = static_cast<int>(std::ceil(MaxDist / CellSize)) + 1;
	for (int Ring = 0; Ring <= R; ++Ring)
	{
		if (Best.Edge >= 0 && (Ring - 1) * CellSize > Best.Distance + 8.0) { break; }
		for (int I = -Ring; I <= Ring; ++I)
		{
			for (int K = -Ring; K <= Ring; ++K)
			{
				if (std::max(std::abs(I), std::abs(K)) != Ring) { continue; }
				const auto It = Grid.find(Cell(Pos.X + I * CellSize, Pos.Y + K * CellSize));
				if (It == Grid.end()) { continue; }
				for (const auto& Seg : It->second)
				{
					const RoadEdge& E = Edges[static_cast<size_t>(Seg.first)];
					const RoadPoint& A = E.Pts[static_cast<size_t>(Seg.second)]; const RoadPoint& B = E.Pts[static_cast<size_t>(Seg.second) + 1];
					const Vec2 D = B.P.XY() - A.P.XY(); const double L2 = std::max(D.Dot(D), 1e-9);
					const double T = Clamp((Pos - A.P.XY()).Dot(D) / L2, 0.0, 1.0);
					const Vec2 C = A.P.XY() + D * T; const double Dist = (Pos - C).Len(), Over = Dist - E.HalfWidth();
					if (Dist <= MaxDist && Over < BestOver)
					{
						BestOver = Over; Best.Edge = Seg.first; Best.Distance = Dist; Best.S = Lerp(A.S, B.S, T); Best.Dir = D.Norm();
						Best.Lateral = Best.Dir.Cross(Pos - C); Best.P = {C.X, C.Y, Lerp(A.P.Z, B.P.Z, T)}; Best.bOnRoad = Over <= 0.3;
						Best.Ground = Best.bOnRoad || (E.bUrban && Over <= E.Side) ? (E.bGravel ? Surface::Gravel : Surface::DryAsphalt) : (Over <= E.Side ? Surface::Gravel : Surface::Grass);
					}
				}
			}
		}
	}
	return Best;
}

Surface RoadNetwork::SurfaceAt(const Vec2& Pos, double Wetness) const
{
	const RoadHit H = Nearest(Pos, 30.0);
	const Surface S = H.Edge < 0 ? Surface::Grass : H.Ground;
	return S == Surface::DryAsphalt && Wetness > 0.35 ? Surface::WetAsphalt : S;
}

int RoadNetwork::EdgeBetween(int A, int B) const
{
	if (A < 0 || A >= static_cast<int>(Nodes.size())) { return -1; }
	for (const int Arm : Nodes[static_cast<size_t>(A)].Arms)
	{
		const RoadEdge& E = Edges[static_cast<size_t>(Arm / 2)];
		if ((E.A == A && E.B == B) || (E.B == A && E.A == B)) { return Arm / 2; }
	}
	return -1;
}
int RoadNetwork::NodeByName(const std::string& Name) const
{
	for (size_t I = 0; I < Nodes.size(); ++I) { if (Nodes[I].Name == Name) { return static_cast<int>(I); } }
	return -1;
}
int RoadNetwork::NearestNode(const Vec2& Pos) const
{
	int Best = -1; double D = 1e18;
	for (size_t I = 0; I < Nodes.size(); ++I) { const double L = (Nodes[I].P.XY() - Pos).Len(); if (L < D) { D = L; Best = static_cast<int>(I); } }
	return Best;
}

std::vector<int> RoadNetwork::Route(int From, int To) const
{
	const int N = static_cast<int>(Nodes.size());
	if (From < 0 || To < 0 || From >= N || To >= N) { return {}; }
	std::vector<double> Cost(static_cast<size_t>(N), 1e18); std::vector<int> Prev(static_cast<size_t>(N), -1);
	using Item = std::pair<double, int>; std::priority_queue<Item, std::vector<Item>, std::greater<Item>> Q;
	Cost[static_cast<size_t>(From)] = 0; Q.push({0.0, From});
	while (!Q.empty())
	{
		const Item Top = Q.top(); Q.pop();
		if (Top.second == To) { break; }
		if (Top.first > Cost[static_cast<size_t>(Top.second)]) { continue; }
		for (const int Arm : Nodes[static_cast<size_t>(Top.second)].Arms)
		{
			const RoadEdge& E = Edges[static_cast<size_t>(Arm / 2)]; const int V = Arm % 2 ? E.A : E.B;
			const double C = Top.first + E.Length() / E.Speed + 2.0;
			if (C < Cost[static_cast<size_t>(V)]) { Cost[static_cast<size_t>(V)] = C; Prev[static_cast<size_t>(V)] = Top.second; Q.push({C, V}); }
		}
	}
	if (From != To && Prev[static_cast<size_t>(To)] < 0) { return {}; }
	std::vector<int> Out; for (int V = To; V >= 0; V = Prev[static_cast<size_t>(V)]) { Out.push_back(V); }
	std::reverse(Out.begin(), Out.end());
	return Out;
}

void Path::Add(const Vec3& V, double H)
{
	if (!P.empty()) { const double D = (V.XY() - P.back().XY()).Len(); if (D < 0.05) { return; } S.push_back(S.back() + D); }
	else { S.push_back(0.0); }
	P.push_back(V); HalfWidth.push_back(H);
}

static size_t SegmentOf(const std::vector<double>& S, double D)
{
	const auto It = std::upper_bound(S.begin(), S.end(), D);
	const size_t I = It == S.begin() ? 0 : static_cast<size_t>(It - S.begin()) - 1;
	return std::min(I, S.size() - 2);
}

Vec3 Path::At(double D, Vec2* Dir) const
{
	if (P.size() < 2) { if (Dir) { *Dir = {1, 0}; } return P.empty() ? Vec3() : P[0]; }
	if (bLoop) { D = std::fmod(D, Length()); if (D < 0) { D += Length(); } }
	D = Clamp(D, 0.0, Length());
	const size_t I = SegmentOf(S, D); const double T = (D - S[I]) / std::max(S[I + 1] - S[I], 1e-9);
	if (Dir) { *Dir = (P[I + 1].XY() - P[I].XY()).Norm(); }
	return P[I] + (P[I + 1] - P[I]) * T;
}
double Path::WidthAt(double D) const
{
	if (P.size() < 2) { return 4.0; }
	if (bLoop) { D = std::fmod(D, Length()); if (D < 0) { D += Length(); } }
	return HalfWidth[SegmentOf(S, Clamp(D, 0.0, Length()))];
}
double Path::Project(const Vec2& Pos, double Hint, double Window, double* Lateral) const
{
	if (P.size() < 2) { return 0.0; }
	double Best = 1e18, Out = Hint; const double L = Length(); const size_t N = P.size() - 1;
	const double Lo = Hint - Window, Hi = Hint + Window;
	const auto Try = [&](size_t I, double Shift)
	{
		const Vec2 A = P[I].XY(), D = P[I + 1].XY() - A; const double T = Clamp((Pos - A).Dot(D) / std::max(D.Dot(D), 1e-9), 0.0, 1.0);
		const Vec2 C = A + D * T; const double Dist = (Pos - C).Len();
		if (Dist < Best) { Best = Dist; Out = Lerp(S[I], S[I + 1], T) + Shift; if (Lateral) { *Lateral = D.Norm().Cross(Pos - C); } }
	};
	for (int Wrap = bLoop ? -1 : 0; Wrap <= (bLoop ? 1 : 0); ++Wrap)
	{
		const double Shift = Wrap * L + (bLoop ? std::floor(Hint / L) * L : 0.0);
		if (Hi - Shift < 0.0 || Lo - Shift > L) { continue; }
		for (size_t I = SegmentOf(S, Clamp(Lo - Shift, 0.0, L)); I < N && S[I] <= Hi - Shift; ++I) { Try(I, Shift); }
	}
	return Out;
}

bool RoadNetwork::MakePath(const std::vector<int>& L, bool bLoop, Path& Out) const
{
	Out = Path(); Out.bLoop = bLoop;
	for (size_t I = 0; I + 1 < L.size(); ++I)
	{
		const int Id = EdgeBetween(L[I], L[I + 1]);
		if (Id < 0) { return false; }
		const RoadEdge& E = Edges[static_cast<size_t>(Id)]; const bool bFwd = E.A == L[I]; const size_t N = E.Pts.size();
		// Skip the first and last few metres so the line rounds junction corners instead of hitting the node dead centre.
		const double Cut0 = I == 0 && !bLoop ? 0.0 : (bFwd ? E.TrimA : E.TrimB) * 0.85, Cut1 = I + 2 == L.size() && !bLoop ? 0.0 : (bFwd ? E.TrimB : E.TrimA) * 0.85;
		std::vector<Vec3> Part;
		for (size_t K = 0; K < N; ++K)
		{
			const RoadPoint& R = E.Pts[bFwd ? K : N - 1 - K]; const double D = bFwd ? R.S : E.Length() - R.S;
			if (D >= Cut0 && D <= E.Length() - Cut1) { Part.push_back(R.P); }
		}
		if (!Out.P.empty() && Part.size() > 1)
		{   // Quadratic corner through the node.
			const Vec3 A = Out.P.back(), B = Nodes[static_cast<size_t>(L[I])].P, C = Part.front();
			for (int K = 1; K < 8; ++K) { const double T = K / 8.0; Out.Add(A * ((1 - T) * (1 - T)) + B * (2 * T * (1 - T)) + C * (T * T), std::min(E.HalfWidth(), Out.HalfWidth.back())); }
		}
		for (const Vec3& V : Part) { Out.Add(V, E.HalfWidth()); }
	}
	if (Out.P.size() < 2) { return false; }
	if (bLoop)
	{
		if (L.front() != L.back()) { return false; }
		const Vec3 A = Out.P.back(), B = Nodes[static_cast<size_t>(L[0])].P, C = Out.P.front(); const double H = Out.HalfWidth.front();
		for (int K = 1; K <= 8; ++K) { const double T = K / 8.0; Out.Add(A * ((1 - T) * (1 - T)) + B * (2 * T * (1 - T)) + C * (T * T), H); }
	}
	return true;
}

Path RoadNetwork::Guide(const Vec2& From, int To) const
{
	Path Out; const RoadHit H = Nearest(From, 200.0);
	if (H.Edge < 0) { return Out; }
	const RoadEdge& E = Edges[static_cast<size_t>(H.Edge)];
	const std::vector<int> RA = Route(E.A, To), RB = Route(E.B, To);
	const auto Cost = [&](const std::vector<int>& R, double Lead) { double C = Lead; if (R.empty()) { return 1e18; } for (size_t I = 0; I + 1 < R.size(); ++I) { const RoadEdge& X = Edges[static_cast<size_t>(EdgeBetween(R[I], R[I + 1]))]; C += X.Length() / X.Speed + 2.0; } return C; };
	const bool bA = Cost(RA, H.S / E.Speed) <= Cost(RB, (E.Length() - H.S) / E.Speed);
	const std::vector<int>& R = bA ? RA : RB;
	Out.Add(H.P, E.HalfWidth());
	if (bA) { for (size_t K = E.Pts.size(); K-- > 0;) { if (E.Pts[K].S < H.S) { Out.Add(E.Pts[K].P, E.HalfWidth()); } } }
	else { for (const RoadPoint& P : E.Pts) { if (P.S > H.S) { Out.Add(P.P, E.HalfWidth()); } } }
	for (size_t I = 0; I + 1 < R.size(); ++I)
	{
		const RoadEdge& X = Edges[static_cast<size_t>(EdgeBetween(R[I], R[I + 1]))]; const bool bFwd = X.A == R[I];
		for (size_t K = 0; K < X.Pts.size(); ++K) { Out.Add(X.Pts[bFwd ? K : X.Pts.size() - 1 - K].P, X.HalfWidth()); }
	}
	return Out;
}
}
