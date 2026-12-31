// Time of day and weather state that drives lighting, wetness and exposure.
#pragma once
#include "DcMath.h"
namespace dc
{
enum class Weather : uint8_t { Clear, Cloudy, Overcast, Rain, Storm, Count };
struct WeatherLook { double Cloud, Rain, Fog, Wind, SunScale; };
struct SunState { double ElevationDeg = 0, AzimuthDeg = 0; bool bNight = false; double LampLevel = 0; double MoonElevationDeg = 0, MoonAzimuthDeg = 0; };

class DRIVECORE_API SkyClock
{
public:
	double Hour = 10.0, MinutesPerDay = 48.0;     // real minutes for one game day; 0 freezes time
	bool bAutoWeather = true;
	Weather Target = Weather::Clear;
	WeatherLook Now{0.25, 0, 0.02, 0.2, 1};
	double Wetness = 0, Puddles = 0;              // 0-1, written to MPC_World
	void Step(double Dt);
	void SetWeather(Weather W, bool bInstant);
	SunState Sun() const;
	/** Exposure compensation in EV; keeps nights dark but readable. */
	double ExposureBias() const;
private:
	Rng Random{77}; double Left = 240;
};
DRIVECORE_API const WeatherLook& GetWeatherLook(Weather W);
}
