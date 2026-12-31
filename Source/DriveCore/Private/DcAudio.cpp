#include "DcAudio.h"
namespace dc
{
void EngineSynth::Init(double SampleRate, const EngineVoice& V) { *this = EngineSynth(); Sr = SampleRate > 8000 ? SampleRate : 48000; Voice = V; Voice.Cylinders = static_cast<int>(Clamp(V.Cylinders, 1, 12)); for (double& J : Jit) { J = Noise.Range(0.86, 1.0); } }

void EngineSynth::Render(float* Out, int Frames, const EngineAudioInput& T)
{
	if (!bPrimed) { Cur = T; bPrimed = true; }
	const double K = 1.0 - std::exp(-1.0 / (Sr * 0.025));
	for (int I = 0; I < Frames; ++I)
	{
		Cur.Rpm += (Clamp(T.Rpm, 0, 20000) - Cur.Rpm) * K; Cur.Load += (Clamp(T.Load, 0, 1) - Cur.Load) * K; Cur.Slip += (Clamp(T.Slip, 0, 1) - Cur.Slip) * K; Cur.SpeedMs += (T.SpeedMs - Cur.SpeedMs) * K; Cur.Wet += (Clamp(T.Wet, 0, 1) - Cur.Wet) * K;
		const double N = Noise.Range(-1, 1), Norm = Clamp(Cur.Rpm / Voice.RedlineRpm, 0, 1.1); double E = 0;
		if (Voice.bElectric)
		{   // Inverter whine: two gear-mesh tones that fade in with speed.
			Whine += Cur.Rpm / 60.0 * 8.0 / Sr; Whine -= std::floor(Whine);
			E = (std::sin(2 * Pi * Whine) * 0.10 + std::sin(2 * Pi * Whine * 2.0) * 0.035) * Clamp(Norm * 4.0, 0, 1) * (0.35 + 0.65 * Cur.Load);
		}
		else
		{   // Four-stroke: every cylinder fires once per two crank turns. Each firing is a decaying pressure pulse.
			Crank += Cur.Rpm / 120.0 / Sr; Crank -= std::floor(Crank);
			const double Ph = Crank * Voice.Cylinders; const int Cyl = static_cast<int>(Ph) % Voice.Cylinders; const double F = Ph - std::floor(Ph);
			if (Cyl != LastCyl) { LastCyl = Cyl; FireAmp = Jit[Cyl] * Noise.Range(0.94, 1.03); }
			const double Rise = F < 0.06 ? F / 0.06 : 1.0; const double Pulse = Rise * std::exp(-F * (3.2 + 2.5 * (1 - Cur.Load))) * FireAmp;
			const double Sub = 0.18 * Voice.Growl * std::sin(2 * Pi * Crank * Voice.Cylinders * 0.5);
			NLp += (N - NLp) * 0.35; const double Raw = Pulse * (0.75 + 0.25 * Cur.Load) + Sub + NLp * Pulse * (0.12 + 0.3 * Cur.Load);
			const double Cut = Clamp((280 + 2600 * Cur.Load + 2600 * Norm) / Sr * 2 * Pi, 0.01, 0.8); Lp1 += (Raw - Lp1) * Cut; Lp2 += (Lp1 - Lp2) * Cut;
			E = Lp2 * (0.32 + 0.42 * Cur.Load + 0.22 * Norm);
		}
		// Tyres: narrow squeal on dry tarmac, wash of spray when wet.
		SqLfo += 5.3 / Sr; SqLfo -= std::floor(SqLfo); const double Fsq = 760 + 260 * Cur.Slip + 28 * std::sin(2 * Pi * SqLfo) + N * 60;
		SqP1 += Fsq / Sr; SqP1 -= std::floor(SqP1); SqP2 += Fsq * 1.34 / Sr; SqP2 -= std::floor(SqP2);
		const double Gate = Clamp((Cur.Slip - 0.12) / 0.5, 0, 1); const double Squeal = (std::sin(2 * Pi * SqP1) * 0.6 + std::sin(2 * Pi * SqP2) * 0.35 + N * 0.25) * Gate * 0.20 * (1 - 0.8 * Cur.Wet);
		const double Vn = Clamp(Cur.SpeedMs / 70.0, 0, 1); WLp += (N - WLp) * (0.03 + 0.10 * Vn + 0.25 * Cur.Wet * Vn); WLp2 += (WLp - WLp2) * 0.4; const double Air = WLp2 * Vn * (0.55 + 0.7 * Cur.Wet);
		const double X = E + Squeal + Air; Dc = X - DcX + 0.9985 * Dc; DcX = X;
		Out[I] = static_cast<float>(std::tanh(Dc * 1.15));
	}
}
}
