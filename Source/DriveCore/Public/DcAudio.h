// Procedural engine, tyre and wind synthesis. Wrapped as a MetaSound node by the game module.
#pragma once
#include "DcMath.h"
namespace dc
{
struct EngineVoice { int Cylinders = 6; bool bElectric = false; double IdleRpm = 850, RedlineRpm = 7000, Growl = 0.5; };
struct EngineAudioInput { double Rpm = 850, Load = 0, Slip = 0, SpeedMs = 0, Wet = 0; };

class DRIVECORE_API EngineSynth
{
public:
	void Init(double SampleRate, const EngineVoice& V);
	/** Adds nothing outside [-1, 1]; inputs are smoothed per sample so parameter steps never click. */
	void Render(float* Out, int Frames, const EngineAudioInput& Target);
private:
	double Sr = 48000; EngineVoice Voice; EngineAudioInput Cur; Rng Noise{4242};
	double Crank = 0, Whine = 0, Lp1 = 0, Lp2 = 0, NLp = 0, SqP1 = 0, SqP2 = 0, SqLfo = 0, WLp = 0, WLp2 = 0, Dc = 0, DcX = 0; double Jit[12] = {}; int LastCyl = -1; double FireAmp = 1; bool bPrimed = false;
};
}
