#include "Audio/CarAudio.h"

int32 UCarAudio::OnGenerateAudio(float* Out, int32 Num)
{
	const float tR = Rpm, tL = Load, tB = Boost, tS = Slip, tV = Speed, tG = Gain, Rl = Redline; const int32 Cy = Cyl; const bool Rot = Cy == 0; const int32 C = Rot ? 4 : Cy; const float k = 1 - FMath::Exp(-70.f / Sr), dt = 1 / Sr;
	if (Pops != SeenP) { SeenP = Pops; Pop = 1; } if (Blow != SeenB) { SeenB = Blow; Bo = 1; BoT = 0; } if (Bump != SeenH) { SeenH = Bump; Bm = 1; }
	static const float Uneven[6] = { 1, .86f, .95f, .80f, .91f, .84f };
	for (int32 i = 0; i + 1 < Num; i += 2)
	{
		R += (tR - R) * k; L += (tL - L) * k; B += (tB - B) * k * .4f; S += (tS - S) * k * .5f; V += (tV - V) * k; G += (tG - G) * k * .2f; const float n = Noise(), rn = FMath::Clamp(R / Rl, 0.f, 1.1f);
		// Each cylinder fires a short damped pulse per 720 degree cycle
		Ph += R / 120. * dt; Ph -= FMath::FloorToDouble(Ph); const double fp = Ph * C; const int32 ci = int32(fp) % C; const float p = float(fp - FMath::FloorToDouble(fp)); const float amp = Rot ? (ci & 1 ? .55f + .45f * rn : 1) : Uneven[ci % 6];
		const float dec = Rot ? 3.2f : FMath::Lerp(5.5f, 3.4f, rn); float e = amp * (FMath::Exp(-p * dec) * FMath::Sin(p * (Rot ? 11.0f : 7.6f)) + .30f * FMath::Exp(-p * 9) * n * (.5f + L));
		e += .28f * FMath::Sin(float(Ph) * 2 * PI * 2) * (1 - rn * .5f) + .16f * FMath::Sin(float(Ph) * 2 * PI * C * .5f * 2);          // crank-order body
		e = FMath::Tanh(e * (1.1f + 2.3f * L + (Rot ? .8f : 0))); const float fc = FMath::Clamp((260 + R * (.16f + .50f * L)) / Sr * 6.283f, .01f, .9f); Lp1 += (e - Lp1) * fc; Lp2 += (Lp1 - Lp2) * FMath::Min(.95f, fc * 1.6f); Hp += (Lp2 - Hp) * .004f; float x = (Lp2 - Hp) * (.20f + .24f * L + .10f * rn);
		{ const float T = p * 120.f / (FMath::Max(R, 300.f) * C); x += (.45f * FMath::Sin(T * 6.2832f * 520) * FMath::Exp(-T * 260) + .30f * FMath::Sin(T * 6.2832f * 1350) * FMath::Exp(-T * 520)) * amp * (.35f + .65f * L); } // exhaust pipe rings at fixed notes, struck by every firing
		N1 += (n - N1) * (.05f + .25f * rn); x += N1 * L * (.05f + .07f * rn);                                                            // intake rush
		Tp += (2600 + 7200 * B + 900 * rn) * dt; Tp -= FMath::FloorToDouble(Tp); x += FMath::Sin(float(Tp) * 6.2832f) * B * B * .020f + (n - N1) * B * .012f;
		if (Bo > .001f) { BoT += dt; const float fl = .5f + .5f * FMath::Sin(BoT * 6.283f * (34 - 40 * BoT)); x += (n * .6f + N1) * Bo * fl * .22f; Bo *= 1 - dt * 7; }                 // compressor flutter
		if (Pop > .001f) { x += FMath::Tanh((n * 1.4f + FMath::Sin(Pop * 60)) * Pop * 2.4f) * .34f; Pop *= 1 - dt * 24; }
		// Tyre squeal: noise-driven resonators whose pitch wanders with load
		Fl += dt; const float wob = FMath::Sin(float(Fl) * 9) * 22 + FMath::Sin(float(Fl) * 23.7f) * 12; auto Res = [&](float& a, float& b, float f, float q) { const float g = 2 * FMath::Sin(PI * f / Sr); b += g * a; const float h = n - b - q * a; a += g * h; return a; };
		const float sq = Res(Bz1, Bz2, 840 + wob + 260 * S, .035f) * .55f + Res(Bd1, Bd2, 1290 + wob * 1.7f + 330 * S, .045f) * .35f; Sp1 += (840 + wob + 260 * S) * dt; const float tone = FMath::Sin(float(Sp1 - FMath::FloorToDouble(Sp1)) * 6.2832f); N2 += (n - N2) * .30f; const float ts = S * S; x += (FMath::Tanh(sq * .9f) * .30f + tone * .07f + N2 * .13f) * ts;
		W1 += (n - W1) * .035f; W2 += (W1 - W2) * .12f; const float vv = FMath::Clamp(V / 60, 0.f, 1.f); x += W2 * vv * vv * .9f + W1 * vv * .10f;
		if (Bm > .001f) { x += FMath::Sin(Bm * 34) * Bm * .5f + n * Bm * Bm * .3f; Bm *= 1 - dt * 13; }
		x = FMath::Tanh(x * 1.25f) * G; Out[i] = x; Out[i + 1] = x;
	}
	return Num;
}

void UCarAudio::RenderTest(TArray<float>& Out)
{
	int32 Rate = 48000; Init(Rate); Gain = 1; const int32 Nb = 1024; float Buf[Nb];
	for (int32 i = 0; i < 48000 * 2 * 6; i += Nb) { const float t = i / 96000.f; Rpm = t < 2 ? 3000 : 6000; Load = 1; Slip = t < 4 ? 0 : .9f; if (t > 5) ++Pops; OnGenerateAudio(Buf, Nb); Out.Append(Buf, Nb); }
}
