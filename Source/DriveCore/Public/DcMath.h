// DriveCore: engine-free gameplay maths. SI units, Unreal axes (X forward, Y right, Z up).
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

#ifndef DRIVECORE_API
#define DRIVECORE_API
#endif

namespace dc
{
constexpr double Pi = 3.14159265358979323846;
constexpr double Gravity = 9.81;

inline double Clamp(double V, double Lo, double Hi) { return V < Lo ? Lo : (V > Hi ? Hi : V); }
inline double Lerp(double A, double B, double T) { return A + (B - A) * T; }
inline double Sign(double V) { return V < 0.0 ? -1.0 : 1.0; }
inline double WrapAngle(double A)
{
	while (A > Pi) { A -= 2.0 * Pi; }
	while (A < -Pi) { A += 2.0 * Pi; }
	return A;
}

struct Vec2
{
	double X = 0.0, Y = 0.0;
	Vec2() = default;
	Vec2(double InX, double InY) : X(InX), Y(InY) {}
	Vec2 operator+(const Vec2& O) const { return {X + O.X, Y + O.Y}; }
	Vec2 operator-(const Vec2& O) const { return {X - O.X, Y - O.Y}; }
	Vec2 operator*(double S) const { return {X * S, Y * S}; }
	double Dot(const Vec2& O) const { return X * O.X + Y * O.Y; }
	double Cross(const Vec2& O) const { return X * O.Y - Y * O.X; }
	double Len() const { return std::sqrt(X * X + Y * Y); }
	Vec2 Norm() const { const double L = Len(); return L > 1e-9 ? Vec2(X / L, Y / L) : Vec2(1.0, 0.0); }
	/** Vector to the driver's right. Unreal is left-handed, so right of +X is +Y. */
	Vec2 Right() const { return {-Y, X}; }
};

struct Vec3
{
	double X = 0.0, Y = 0.0, Z = 0.0;
	Vec3() = default;
	Vec3(double InX, double InY, double InZ) : X(InX), Y(InY), Z(InZ) {}
	Vec3 operator+(const Vec3& O) const { return {X + O.X, Y + O.Y, Z + O.Z}; }
	Vec3 operator-(const Vec3& O) const { return {X - O.X, Y - O.Y, Z - O.Z}; }
	Vec3 operator*(double S) const { return {X * S, Y * S, Z * S}; }
	double Len() const { return std::sqrt(X * X + Y * Y + Z * Z); }
	Vec2 XY() const { return {X, Y}; }
};

/** Piecewise-linear curve, clamped at both ends. Keys must be sorted by X. */
struct Curve
{
	std::vector<Vec2> Keys;
	double Eval(double X) const
	{
		if (Keys.empty()) { return 0.0; }
		if (X <= Keys.front().X) { return Keys.front().Y; }
		for (size_t I = 1; I < Keys.size(); ++I)
		{
			if (X <= Keys[I].X)
			{
				const double Span = Keys[I].X - Keys[I - 1].X;
				return Span > 1e-9 ? Lerp(Keys[I - 1].Y, Keys[I].Y, (X - Keys[I - 1].X) / Span) : Keys[I].Y;
			}
		}
		return Keys.back().Y;
	}
	double MaxY() const
	{
		double M = 0.0;
		for (const Vec2& K : Keys) { M = std::max(M, K.Y); }
		return M;
	}
};

/** Small deterministic RNG (splitmix64), so traffic and tests repeat exactly. */
struct Rng
{
	uint64_t State = 1;
	explicit Rng(uint64_t Seed = 1) : State(Seed) {}
	uint64_t Next()
	{
		State += 0x9E3779B97F4A7C15ull;
		uint64_t Z = State;
		Z = (Z ^ (Z >> 30)) * 0xBF58476D1CE4E5B9ull;
		Z = (Z ^ (Z >> 27)) * 0x94D049BB133111EBull;
		return Z ^ (Z >> 31);
	}
	double Unit() { return static_cast<double>(Next() >> 11) * (1.0 / 9007199254740992.0); }
	double Range(double A, double B) { return A + (B - A) * Unit(); }
	int Index(int N) { return N > 0 ? static_cast<int>(Next() % static_cast<uint64_t>(N)) : 0; }
};
}
