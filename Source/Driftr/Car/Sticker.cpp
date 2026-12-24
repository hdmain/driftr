// The wolf, laid over the bodywork like a real sticker: every point of it is dropped onto the panel underneath.
#include "Car/CarMesh.h"

const TArray<FString> StickerNames = { TEXT("NONE"), TEXT("WOLF ON THE DOORS"), TEXT("WOLF ON THE BONNET"), TEXT("WOLF ON THE REAR WINDOW") };
static double Drop(const FKit& K, const FVector& O, const FVector& D, double Best)
{
	for (int32 i = 0; i + 2 < K.I.Num(); i += 3)
	{
		const FVector &A = K.V[K.I[i]], E = K.V[K.I[i + 1]] - A, F = K.V[K.I[i + 2]] - A, P = FVector::CrossProduct(D, F); const double Dt = E.Dot(P); if (FMath::Abs(Dt) < 1e-12) continue; const FVector T = O - A; const double u = T.Dot(P) / Dt; if (u < -1e-6 || u > 1.000001) continue; const FVector Q = FVector::CrossProduct(T, E); const double v = D.Dot(Q) / Dt; if (v < -1e-6 || u + v > 1.000001) continue; const double t = F.Dot(Q) / Dt; if (t > 0 && t < Best) Best = t;
	}
	return Best;
}
void BuildSticker(const FCarKits& K, int32 Where, FKit& Out)
{
	if (Where < 1 || Where > 3) return; const FCabin& c = K.Cabin; const FKit* Ks[2] = { &K.P[CP_Paint], &K.P[CP_Dark] }; if (Where == 3) Ks[0] = &K.P[CP_Glass];
	auto Lay = [&](const FVector& C, const FVector& R, const FVector& U, const FVector& D, double Sz) // C = middle, in front of the panel; R and U = right and up of the picture
	{
		const int32 N = 16; TArray<FVector> P; TArray<bool> Ok; for (int32 j = 0; j <= N; ++j) for (int32 i = 0; i <= N; ++i) { const FVector O = C + R * ((double(i) / N - .5) * Sz) + U * ((.5 - double(j) / N) * Sz); double t = 9; for (const FKit* k : Ks) t = Drop(*k, O, D, t); P.Add(O + D * (t - .004)); Ok.Add(t < 8.9); }
		for (int32 j = 0; j < N; ++j) for (int32 i = 0; i < N; ++i) { const int32 a = j * (N + 1) + i, b = a + 1, e = a + N + 2, d = a + N + 1; if (!Ok[a] || !Ok[b] || !Ok[e] || !Ok[d]) continue; double Lo = 99, Hi = -99; for (int32 q : { a, b, e, d }) { const double t = (P[q] - C).Dot(D); Lo = FMath::Min(Lo, t); Hi = FMath::Max(Hi, t); } if (Hi - Lo > .07) continue; Out.Quad(P[a], P[b], P[e], P[d], -D, FVector2D(double(i) / N, double(j) / N), FVector2D(double(i + 1) / N, double(j + 1) / N)); }
	};
	if (Where == 1) { const double Lo = .27, Sz = FMath::Min(.46, (c.Cowl - Lo) * .80); for (int32 e = -1; e < 2; e += 2) Lay(FVector(FMath::Lerp(c.Xc, c.Xrb, .25), e * (K.HalfW + .5), (Lo + c.Cowl) / 2 - .03), FVector(1, 0, 0), FVector(0, 0, 1), FVector(0, -e, 0), Sz); } // nose to the front on both sides
	else if (Where == 2) { const double L = K.NoseX - c.Xc; Lay(FVector(c.Xc + L * .48, 0, c.Roof + .4), FVector(0, -1, 0), FVector(-1, 0, 0), FVector(0, 0, -1), FMath::Clamp(L * .52, .22, .62)); }
	else Lay(FVector(K.TailX - .4, -c.W * .36, FMath::Lerp(c.Rear, c.Roof, .42)), FVector(0, 1, 0), FVector(0, 0, 1), FVector(1, 0, 0), .20);
	Out.Smooth(60);
}
