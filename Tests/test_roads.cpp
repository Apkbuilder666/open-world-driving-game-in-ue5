// Milestone 2 gate (driving): the physics car drives every road both ways, and full race routes, dry and wet.
#include "DcRace.h"
#include "Test.h"
using namespace dc;

struct Run { bool bDone = false; double Time = 0, MaxOff = 0, Top = 0; int Contacts = 0; };
static CarSpec LoadCar(const char* Id) { Json J; CarSpec S; std::string E; Json::Parse(ReadAll(std::string("Content/Data/Cars/") + Id + ".json"), J, &E); CHECK(CarSpec::FromJson(J, S, &E), "%s", E.c_str()); return S; }

/** Drives Route once. MaxOff is how far the car's centre got past the asphalt edge (negative = always inside). */
static Run DriveRoute(const RoadNetwork& Net, const Path& Route, const CarSpec& Spec, double Wet, double Skill, double Start)
{
	Run Out; Out.MaxOff = -99; RaceLine Line; if (!Line.Build(Net, Route, Spec, Wet)) { return Out; }
	Vehicle V(Spec); Vec2 D; const Vec3 P = Line.Line.At(0, &D); V.Pos = P.XY(); V.Yaw = std::atan2(D.Y, D.X); V.Vel = {Start, 0}; for (WheelState& W : V.Wheels) { W.Omega = Start / Spec.WheelRadius; }
	RacerBrain B; B.Skill = Skill; const double Dt = 1.0 / 60.0, L = Line.Line.Length(); double Rp = 0;
	for (; Out.Time < 60 + L / 4.0; Out.Time += Dt)
	{
		const Vec3 A = Line.Line.At(B.Progress), C = Line.Line.At(B.Progress + 4); const double Grade = std::atan2(C.Z - A.Z, 4.0);
		if (static_cast<int>(Out.Time * 60) % 6 == 0) { V.SetSurface(Net.SurfaceAt(V.Pos, Wet)); }
		V.Step(Dt, B.Drive(Line, Spec, V.Pos, V.Yaw, V.ForwardSpeed(), Dt), Grade);
		double Lat = 0; Rp = Route.Project(V.Pos, Rp, 40, &Lat); Out.MaxOff = std::max(Out.MaxOff, std::fabs(Lat) - Route.WidthAt(Rp)); Out.Top = std::max(Out.Top, V.Speed());
		if (B.Progress > L - 4) { Out.bDone = true; break; }
	}
	return Out;
}

int main()
{
	Json W; std::string Err; RoadNetwork Net; CHECK(Json::Parse(ReadAll("Content/Data/world.json"), W, &Err) && Net.Load(W, &Err), "%s", Err.c_str());
	for (size_t A = 0; A < Net.Nodes.size(); ++A) { for (size_t B = 0; B < Net.Nodes.size(); ++B) { if (Net.Route(static_cast<int>(A), static_cast<int>(B)).empty()) { CHECK(false, "no route %zu-%zu", A, B); } } }
	const char* Drivers[] = {"kestane_vanta", "brannock_tor", "orlo_pip"};
	for (const char* Id : Drivers)
	{
		const CarSpec S = LoadCar(Id); int Ok = 0, N = 0; double Worst = -99;
		for (const RoadEdge& E : Net.Edges)
		{
			for (int Dir = 0; Dir < 2; ++Dir)
			{
				Path P; CHECK(Net.MakePath({Dir ? E.B : E.A, Dir ? E.A : E.B}, false, P), "no path"); const Run R = DriveRoute(Net, P, S, 0, 0.85, 8); ++N; Ok += R.bDone && R.MaxOff < 0; Worst = std::max(Worst, R.MaxOff);
				CHECK(R.bDone && R.MaxOff < 0, "%s: %s-%s done %d, %.1f m past the edge", Id, Net.Nodes[static_cast<size_t>(E.A)].Name.c_str(), Net.Nodes[static_cast<size_t>(E.B)].Name.c_str(), R.bDone, R.MaxOff);
			}
		}
		std::printf("%-14s drove %d of %d road directions inside the edges, closest approach %.1f m from the edge\n", Id, Ok, N, -Worst);
	}
	for (const RaceDef& D : LoadRaces(W))
	{
		Path P; CHECK(Net.MakePath(D.Nodes, D.IsLoop(), P), "%s has a gap in its route", D.Id.c_str()); CHECK(D.IsLoop() == (D.Kind == "circuit") || D.Kind == "timetrial", "%s loop mismatch", D.Id.c_str());
		for (size_t I = 0; I + 2 < D.Nodes.size(); ++I) { CHECK(D.Nodes[I] != D.Nodes[I + 2], "%s makes a U-turn at %s", D.Id.c_str(), Net.Nodes[static_cast<size_t>(D.Nodes[I + 1])].Name.c_str()); }
		if (D.IsLoop()) { CHECK(D.Nodes[1] != D.Nodes[D.Nodes.size() - 2], "%s makes a U-turn at the start", D.Id.c_str()); }
		for (const char* Id : {"kestane_vanta", "solenne_strix", "morrow_eighty"})
		{
			const CarSpec S = LoadCar(Id); RaceLine L; CHECK(L.Build(Net, P, S, 0), "line"); const Run Dry = DriveRoute(Net, P, S, 0, 0.95, 0), Wet = DriveRoute(Net, P, S, 1, 0.85, 0);
			std::printf("%-13s %-14s %5.0f m  par %5.1f  dry %5.1f (edge %+.1f, top %3.0f km/h)  wet %5.1f (edge %+.1f)\n", D.Id.c_str(), Id, P.Length(), L.ParTime(), Dry.Time, Dry.MaxOff, Dry.Top * 3.6, Wet.Time, Wet.MaxOff);
			CHECK(Dry.bDone && Wet.bDone, "%s: %s never finished", D.Id.c_str(), Id); CHECK(Dry.MaxOff < 1.0 && Wet.MaxOff < 1.0, "%s: %s left the road by %.1f / %.1f m", D.Id.c_str(), Id, Dry.MaxOff, Wet.MaxOff); CHECK(Wet.Time > Dry.Time, "%s wet faster than dry", D.Id.c_str());
			CHECK(Medal(Dry.Time, L.ParTime()) >= 2, "%s: a strong driver should earn at least silver (%.1f vs par %.1f)", D.Id.c_str(), Dry.Time, L.ParTime());
		}
	}
	TEST_MAIN_END;
}
