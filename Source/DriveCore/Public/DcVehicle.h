// Reference vehicle model. The same CarSpec configures Chaos Vehicles in the game module;
// this headless model is what tunes the specs and guards them in CI.
#pragma once
#include "DcJson.h"

namespace dc
{
enum class Drive : uint8_t { Front, Rear, All };
enum class Surface : uint8_t { DryAsphalt, WetAsphalt, Gravel, Grass, Count };

struct SurfaceGrip
{
	double Mu;          // multiplier on the car's tyre grip
	double Slide;       // grip kept once fully sliding, as a fraction of peak
	double Rolling;     // rolling resistance coefficient
	double PeakSlip;    // longitudinal slip ratio at peak grip
};
DRIVECORE_API const SurfaceGrip& GetSurfaceGrip(Surface S);

struct CarTargets { double ZeroTo100 = 0.0, Brake100To0 = 0.0, TopSpeedKmh = 0.0, LateralG = 0.0; };

struct DRIVECORE_API CarSpec
{
	std::string Id, Name, Maker, Class, Blurb;
	int Price = 0;
	Drive Layout = Drive::Rear;
	bool bElectric = false;
	int Cylinders = 4;
	double Mass = 1400, CgHeight = 0.5, FrontWeight = 0.52, Wheelbase = 2.6, Track = 1.55;
	double Length = 4.4, Width = 1.85, Height = 1.35;
	double WheelRadius = 0.33, WheelWidth = 0.235;
	double DragCd = 0.32, FrontalArea = 2.1, DownforceCl = 0.1;
	Curve Torque;                 // Nm against rpm
	double IdleRpm = 850, RedlineRpm = 6800, EngineInertia = 0.16, LaunchRpm = 3200;
	std::vector<double> Gears;    // forward ratios
	double ReverseRatio = 3.2, FinalDrive = 3.7, ShiftTime = 0.15, ShiftUpRpm = 6500, ShiftDownRpm = 2600, DriveEfficiency = 0.9;
	double RearSplit = 1.0;       // share of drive torque at the rear axle
	double TyreMu = 1.0, BrakeTorque = 7000, BrakeFrontBias = 0.65, HandbrakeTorque = 3000;
	double SpringRate = 42000, DampingRatio = 0.45, AntiRoll = 0.3, SuspensionTravel = 0.10;
	double MaxSteerDeg = 34;
	CarTargets Target;

	static bool FromJson(const Json& J, CarSpec& Out, std::string* Error);
	double PeakTorque() const { return Torque.MaxY(); }
	double PeakPowerKw() const;
	/** Steering lock multiplier: full at parking speed, small at motorway speed. */
	double SteerScale(double SpeedMs) const;
};

/** Upgrade levels 0-3 per part; applied to a copy of the stock spec. */
struct Upgrades { int Engine = 0, Gearbox = 0, Tyres = 0, Brakes = 0, Weight = 0, Aero = 0; };
DRIVECORE_API CarSpec ApplyUpgrades(const CarSpec& Stock, const Upgrades& U);

struct Damage
{
	double Engine = 0, Suspension = 0, Body = 0;   // 0 new, 1 wrecked
	/** Adds damage from an impact. Returns the severity (0-1) for effects. */
	DRIVECORE_API double Impact(double DeltaSpeedMs, bool bFrontal);
	double PowerScale() const { return 1.0 - 0.45 * Engine; }
	double GripScale() const { return 1.0 - 0.15 * Suspension; }
	double DragScale() const { return 1.0 + 0.3 * Body; }
	double SteerPull() const { return 0.04 * Suspension; }
};

struct DriverInput { double Throttle = 0, Brake = 0, Steer = 0; bool bHandbrake = false; };
struct Assists { bool bAbs = true; bool bTraction = true; bool bStability = true; };

struct WheelState { double Omega = 0, SlipRatio = 0, SlipAngle = 0, Load = 0, Fx = 0, Fy = 0, AbsRelease = 0; Surface Ground = Surface::DryAsphalt; };

class DRIVECORE_API Vehicle
{
public:
	explicit Vehicle(const CarSpec& InSpec);
	/** Advances Dt seconds, internally at 1 kHz. GradeAngle is the uphill road angle in radians. */
	void Step(double Dt, const DriverInput& In, double GradeAngle = 0.0);
	void SetSurface(Surface S) { for (WheelState& W : Wheels) { W.Ground = S; } }
	double Speed() const { return Vel.Len(); }
	double ForwardSpeed() const { return Vel.X; }

	CarSpec Spec;
	Assists Aids;
	Damage Dmg;
	Vec2 Pos;
	double Yaw = 0, YawRate = 0;
	Vec2 Vel;                    // body frame: X forward, Y right
	double AccelX = 0, AccelY = 0;
	WheelState Wheels[4];        // FL, FR, RL, RR
	double Rpm = 0, ShiftTimer = 0, TractionCut = 0;
	int Gear = 1;

private:
	void SubStep(double Dt, const DriverInput& In, double GradeAngle);
};

struct AccelResult { double ZeroTo100 = -1, TopSpeedKmh = 0, QuarterMile = -1; };
DRIVECORE_API AccelResult MeasureAcceleration(const CarSpec& Spec, Surface S = Surface::DryAsphalt, Assists A = Assists(), double MaxTime = 90.0);
DRIVECORE_API double MeasureBraking(const CarSpec& Spec, Surface S = Surface::DryAsphalt, Assists A = Assists(), double FromKmh = 100.0);
DRIVECORE_API double MeasureLateralG(const CarSpec& Spec, Surface S = Surface::DryAsphalt);
}
