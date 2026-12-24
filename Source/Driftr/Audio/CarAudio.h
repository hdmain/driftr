#pragma once
#include "Components/SynthComponent.h"
#include <atomic>
#include "CarAudio.generated.h"

/** Real-time synthesised car: combustion pulses, intake, turbo, tyres, wind and backfires. No samples. */
UCLASS()
class UCarAudio : public USynthComponent
{
	GENERATED_BODY()
public:
	std::atomic<float> Rpm{ 900 }, Load{ 0 }, Boost{ 0 }, Slip{ 0 }, Speed{ 0 }, Gain{ .5f }, Redline{ 7000 }; std::atomic<int32> Cyl{ 4 }, Pops{ 0 }, Blow{ 0 }, Bump{ 0 };
	/** Offline render for Tests: a rev sweep, then a sustained slide. */
	void RenderTest(TArray<float>& Out);
protected:
	virtual bool Init(int32& SampleRate) override { NumChannels = 2; Sr = float(SampleRate); return true; }
	virtual int32 OnGenerateAudio(float* Out, int32 N) override;
private:
	float Sr = 48000, R = 900, L = 0, B = 0, S = 0, V = 0, G = 0, Pop = 0, Bo = 0, BoT = 0, Bm = 0, Lp1 = 0, Lp2 = 0, Hp = 0, N1 = 0, N2 = 0, W1 = 0, W2 = 0, Bz1 = 0, Bz2 = 0, Bd1 = 0, Bd2 = 0; double Ph = 0, Tp = 0, Sp1 = 0, Sp2 = 0, Fl = 0; uint32 Rn = 12345; int32 SeenP = 0, SeenB = 0, SeenH = 0;
	float Noise() { Rn = Rn * 1664525u + 1013904223u; return float(int32(Rn)) * 4.6566e-10f; }
};
