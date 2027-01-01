// Milestone 4 gate (logic): 50 cars obey lanes and lights for 10 simulated minutes, several seeds.
#include "DcTraffic.h"
#include "Test.h"
#include <map>
using namespace dc;

static bool Overlap(const TrafficCar& A, const TrafficCar& B)
{   // Oriented boxes, separating axis test.
	const Vec2 D = B.P.XY() - A.P.XY(); if (D.Len() > 6.5) { return false; }
	const Vec2 Ax[4] = {A.Dir, A.Dir.Right(), B.Dir, B.Dir.Right()};
	for (const Vec2& N : Ax)
	{
		const double Ra = A.Length * .5 * std::fabs(N.Dot(A.Dir)) + A.Width * .5 * std::fabs(N.Dot(A.Dir.Right())), Rb = B.Length * .5 * std::fabs(N.Dot(B.Dir)) + B.Width * .5 * std::fabs(N.Dot(B.Dir.Right()));
		if (std::fabs(D.Dot(N)) > Ra + Rb) { return false; }
	}
	return true;
}

int main()
{
	Json W; std::string Err; RoadNetwork Net;
	CHECK(Json::Parse(ReadAll("Content/Data/world.json"), W, &Err) && Net.Load(W, &Err), "%s", Err.c_str());
	for (int Run = 0; Run < 6; ++Run)
	{
		const int Count = Run < 4 ? 50 : 150;                      // last two runs: three times the required load
		TrafficSim Sim; Sim.Build(Net);
		CHECK(Sim.Spawn(Count, 100 + static_cast<uint64_t>(Run), Vec2(-300, -100), Count > 50 ? 700 : 0) == Count, "could not place %d cars", Count);
		int Red = 0, Hits = 0, Jumps = 0, Off = 0, Fast = 0, WrongWay = 0, Crossings = 0, Lefts = 0; double Dist = 0, MaxStill = 0, Hard = 0;
		std::vector<double> Still(Sim.Cars.size(), 0); std::vector<Vec3> Last; for (const auto& C : Sim.Cars) { Last.push_back(C.P); }
		std::vector<int> LastLane; for (const auto& C : Sim.Cars) { LastLane.push_back(C.Lane); }
		const double Dt = 1.0 / 30.0; const int Steps = 600 * 30; std::map<std::pair<int, int>, int> Touch;
		for (int S = 0; S < Steps; ++S)
		{
			Sim.Step(Dt);
			for (size_t I = 0; I < Sim.Cars.size(); ++I)
			{
				const TrafficCar& C = Sim.Cars[I]; const Lane& L = Sim.Lanes[static_cast<size_t>(C.Lane)];
				if (C.Lane != LastLane[I] && L.bConnector) { ++Crossings; Lefts += L.Turn < -0.7; Red += Sim.Signal(L.Node, L.Arm) == Light::Red; CHECK(L.From == LastLane[I], "car skipped a lane"); }
				LastLane[I] = C.Lane;
				const double Moved = (C.P.XY() - Last[I].XY()).Len(); Jumps += Moved > C.V * Dt + 0.25; Dist += Moved; Last[I] = C.P;
				Still[I] = C.V < 0.2 ? Still[I] + Dt : 0; MaxStill = std::max(MaxStill, Still[I]); Hard = std::max(Hard, -C.A);
				if (!L.bConnector)
				{   // Measured against the road, not the lane we think we are in.
					const RoadHit H = Net.Nearest(C.P.XY()); const RoadEdge& E = Net.Edges[static_cast<size_t>(H.Edge)];
					const double Lat = H.Lateral * (H.Dir.Dot(C.Dir) < 0 ? -1 : 1); const double Ln = Lat / E.LaneWidth, Frac = std::fabs(Ln - std::floor(Ln) - 0.5) * E.LaneWidth;
					Off += Frac > 0.45 || !H.bOnRoad; WrongWay += Lat < 0; Fast += C.V > E.Speed * 1.05;
				}
			}
			if (S % 6 == 0) { for (size_t I = 0; I < Sim.Cars.size(); ++I) { for (size_t K = I + 1; K < Sim.Cars.size(); ++K) { if (Overlap(Sim.Cars[I], Sim.Cars[K])) { ++Hits; if (!Touch[{static_cast<int>(I), static_cast<int>(K)}]++ && Touch.size() < 4) { const auto &A = Sim.Cars[I], &B = Sim.Cars[K]; std::printf("  overlap t=%.1f lanes %d/%d conn %d/%d s %.1f/%.1f v %.1f/%.1f tail %d/%d\n", Sim.Time, A.Lane, B.Lane, Sim.Lanes[static_cast<size_t>(A.Lane)].bConnector, Sim.Lanes[static_cast<size_t>(B.Lane)].bConnector, A.S, B.S, A.V, B.V, A.Tail, B.Tail); } } } } }
		}
		std::printf("run %d: %d cars, %.0f km driven, mean %.0f km/h, %d junctions crossed (%d lefts), longest wait %.0f s, hardest stop %.1f m/s2 | red %d overlaps %d jumps %d off-lane %d wrong-way %d speeding %d\n", Run, Count, Dist / 1000, Dist / 600 / Count * 3.6, Crossings, Lefts, MaxStill, Hard, Red, Hits, Jumps, Off, WrongWay, Fast);
		CHECK(Red == 0, "%d red lights run", Red); CHECK(Hits == 0, "%d overlaps", Hits); CHECK(Jumps == 0, "%d teleports", Jumps); CHECK(Off == 0, "%d off-lane samples", Off);
		CHECK(WrongWay == 0, "%d wrong-way samples", WrongWay); CHECK(Fast == 0, "%d speeding samples", Fast); CHECK(MaxStill < (Count > 50 ? 180 : 90), "car stuck for %.0f s", MaxStill); CHECK(Dist / 600 / Count > (Count > 50 ? 3 : 5), "traffic barely moves");
	}
	{   // Cars brake for a stopped player, then drive on; recycling keeps cars near the viewer without overlaps.
		TrafficSim Sim; Sim.Build(Net); Sim.Spawn(1, 5); TrafficCar& C = Sim.Cars[0]; const Lane& L = Sim.Lanes[static_cast<size_t>(C.Lane)]; C.S = 20; const double At = 60; size_t K = 0; while (L.S[K] < At) { ++K; }
		std::vector<Obstacle> O(1); O[0].P = L.P[K].XY(); O[0].Radius = 1.5; double MinD = 1e9; for (int I = 0; I < 600; ++I) { Sim.Step(1 / 30.0, O); MinD = std::min(MinD, (C.P.XY() - O[0].P).Len()); }
		CHECK(C.V < 0.3 && MinD > 3.0, "did not stop for obstacle: v %.1f, closest %.1f m", C.V, MinD); for (int I = 0; I < 300; ++I) { Sim.Step(1 / 30.0); } CHECK(C.V > 2 || C.Lane != -1, "never drove on");
		TrafficSim R; R.Build(Net); R.Spawn(50, 9); Vec2 View(-800, -500); int Moved = 0, Bad = 0;
		for (int I = 0; I < 9000; ++I) { View = View + Vec2(0.15, 0.09); if (I % 15 == 0) { Moved += R.Recycle(View, 180, 450); } R.Step(1 / 30.0); for (size_t A = 0; A < R.Cars.size(); ++A) { for (size_t B = A + 1; B < R.Cars.size(); ++B) { Bad += Overlap(R.Cars[A], R.Cars[B]); } } }
		int Near = 0; for (const auto& T : R.Cars) { Near += (T.P.XY() - View).Len() < 520; } CHECK(Moved > 20 && Bad == 0 && Near > 40, "recycle: moved %d, overlaps %d, near %d", Moved, Bad, Near);
	}
	TEST_MAIN_END;
}
