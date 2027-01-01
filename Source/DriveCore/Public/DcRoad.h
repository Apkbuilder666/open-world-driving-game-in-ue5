// Road graph loaded from Content/Data/world.json: geometry queries, routing, race routes.
#pragma once
#include "DcVehicle.h"
#include <unordered_map>

namespace dc
{
struct RoadNode { std::string Name; Vec3 P; bool bSignal = false; bool bCity = false; std::vector<int> Arms; /* edge*2 + end */ };
struct RoadPoint { Vec3 P; double Camber = 0, S = 0; };
struct RoadEdge
{
	int A = 0, B = 0, Lanes = 1;
	double LaneWidth = 3.5, Side = 1.5, Speed = 14, TrimA = 9, TrimB = 9;
	bool bUrban = false, bGravel = false;
	std::string Type;
	std::vector<RoadPoint> Pts;
	double Length() const { return Pts.empty() ? 0.0 : Pts.back().S; }
	double HalfWidth() const { return Lanes * LaneWidth; }
};

struct RoadHit { int Edge = -1; double S = 0, Lateral = 0, Distance = 1e9; Vec3 P; Vec2 Dir; bool bOnRoad = false; Surface Ground = Surface::Grass; };

/** Evenly usable polyline with arc length; used for race routes and GPS lines. */
struct DRIVECORE_API Path
{
	std::vector<Vec3> P; std::vector<double> S; std::vector<double> HalfWidth;
	bool bLoop = false;
	double Length() const { return S.empty() ? 0.0 : S.back(); }
	Vec3 At(double Dist, Vec2* Dir = nullptr) const;
	/** Closest arc length to Pos, searching near Hint first so self-crossing routes stay unambiguous. */
	double Project(const Vec2& Pos, double Hint, double Window, double* Lateral = nullptr) const;
	double WidthAt(double Dist) const;
	void Add(const Vec3& V, double Half);
};

class DRIVECORE_API RoadNetwork
{
public:
	bool Load(const Json& World, std::string* Error);
	RoadHit Nearest(const Vec2& Pos, double MaxDist = 60.0) const;
	/** Tyre surface at a point. Off the road is grass; Wetness turns asphalt from dry to wet. */
	Surface SurfaceAt(const Vec2& Pos, double Wetness) const;
	int EdgeBetween(int A, int B) const;
	int NodeByName(const std::string& Name) const;
	int NearestNode(const Vec2& Pos) const;
	/** Node list of the quickest way From -> To; empty if unreachable. */
	std::vector<int> Route(int From, int To) const;
	bool MakePath(const std::vector<int>& NodeList, bool bLoop, Path& Out) const;
	/** GPS line from a world position to a node. */
	Path Guide(const Vec2& From, int To) const;

	std::vector<RoadNode> Nodes;
	std::vector<RoadEdge> Edges;
	double Half = 1000.0;

private:
	std::unordered_map<int64_t, std::vector<std::pair<int, int>>> Grid;   // 25 m cells -> (edge, segment)
	static int64_t Cell(double X, double Y);
};
}
