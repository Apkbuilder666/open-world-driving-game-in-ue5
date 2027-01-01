// Lane-level traffic: signals, junction reservations, car following. Deterministic and engine-free.
#pragma once
#include "DcRoad.h"

namespace dc
{
enum class Light : uint8_t { Green, Amber, Red };

struct Lane                         // a road lane, or a connector through a junction
{
	std::vector<Vec3> P; std::vector<double> S; std::vector<double> VMax;
	double Speed = 14; int Node = -1; int Arm = -1; int Edge = -1;     // Node/Arm: junction this lane ends at
	bool bConnector = false; int From = -1, To = -1; double Turn = 0;  // connector only; Turn > 0 is right
	std::vector<int> Next;          // connectors leaving this lane
	std::vector<int> Conflicts;     // connectors that cross this one
	std::vector<int> Cars;          // indices, unordered
	double Length() const { return S.back(); }
};

struct TrafficCar
{
	int Lane = -1, Next = -1, Tail = -1;       // Tail: connector the rear bumper has not cleared yet
	double S = 0, V = 0, A = 0, Length = 4.4, Width = 1.8, Eager = 1.0, Waited = 0;
	bool bGranted = false; int Model = 0; int Paint = 0;
	Vec3 P; Vec2 Dir; double Pitch = 0;
};
struct Obstacle { Vec2 P, V; double Radius = 1.2; };

class DRIVECORE_API TrafficSim
{
public:
	void Build(const RoadNetwork& Net);
	/** Places Count cars on free lane space. Around/MaxDist limits the area (MaxDist <= 0: everywhere). */
	int Spawn(int Count, uint64_t Seed, Vec2 Around = Vec2(), double MaxDist = 0.0);
	void Step(double Dt, const std::vector<Obstacle>& Obstacles = {});
	/** Moves cars farther than MaxDist from Viewer to free lanes between MinDist and MaxDist. */
	int Recycle(const Vec2& Viewer, double MinDist, double MaxDist);
	Light Signal(int Node, int Arm) const;
	/** Seconds until this arm's light changes; for HUD and tests. */
	int PhaseCount(int Node) const { return Node < static_cast<int>(Phases.size()) ? Phases[static_cast<size_t>(Node)].Count : 0; }

	std::vector<Lane> Lanes;
	std::vector<TrafficCar> Cars;
	double Time = 0;

private:
	struct Phase { std::vector<int> OfArm; int Count = 0; double Offset = 0; };
	std::vector<Phase> Phases;
	std::vector<std::vector<int>> NodeConnectors;
	Rng Random{1};
	int FirstConnector = 0;
	bool MayEnter(const TrafficCar& C, double Dist) const;
	void Place(TrafficCar& C) const;
	void ChooseNext(TrafficCar& C);
	bool TryPlace(TrafficCar& C, int Id, const Vec2& Around, double MinDist, double MaxDist);
	double GapAhead(int Me, double& LeadV) const;
};
}
