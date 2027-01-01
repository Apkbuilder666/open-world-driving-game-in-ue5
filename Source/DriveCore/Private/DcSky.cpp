#include "DcSky.h"
namespace dc
{
const WeatherLook& GetWeatherLook(Weather W)
{
	static const WeatherLook T[] = {{0.22, 0, 0.015, 0.2, 1.0}, {0.48, 0, 0.02, 0.35, 0.9}, {0.78, 0, 0.045, 0.5, 0.45}, {0.90, 0.6, 0.08, 0.65, 0.28}, {1.0, 1.0, 0.12, 1.0, 0.16}};
	return T[std::min<size_t>(static_cast<size_t>(W), 4)];
}
void SkyClock::SetWeather(Weather W, bool bInstant) { Target = W; Left = Random.Range(180, 420); if (bInstant) { Now = GetWeatherLook(W); Wetness = Now.Rain > 0 ? 1.0 : 0.0; Puddles = Now.Rain > 0 ? 0.5 + 0.5 * Now.Rain : 0.0; } }
void SkyClock::Step(double Dt)
{
	if (MinutesPerDay > 0) { Hour = std::fmod(Hour + Dt * 24.0 / (MinutesPerDay * 60.0), 24.0); }
	if (bAutoWeather)
	{
		Left -= Dt;
		if (Left <= 0)
		{   // Neighbouring states only, biased towards fair weather.
			const int W = static_cast<int>(Target); const double R = Random.Unit(); const int N = R < 0.55 ? W - 1 : W + 1;
			SetWeather(static_cast<Weather>(static_cast<int>(Clamp(N < 0 ? 1 : N, 0, 4))), false);
		}
	}
	const WeatherLook& G = GetWeatherLook(Target); const double A = 1.0 - std::exp(-Dt / 14.0);
	Now.Cloud += (G.Cloud - Now.Cloud) * A; Now.Fog += (G.Fog - Now.Fog) * A; Now.Wind += (G.Wind - Now.Wind) * A; Now.SunScale += (G.SunScale - Now.SunScale) * A;
	const double WantRain = Now.Cloud > 0.7 ? G.Rain : 0.0; Now.Rain += Clamp(WantRain - Now.Rain, -Dt / 10.0, Dt / 16.0);
	if (Now.Rain > 0.02) { Wetness += Dt * Now.Rain / 22.0; Puddles += Dt * Now.Rain / 90.0; }
	else { const double Dry = Sun().bNight ? 0.5 : 1.0; Wetness -= Dt * Dry / 150.0 * (Puddles > 0.05 ? 0.5 : 1.0); Puddles -= Dt * Dry / 200.0; }
	Wetness = Clamp(Wetness, 0, 1); Puddles = Clamp(Puddles, 0, 1);
}
SunState SkyClock::Sun() const
{
	const double Lat = 38.0 * Pi / 180.0, Dec = 14.0 * Pi / 180.0, H = (Hour - 12.0) / 24.0 * 2.0 * Pi;
	const double Se = std::sin(Lat) * std::sin(Dec) + std::cos(Lat) * std::cos(Dec) * std::cos(H), E = std::asin(Clamp(Se, -1, 1));
	const double Az = std::atan2(std::sin(H), std::cos(H) * std::sin(Lat) - std::tan(Dec) * std::cos(Lat)) + Pi;       // from north, clockwise
	SunState S; S.ElevationDeg = E * 180 / Pi; S.AzimuthDeg = std::fmod(Az * 180 / Pi + 360.0, 360.0); S.bNight = S.ElevationDeg < -4.0;
	S.LampLevel = Clamp((3.0 - S.ElevationDeg) / 5.0 + std::max(0.0, Now.Cloud - 0.85) * 3.0, 0.0, 1.0); S.MoonElevationDeg = std::max(18.0, 48.0 - std::fabs(S.ElevationDeg + 35) * 0.6); S.MoonAzimuthDeg = std::fmod(S.AzimuthDeg + 160.0, 360.0);
	return S;
}
double SkyClock::ExposureBias() const { const double E = Sun().ElevationDeg; return Lerp(-1.4, 0.0, Clamp((E + 10.0) / 14.0, 0.0, 1.0)) - 0.25 * Now.Rain; }
}
