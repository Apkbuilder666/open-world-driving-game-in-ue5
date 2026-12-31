// Races, time trials, checkpoints, rival drivers.
#pragma once
#include "DcRoad.h"

namespace dc
{
struct RaceDef { std::string Id, Name, Kind; int Laps = 1, Reward = 0, Rivals = 0; std::vector<int> Nodes; bool IsLoop() const { return Nodes.size() > 2 && Nodes.front() == Nodes.back(); } };
DRIVECORE_API std::vector<RaceDef> LoadRaces(const Json& World);

/** Racing line with a speed profile for one car's grip. */
struct DRIVECORE_API RaceLine
{
	Path Line;                     // fixed 4 m spacing
	std::vector<double> Speed, Mu; // per point
	bool Build(const RoadNetwork& Net, const Path& Route, const CarSpec& Car, double Wetness, double EdgeMargin = 1.3);
	double SpeedAt(double Dist) const;
	/** Time for a clean lap by this profile; medal targets are multiples of it. */
	double ParTime() const;
};

struct Rival { Vec2 P, V; };

struct DRIVECORE_API RacerBrain
{
	double Skill = 0.9;            // share of the car's grip this driver will use
	double Progress = 0;           // metres along the line, laps included
	double Offset = 0;             // lateral shift while overtaking
	double Stuck = 0;
	DriverInput Drive(const RaceLine& L, const CarSpec& Car, const Vec2& Pos, double Yaw, double Speed, double Dt, const std::vector<Rival>* Others = nullptr);
};

enum class RacePhase : uint8_t { Countdown, Running, Finished };
struct Racer { int Lap = 0, NextGate = 1; double Progress = 0, FinishTime = -1, LapStart = 0, BestLap = -1, WrongWay = 0; bool bPlayer = false; };

/** Rules only: feed it positions, read back laps, gates, order and results. */
class DRIVECORE_API RaceSession
{
public:
	bool Start(const RaceDef& Def, const Path& Route, int NumRacers, int PlayerIndex, double CountdownSec = 3.0);
	void Update(double Dt, const std::vector<Vec2>& Positions);
	int Position(int Racer) const;              // 1 = leading
	std::vector<int> Order() const;
	int GateCount() const { return static_cast<int>(Gates.size()); }
	Vec3 GatePos(int I, Vec2* Dir = nullptr) const { return Route.At(Gates[static_cast<size_t>(I) % Gates.size()], Dir); }
	/** Grid slot pose: two columns behind the start line. */
	Vec3 GridSlot(int I, Vec2& Dir) const;
	double GridStart() const { return StartLine; }

	RaceDef Def; Path Route;
	RacePhase Phase = RacePhase::Finished;
	std::vector<double> Gates;                  // arc length of each gate; Gates[0] is the start line
	std::vector<Racer> Racers;
	double Clock = 0, Countdown = 0, StartLine = 0;
	int Player = 0;
};
/** 3 gold, 2 silver, 1 bronze, 0 none. */
DRIVECORE_API int Medal(double Time, double Par);
}
