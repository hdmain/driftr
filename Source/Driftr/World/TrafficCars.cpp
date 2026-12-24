// Everybody else on the expressway: what the cars, vans, lorries and coaches look like.
// Their footprints are fixed by drift::TrafficTypes() and Server/road.go. Metres, origin on the ground in the middle, X forward.
#include "World/DriftWorld.h"
#include "Car/CarMesh.h"
#include "Async/ParallelFor.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace TrafficModel
{
using TL = FLinearColor; static TL Mat(float R, float G, float B) { return TL(R, G, B, 0); }
static const TL Rubber = Mat(.020f, .020f, .024f), Black = Mat(.028f, .028f, .032f), Grey = Mat(.10f, .10f, .11f), Steel = Mat(.42f, .43f, .45f), Bright = Mat(.62f, .63f, .65f);
enum ESlot { Body, Glass, Tail, BlinkL, BlinkR, Paint, Dusk, Sign, Pool, NumSlots }; // Glass can be looked through, Dusk is its cheap stand-in further away
struct FModel { FKit P[NumSlots]; void Scale(double S) { for (FKit& K : P) K.Scale(S); } FModel() { P[Tail].Col = TL(1, .03f, .04f, 1); P[BlinkL].Col = P[BlinkR].Col = TL(1, .42f, .03f, 1); } };

// ---------------------------------------------------------------- A tall body: a stack of floor plans with rounded corners
struct FLev { double z, xf, xr, w, r; }; // height, front, rear, half width, corner radius
struct FHull
{
	TArray<FLev> L; double Bow = .04, Rr = .07; TArray<FVector2D> Arch; double Az = .35; // arches: x and radius, all at one height
	FLev At(double z) const { int32 i = 0; while (i + 2 < L.Num() && L[i + 1].z < z) ++i; const double t = FMath::Clamp((z - L[i].z) / FMath::Max(1e-6, L[i + 1].z - L[i].z), 0., 1.); const FLev &a = L[i], &b = L[i + 1]; return { z, FMath::Lerp(a.xf, b.xf, t), FMath::Lerp(a.xr, b.xr, t), FMath::Lerp(a.w, b.w, t), FMath::Lerp(a.r, b.r, t) }; }
	double Nose(const FLev& q, double y) const { const double a = FMath::Min(FMath::Abs(y), q.w), c = q.w - q.r, bow = Bow * FMath::Square(a / q.w); return q.xf - bow - (a > c ? q.r - FMath::Sqrt(FMath::Max(0., q.r * q.r - FMath::Square(a - c))) : 0); }
	double Back(const FLev& q, double y) const { const double a = FMath::Min(FMath::Abs(y), q.w), c = q.w - Rr; return q.xr + (a > c ? Rr - FMath::Sqrt(FMath::Max(0., Rr * Rr - FMath::Square(a - c))) : 0); }
	FVector Front(double y, double z, double o = 0) const { const FLev q = At(z), h = At(z + .02); const double s = (h.xf - q.xf) / .02; const FVector n = FVector(1, FMath::Sign(y) * FMath::Clamp((FMath::Abs(y) - q.w + q.r) / q.r, 0., 1.), -s).GetSafeNormal(); return FVector(Nose(q, y), y, z) + n * o; }
	FVector Rear(double y, double z, double o = 0) const { return FVector(Back(At(z), y) - o, y, z); }
	FVector Side(double x, double z, double e, double o = 0) const { return FVector(x, e * (At(z).w + o), z); }
	void Build(FKit& K, FKit& Dark, double Smooth = 40) const
	{
		FKit T; T.Col = K.Col; const int32 Nl = L.Num(); auto Cut = [&](double x, double z) { for (const FVector2D& a : Arch) { const double d = FMath::Abs(x - a.X); if (d < a.Y) z = FMath::Max(z, Az + FMath::Sqrt(a.Y * a.Y - d * d)); } return z; };
		TArray<double> Xs; for (const FVector2D& a : Arch) for (int32 k = 0; k <= 14; ++k) Xs.Add(a.X + a.Y * cos(PI * k / 14)); Xs.Add(-1e3); Xs.Add(1e3); Xs.Sort([](double a, double b) { return a > b; });
		auto Ring = [&](const FLev& q, TArray<FVector>& R) { R.Reset(); const double c = q.w - q.r; for (int32 k = 0; k <= 5; ++k) R.Add({ Nose(q, c * k / 5), c * k / 5, q.z }); for (int32 k = 1; k <= 6; ++k) { const double y = c + q.r * FMath::Sin(PI / 2 * k / 6); R.Add({ Nose(q, y), y, q.z }); } const double x0 = R.Last().X, x1 = Back(q, q.w); for (double x : Xs) { const double X = FMath::Clamp(x, x1, x0); R.Add({ X, q.w, Cut(X, q.z) }); } for (int32 k = 5; k >= 0; --k) { const double y = q.w - Rr + Rr * FMath::Sin(PI / 2 * k / 6); R.Add({ Back(q, y), y, q.z }); } R.Add({ q.xr, 0, q.z }); };
		TArray<FVector> A, B; Ring(L[0], A); for (int32 i = 0; i + 1 < Nl; ++i) { Ring(L[i + 1], B); for (int32 j = 0; j + 1 < A.Num(); ++j) for (int32 e = -1; e < 2; e += 2) { const FVector Q(1, e, 1), m = (A[j] + A[j + 1]) / 2 - FVector((L[i].xf + L[i].xr) / 2, 0, 0); const bool Sd = A[j].Y > L[i].w - .001 && A[j + 1].Y > L[i].w - .001; const FVector O = Sd ? FVector(0, 1, 0) : FVector(A[j].X > 0 ? 1 : -1, m.Y * .6, 0); T.Quad(A[j] * Q, A[j + 1] * Q, B[j + 1] * Q, B[j] * Q, (O + FVector(0, 0, .6 * (L[i].w - L[i + 1].w + L[i].xf - L[i + 1].xf) / FMath::Max(.01, L[i + 1].z - L[i].z))) * Q); } Swap(A, B); }
		for (int32 j = 0; j + 1 < A.Num(); ++j) T.Quad(A[j], A[j + 1], A[j + 1] * FVector(1, -1, 1), A[j] * FVector(1, -1, 1), FVector(0, 0, 1)); T.Smooth(Smooth); K.Append(T);
		// Wheel wells and floor
		Dark.Col = Black; for (const FVector2D& a : Arch) for (int32 e = -1; e < 2; e += 2) { const double w = L[0].w - .01, yi = w - .42; const double zt = Az + a.Y, zb = L[0].z; Dark.Box({ a.X, e * yi, (zt + zb) / 2 }, { a.Y, .01, (zt - zb) / 2 }); for (int32 k = 0; k < 14; ++k) { auto P = [&](int32 q, double y) { const double t = PI * q / 14; return FVector(a.X + a.Y * cos(t), e * y, Az + a.Y * sin(t)); }; Dark.Quad(P(k, yi), P(k + 1, yi), P(k + 1, w), P(k, w), FVector(a.X, e * w, Az) - P(k, w)); } }
		Ring(L[0], A); for (int32 j = 0; j + 1 < A.Num(); ++j) { FVector a = A[j], b = A[j + 1]; a.Z = b.Z = L[0].z; a.Y = FMath::Min(a.Y, L[0].w - .30); b.Y = FMath::Min(b.Y, L[0].w - .30); Dark.Quad(a, b, b * FVector(1, -1, 1), a * FVector(1, -1, 1), FVector(0, 0, -1)); }
	}
	// Panels that hug the body. Corners go round: a, b, c, d
	template <class F> static void Grid(FKit& K, const FVector2D (&c)[4], int32 Nu, int32 Nv, const FVector& Out, F P) { auto Q = [&](int32 i, int32 j) { const FVector2D q = FMath::Lerp(FMath::Lerp(c[0], c[1], double(i) / Nu), FMath::Lerp(c[3], c[2], double(i) / Nu), double(j) / Nv); return P(q.X, q.Y); }; for (int32 i = 0; i < Nu; ++i) for (int32 j = 0; j < Nv; ++j) K.Quad(Q(i, j), Q(i + 1, j), Q(i + 1, j + 1), Q(i, j + 1), Out); }
	void OnFront(FKit& K, FVector2D a, FVector2D b, FVector2D c, FVector2D d, double o, int32 Nu = 10, int32 Nv = 4) const { const FVector2D q[4] = { a, b, c, d }; Grid(K, q, Nu, Nv, FVector(1, .1 * (a.X + b.X), .2), [&](double y, double z) { return Front(y, z, o); }); }
	void Lamp(FKit& K, double y0, double y1, double z0, double z1, double o, int32 Nu = 4, int32 Nv = 2) const { for (int32 e = -1; e < 2; e += 2) OnFront(K, { e * y0, z0 }, { e * y1, z0 }, { e * y1, z1 }, { e * y0, z1 }, o, Nu, Nv); }
	void OnBack(FKit& K, double y0, double y1, double z0, double z1, double o, bool Both = true, int32 Nu = 3) const { for (int32 e = Both ? -1 : 1; e < 2; e += 2) { const FVector2D q[4] = { { e * y0, z0 }, { e * y1, z0 }, { e * y1, z1 }, { e * y0, z1 } }; Grid(K, q, Nu, 2, FVector(-1, 0, 0), [&](double y, double z) { return Rear(y, z, o); }); } }
	void OnSide(FKit& K, FVector2D a, FVector2D b, FVector2D c, FVector2D d, double o, int32 Side1 = 0, int32 Nu = 1, int32 Nv = 4) const { const FVector2D q[4] = { a, b, c, d }; for (int32 e = -1; e < 2; e += 2) if (!Side1 || Side1 == e) Grid(K, q, Nu, Nv, FVector(0, e, 0), [&](double x, double z) { return Side(x, z, e, o); }); }
	void Seam(FKit& K, double x0, double z0, double x1, double z1, double w = .005, int32 Side1 = 0) const { const FVector2D d = FVector2D(x1 - x0, z1 - z0).GetSafeNormal(), n(-d.Y * w, d.X * w); OnSide(K, FVector2D(x0, z0) - n, FVector2D(x1, z1) - n, FVector2D(x1, z1) + n, FVector2D(x0, z0) + n, .003, Side1, 6, 1); }
};
static void Pair(FKit& K, const FVector& P, const FVector& H) { K.Box(P, H); K.Box(P * FVector(1, -1, 1), H); }
static void Plate(FModel& M, double x, double z, double d, bool bFine)
{
	M.P[Body].Col = Black; M.P[Body].Box({ x, 0, z }, { .010, .175, .064 }); const double f = x + d * .012; if (!bFine) { M.P[Body].Col = Bright; M.P[Body].Box({ f, 0, z }, { .002, .165, .057 }); return; }
	M.P[Sign].Quad({ f, d * .165, z - .057 }, { f, d * -.165, z - .057 }, { f, d * -.165, z + .057 }, { f, d * .165, z + .057 }, FVector(d, 0, 0), FVector2D(.752, .998), FVector2D(.998, .877));
}
// A steel wheel as the eye sees it at speed: hand holes and nuts have run together into rings
static void Wheel(FKit& K, double x, double e, double Y, double R, double W, bool Heavy, bool Twin, bool bFine)
{
	const double w = W / 2, r = R * (Heavy ? .57 : .60); const int32 S = bFine ? 36 : 18; const FTransform T(e > 0 ? FQuat::Identity : FQuat(FVector::UpVector, PI), FVector(x, e * (Y - w), R)); FKit A; A.Col = Rubber;
	if (bFine) A.Lathe({ { r, -w }, { R - .03, -w }, { R, -w * .75 }, { R, -w * .36 }, { R - .012, -w * .34 }, { R - .012, -w * .26 }, { R, -w * .24 }, { R, w * .24 }, { R - .012, w * .26 }, { R - .012, w * .34 }, { R, w * .36 }, { R, w * .75 }, { R - .03, w * .98 }, { (R + r) / 2, w * 1.02 }, { r, w * .94 } }, S); else A.Lathe({ { r, -w }, { R - .03, -w }, { R, -w * .75 }, { R, w * .75 }, { R - .03, w }, { r, w * .94 } }, S);
	struct FR { double q, y; TL C; }; const double Dp = Twin ? -.10 : (Heavy ? .04 : -.03); TArray<FR> G; if (Heavy) G = { { 1, .94, Bright }, { .96, .90, Bright }, { .92, .55, Steel }, { .84, w > .01 ? (w + Dp - .05) / w : 0, Mat(.20f, .20f, .21f) }, { .62, (w + Dp - .02) / w, Mat(.30f, .31f, .32f) }, { .46, (w + Dp) / w, Steel }, { .40, (w + Dp + .015) / w, Bright }, { .30, (w + Dp + .02) / w, Grey }, { .26, (w + Dp + .09) / w, Grey }, { 0.001, (w + Dp + .10) / w, Steel } }; else G = { { 1, .94, Steel }, { .95, .80, Grey }, { .86, .62, Steel }, { .70, .70, Mat(.24f, .25f, .26f) }, { .52, .78, Steel }, { .24, .84, Steel }, { .20, .90, Grey }, { .001, .92, Grey } };
	for (int32 i = 0; i + 1 < G.Num(); ++i) { A.Col = (G[i].C + G[i + 1].C) * .5f; A.Col.A = 0; A.Lathe({ { G[i].q * r, G[i].y * w }, { G[i + 1].q * r, G[i + 1].y * w } }, S); }
	A.Smooth(35); K.Append(A, T); if (Twin) { K.Col = Rubber; K.Cyl({ x, e * (Y - W * 2 - .05), R }, { x, e * (Y - W - .05), R }, R, R, S); }
}
static void Well(FKit& K, double x, double e, double Y, double R, double W) { K.Col = Black; for (int32 k = 0; k < 8; ++k) { const double a = PI * (k + .5) / 9 + .10, b = a + PI / 9; K.Beam({ x + R * cos(a), e * (Y - W / 2), R * .92 + R * sin(a) }, { x + R * cos(b), e * (Y - W / 2), R * .92 + R * sin(b) }, W, .02); } }
static void LightPool(FKit& K, double Xf, double Y) // light the lamps throw on the road, only there after dark
{
	auto Q = [&](double x, double y, float a) { K.V.Add({ x, y, .035 }); K.N.Add({ 0, 0, 1 }); K.UV.Add({ 0, 0 }); K.UV1.Add({ 0, 0 }); K.C.Add(TL(1, .90f, .72f, a)); };
	const int32 Nx = 10, Ny = 8, S = K.V.Num(); for (int32 i = 0; i <= Nx; ++i) for (int32 j = 0; j <= Ny; ++j) { const double t = double(i) / Nx, v = 2. * j / Ny - 1; Q(Xf + .4 + 13 * t, v * (Y + 2.4 * t), float(FMath::Sin(PI * FMath::Pow(t, .45)) * (1 - v * v))); }
	for (int32 i = 0; i < Nx; ++i) for (int32 j = 0; j < Ny; ++j) { const int32 a = S + i * (Ny + 1) + j, b = a + Ny + 1; K.I.Append({ a, a + 1, b, a + 1, b + 1, b }); }
}
static void Soft(FKit& K, const FVector& C, const FVector& R, const TL& Col, const FQuat& Q = FQuat::Identity) { FKit B; B.Col = Col; B.Blob({ 0, 0, 0 }, R, 8, 0, 1); K.Append(B, FTransform(Q, C)); }
static void Mirror(FKit& Bd, FKit& Pt, const FVector& At, const FVector& Arm, double Hy, double Hz) // a housing on an arm, glass towards the driver
{
	for (int32 e = -1; e < 2; e += 2) { const FVector Q(1, e, 1); Bd.Col = Black; Bd.Beam(Arm * Q, At * Q, .035, .035); FKit& H = Pt; { FKit B; B.Col = H.Col; B.Blob({ 0, 0, 0 }, { .075, Hy, Hz }, 10, 0, 1); B.Deform([&](const FVector& P) { FVector R = P; R.X = FMath::Max(R.X, -.025); R.Y = FMath::Clamp(R.Y * 1.25, -Hy, Hy); R.Z = FMath::Clamp(R.Z * 1.15, -Hz, Hz); return R; }); B.Smooth(50); H.Append(B, FTransform(At * Q)); } Bd.Col = Mat(.50f, .55f, .60f); Bd.Box(At * Q + FVector(-.027, 0, 0), { .003, Hy * .82, Hz * .86 }); }
}

// ---------------------------------------------------------------- People and seats, seen through the windows of cars close by
static void Inside(FKit& K, const FCabin& c, int32 Who, bool bBack)
{
	const double Sx = c.Xrf - .36, Zs = c.Roof - 1.06, Y = .36 * c.W / .87; const TL Cloth = Mat(.055f, .056f, .062f), Trim = Mat(.035f, .036f, .040f); static const TL Skins[4] = { Mat(.52f, .32f, .22f), Mat(.60f, .40f, .30f), Mat(.30f, .17f, .10f), Mat(.56f, .36f, .26f) }, Hairs[4] = { Mat(.030f, .020f, .014f), Mat(.20f, .11f, .05f), Mat(.012f, .011f, .011f), Mat(.34f, .33f, .32f) }, Shirts[4] = { Mat(.05f, .10f, .24f), Mat(.42f, .42f, .40f), Mat(.30f, .05f, .05f), Mat(.08f, .16f, .12f) };
	FKit T; auto Seat = [&](double x, double y, double w) { Soft(T, { x, y, Zs + .06 }, { .28, w, .10 }, Cloth); Soft(T, { x - .26, y, Zs + .40 }, { .10, w, .36 }, Cloth, FQuat(FVector::RightVector, -.22)); }; auto Rest = [&](double x, double y) { Soft(T, { x - .37, y, Zs + .82 }, { .055, .13, .09 }, Cloth); };
	for (int32 e = -1; e < 2; e += 2) { Seat(Sx, e * Y, .25); Rest(Sx, e * Y); if (bBack) Rest(Sx - .92, e * Y); } if (bBack) Seat(Sx - .92, 0, c.Wr * .88); T.Col = Trim; T.Box({ c.Xc - .30, 0, c.Cowl - .10 }, { .26, c.W * .80, .07 }); T.Box({ Sx + .10, 0, Zs + .02 }, { .45, .08, .10 });
	auto Person = [&](double y, int32 q, bool bWheel) { const TL &Sk = Skins[q % 4], &Hr = Hairs[(q * 3 + 1) % 4], &Sh = Shirts[(q * 5 + 2) % 4]; const FVector H(Sx - .13, y, c.Roof - .20); Soft(T, { Sx - .13, y, Zs + .40 }, { .13, .205, .30 }, Sh, FQuat(FVector::RightVector, -.15)); Soft(T, H - FVector(.01, 0, .13), { .055, .055, .09 }, Sk); Soft(T, H, { .098, .078, .118 }, Sk); Soft(T, H + FVector(-.022, 0, .026), { .102, .088, .112 }, Hr);
		for (int32 e = -1; e < 2; e += 2) { const FVector S(Sx - .13, y + e * .20, Zs + .60), E(Sx + .06, y + e * .25, Zs + .37), W(bWheel ? Sx + .33 : Sx + .22, y + e * (bWheel ? .15 : .09), bWheel ? Zs + .50 : Zs + .22); Soft(T, (S + E) / 2, { (E - S).Size() * .62, .052, .052 }, Sh, FRotationMatrix::MakeFromX(E - S).ToQuat()); Soft(T, (E + W) / 2, { (W - E).Size() * .58, .042, .042 }, Sh, FRotationMatrix::MakeFromX(W - E).ToQuat()); Soft(T, W, { .045, .040, .045 }, Sk); } };
	Person(-Y, Who, true); if (Who & 1) Person(Y, Who + 2, false); { const FVector O(Sx + .38, -Y, Zs + .47), U(-.35, 0, .94), S(0, 1, 0); T.Col = Trim; for (int32 k = 0; k < 16; ++k) { const double a = 2 * PI * k / 16, b = 2 * PI * (k + 1) / 16; T.Beam(O + (U * cos(a) + S * sin(a)) * .18, O + (U * cos(b) + S * sin(b)) * .18, .026, .026); } T.Beam(O - S * .17, O + S * .17, .05, .02); T.Beam(O, O + FVector(.30, 0, -.12), .06, .06); }
	T.Smooth(50); K.Append(T);
}

// ---------------------------------------------------------------- Passenger cars, from the same generator as the player's
struct FRide { int32 Body; double Wb, R, W, Hx, Hy; int32 Rim, Who; };
static void Car(FModel& M, const FRide& Q, int32 Lod, float On)
{
	drift::CarSpec S; S.wheelbase = Q.Wb; S.frontWeight = .5; S.radiusF = S.radiusR = Q.R; S.widthF = S.widthR = Q.W; S.body = Q.Body; FCarLook L; L.Kit = 0; L.Wing = 0; L.Hood = 0; L.Banner = 0; FCarKits C; BuildCarBody(S, L, C, Lod == 0);
	M.P[Paint].Append(C.P[CP_Paint]); FKit& B = M.P[Body]; B.Append(C.P[CP_Dark]); B.Append(C.P[CP_Metal]); B.Append(C.MirrorFace); TL Hd(1, .94f, .82f, On); B.Append(C.P[CP_Head], FTransform::Identity, &Hd); M.P[Lod ? Dusk : Glass].Append(C.P[CP_Glass]); M.P[Tail].Append(C.P[CP_Tail]); if (Lod < 2) M.P[Sign].Append(C.P[CP_Sign]);
	if (Lod == 0) { B.Append(C.Lining); Inside(B, C.Cabin, Q.Who, Q.Body >= 10); }
	const double w = Q.W * .0005 + .012, Y = C.HalfW * .965; if (Lod == 0) { FKit W, Rm, Lt, Bl; BuildWheel(Q.R, Q.W, Q.Rim, W, Lt, Rm); BuildRimBlur(Rm, Bl); W.Append(Bl); for (FLinearColor& c : W.C) { const float k = .55f / (1 + 1.6f * c.G); c.R *= k; c.G *= k; c.B *= k; } /* traffic is always on the move */ for (int32 q = 0; q < 4; ++q) B.Append(W, FTransform(q & 1 ? FQuat::Identity : FQuat(FVector::UpVector, PI), FVector((q < 2 ? .5 : -.5) * Q.Wb, (q & 1 ? 1 : -1) * (Y - w), Q.R))); } else for (int32 q = 0; q < 4; ++q) Wheel(B, (q < 2 ? .5 : -.5) * Q.Wb, q & 1 ? 1 : -1, Y, Q.R, w * 2, false, false, Lod < 2);
	for (int32 e = -1; e < 2; e += 2) { FKit& K = M.P[e < 0 ? BlinkL : BlinkR]; const FCabin& c = C.Cabin; for (int32 q = 0; q < C.Amber.I.Num(); q += 3) if (C.Amber.V[C.Amber.I[q]].Y * e > 0) { const int32 a = C.Amber.I[q]; K.Tri(C.Amber.V[a], C.Amber.V[C.Amber.I[q + 1]], C.Amber.V[C.Amber.I[q + 2]], C.Amber.N[a]); } K.Box({ c.Xc - .168, e * (c.W * .865 + .115), c.Cowl + .055 }, { .010, .040, .005 }); }
	const double Off = (C.NoseX + C.TailX) / 2; for (FKit& K : M.P) for (FVector& v : K.V) v.X -= Off;
	if (FMath::Abs((C.NoseX - C.TailX) / 2 - Q.Hx) + FMath::Abs(C.HalfW - Q.Hy) > .02) UE_LOG(LogTemp, Warning, TEXT("DRIFTR capture traffic body %d measures %.3f x %.3f, expected %.3f x %.3f"), Q.Body, (C.NoseX - C.TailX) / 2, C.HalfW, Q.Hx, Q.Hy);
}

// ---------------------------------------------------------------- Panel van, 5.3 m
static void Van(FModel& M, int32 Lod, float On)
{
	const bool F = Lod == 0; FKit &B = M.P[Body], &P = M.P[Paint], &G = M.P[Dusk]; P.Col = TL::White; FHull H; H.Bow = .11; H.Az = .345; H.Arch = { { 1.66, .425 }, { -1.60, .425 } };
	H.L = { { .30, 2.50, -2.56, .925, .20 }, { .40, 2.61, -2.62, .950, .20 }, { .62, 2.64, -2.63, .965, .20 }, { .84, 2.62, -2.63, .970, .22 }, { .98, 2.54, -2.63, .970, .24 }, { 1.08, 2.36, -2.63, .966, .26 }, { 1.17, 2.00, -2.63, .960, .24 }, { 1.45, 1.76, -2.62, .945, .20 }, { 1.75, 1.50, -2.61, .915, .18 }, { 1.94, 1.30, -2.60, .885, .18 }, { 2.03, 1.12, -2.58, .855, .18 }, { 2.08, .90, -2.55, .815, .20 }, { 2.105, .60, -2.50, .75, .24 } }; H.Build(P, B);
	// Glass: windscreen, front doors, small panes in the back doors
	B.Col = Black; H.OnFront(B, { -.90, 1.185 }, { .90, 1.185 }, { .83, 1.955 }, { -.83, 1.955 }, .004, 16, 6); H.OnFront(G, { -.85, 1.23 }, { .85, 1.23 }, { .79, 1.915 }, { -.79, 1.915 }, .008, 16, 6);
	H.OnSide(B, { 1.80, 1.17 }, { .50, 1.17 }, { .50, 1.90 }, { 1.28, 1.90 }, .003, 0, 6); H.OnSide(G, { 1.72, 1.205 }, { .55, 1.205 }, { .55, 1.865 }, { 1.27, 1.865 }, .006, 0, 6); H.OnBack(B, .07, .76, 1.30, 1.88, .004); H.OnBack(G, .11, .72, 1.34, 1.84, .008);
	// Front: grille, bumper and lamps
	B.Col = Black; H.OnFront(B, { -.62, .74 }, { .62, .74 }, { .58, .97 }, { -.58, .97 }, .006); H.OnFront(B, { -.965, .31 }, { .965, .31 }, { .965, .60 }, { -.965, .60 }, .012, 24, 3); H.OnSide(B, { 2.42, .31 }, { 2.10, .31 }, { 2.10, .56 }, { 2.42, .56 }, .012, 0, 2); B.Col = Grey; H.OnFront(B, { -.50, .39 }, { .50, .39 }, { .47, .52 }, { -.47, .52 }, .016);
	B.Col = Steel; for (int32 k = 0; k < (F ? 3 : 1); ++k) H.OnFront(B, { -.60, .80 + k * .055 }, { .60, .80 + k * .055 }, { .60, .814 + k * .055 }, { -.60, .814 + k * .055 }, .012, 10, 1); B.Col = Black; H.Lamp(B, .63, .955, .73, 1.03, .006, 8, 4); B.Col = Mat(.32f, .33f, .36f); H.Lamp(B, .66, .92, .76, 1.00, .009, 6, 3); B.Col = TL(1, .94f, .82f, On); H.Lamp(B, .69, .80, .79, .93, .013, 3, 3); H.Lamp(B, .665, .915, .755, .772, .013, 5, 1); H.Lamp(B, .72, .82, .40, .46, .018, 2, 1);
	H.Lamp(M.P[BlinkL], 0, 0, .8, .8, .01); for (int32 e = -1; e < 2; e += 2) { FKit& K = M.P[e < 0 ? BlinkL : BlinkR]; H.OnFront(K, { e * .83, .79 }, { e * .915, .79 }, { e * .915, .97 }, { e * .83, .97 }, .012, 3, 2); const FVector2D q[4] = { { e * .83, 1.02 }, { e * .945, 1.02 }, { e * .945, 1.12 }, { e * .83, 1.12 } }; FHull::Grid(K, q, 3, 1, FVector(-1, 0, 0), [&](double y, double z) { return H.Rear(y, z, .012); }); }
	// Back: two doors, tall lamps, bumper with a step
	B.Col = Black; H.OnBack(B, .82, .955, .74, 1.40, .006); H.OnBack(M.P[Tail], .835, .945, 1.14, 1.38, .010); { FKit& T = M.P[Tail]; const TL c = T.Col; T.Col = TL(.50f, .010f, .016f, .12f); H.OnBack(T, .835, .945, .84, 1.00, .010); T.Col = c; } B.Col = Bright; H.OnBack(B, .835, .945, .76, .82, .010); B.Col = Black; B.Box({ -2.615, 0, .42 }, { .045, .93, .115 }); B.Col = Grey; B.Box({ -2.60, 0, .542 }, { .045, .60, .010 }); H.OnBack(B, .003, .009, .55, 2.0, .004); B.Box({ -2.645, -.12, 1.05 }, { .012, .055, .016 });
	Plate(M, 2.63, .46, 1, F); Plate(M, -2.655, .70, -1, F); B.Col = Black; H.OnSide(B, { 1.22, .47 }, { -1.16, .47 }, { -1.16, .60 }, { 1.22, .60 }, .012, 0, 4, 1); H.OnSide(B, { -2.04, .47 }, { -2.55, .47 }, { -2.55, .60 }, { -2.04, .60 }, .012, 0, 2, 1);
	Mirror(B, B, { 1.70, 1.075, 1.33 }, { 1.66, .95, 1.24 }, .085, .15); if (!F) { for (double x : { 1.66, -1.60 }) for (int32 e = -1; e < 2; e += 2) Wheel(B, x, e, .945, .345, .23, false, false, Lod < 2); return; }
	B.Col = Black; H.Seam(B, 1.22, .62, 1.22, 1.17); H.Seam(B, .47, .36, .47, 1.96); H.Seam(B, 1.22, .62, 1.12, .42); H.Seam(B, 1.12, .42, .47, .36); H.Seam(B, .42, .36, .42, 1.94, .005, 1); H.Seam(B, -.80, .36, -.80, 1.94, .005, 1); H.Seam(B, .42, 1.94, -.80, 1.94, .005, 1); H.Seam(B, -.80, 1.52, -2.42, 1.52, .012, 1); H.Seam(B, -2.50, .62, -2.50, 1.98, .004); H.Seam(B, 1.22, 1.17, 2.02, 1.12, .004);
	for (int32 e = -1; e < 2; e += 2) { B.Col = Black; for (double x : { .62, e > 0 ? -.68 : .62 }) { const FVector A = H.Side(x, 1.06, e, .018); B.Box(A, { .085, .014, .018 }); } for (double z : { .75, 1.25, 1.80 }) B.Box(H.Rear(e * .93, z, .012), { .012, .020, .040 }); for (double x : { 1.66, -1.60 }) { for (int32 k = 0; k < 14; ++k) { auto Q = [&](int32 q, double r, double y) { const double t = PI * q / 14; return FVector(x + r * cos(t), e * y, .345 + r * sin(t)); }; B.Quad(Q(k, .42, .975), Q(k + 1, .42, .975), Q(k + 1, .455, .972), Q(k, .455, .972), FVector(0, e, 0)); } } }
	for (int32 k = -3; k <= 3; ++k) { P.Box({ -.95, k * .20, 2.106 }, { 1.35, .018, .006 }); } B.Col = Black; for (int32 k = 0; k < 2; ++k) { const FVector A = H.Front(k ? .08 : -.70, 1.20, .02), C = H.Front(k ? .62 : -.10, 1.32, .02); B.Beam(A, C, .016, .014); } { FKit& T = M.P[Tail]; T.Box({ -2.58, 0, 2.03 }, { .012, .14, .012 }); } B.Col = Grey; B.Cyl({ -.2, 0, 2.10 }, { -.25, 0, 2.19 }, .012, .006, 8);
	for (double x : { 1.66, -1.60 }) for (int32 e = -1; e < 2; e += 2) Wheel(B, x, e, .945, .345, .23, false, false, true);
}

// ---------------------------------------------------------------- Lorries: one cab, a rigid body or a trailer behind it
static void Cab(FModel& M, FHull& H, double F, double Len, double Top, int32 Lod, float On)
{
	const bool Fi = Lod == 0; FKit &B = M.P[Body], &P = M.P[Paint], &G = M.P[Dusk]; P.Col = TL::White; const double X = F - Len, W = 1.225; H.Bow = .09; H.Az = .50; H.Rr = .10; H.Arch = { { F - 1.32, .60 } };
	H.L = { { .40, F - .06, X, W - .03, .16 }, { .50, F - .01, X, W, .17 }, { .95, F, X, W, .18 }, { 1.45, F - .01, X, W, .20 }, { 1.62, F - .05, X, W, .20 }, { 2.10, F - .13, X, W - .01, .20 }, { 2.62, F - .23, X, W - .03, .22 }, { 2.80, F - .30, X, W - .05, .26 }, { Top - .10, F - .46 - (Top - 2.95) * .55, X, W - .08, .28 }, { Top - .02, F - .62 - (Top - 2.95) * .6, X + .02, W - .16, .30 }, { Top, F - .82 - (Top - 2.95) * .6, X + .10, W - .30, .32 } }; H.Build(P, B);
	// Windscreen, side windows, sun visor
	B.Col = Black; H.OnFront(B, { -1.20, 1.60 }, { 1.20, 1.60 }, { 1.16, 2.60 }, { -1.16, 2.60 }, .004, 24, 6); H.OnFront(G, { -1.13, 1.68 }, { 1.13, 1.68 }, { 1.09, 2.54 }, { -1.09, 2.54 }, .009, 24, 6); H.OnSide(B, { F - .34, 1.60 }, { F - 1.30, 1.70 }, { F - 1.30, 2.52 }, { F - .46, 2.52 }, .003, 0, 4); H.OnSide(G, { F - .40, 1.66 }, { F - 1.25, 1.75 }, { F - 1.25, 2.47 }, { F - .50, 2.47 }, .007, 0, 4);
	for (int32 k = -8; k < 8; ++k) { auto E = [&](int32 q, double z, double o) { return H.Front(q / 8. * 1.12, z, o); }; M.P[Dusk].Quad(E(k, 2.66, .015), E(k + 1, 2.66, .015), E(k + 1, 2.54, .20), E(k, 2.54, .20), FVector(1, 0, .5)); M.P[Dusk].Quad(E(k, 2.655, .015), E(k + 1, 2.655, .015), E(k + 1, 2.535, .20), E(k, 2.535, .20), FVector(-1, 0, -.5)); }
	// Grille with bars, bumper, lamps in the corners
	B.Col = Black; H.OnFront(B, { -.80, .84 }, { .80, .84 }, { .72, 1.50 }, { -.72, 1.50 }, .006, 12, 4); B.Col = Steel; for (int32 k = 0; k < (Fi ? 6 : 3); ++k) { const double z = .90 + k * (Fi ? .10 : .20); H.OnFront(B, { -.76 + k * .004, z }, { .76 - k * .004, z }, { .76 - k * .004, z + .030 }, { -.76 + k * .004, z + .030 }, .020, 12, 1); } B.Col = Bright; H.OnFront(B, { -.14, 1.50 }, { .14, 1.50 }, { .14, 1.555 }, { -.14, 1.555 }, .014, 2, 1);
	B.Col = Black; H.OnFront(B, { -1.215, .41 }, { 1.215, .41 }, { 1.225, .56 }, { -1.225, .56 }, .012, 26, 2); H.Lamp(B, .84, 1.21, .58, .86, .008, 10, 3); B.Col = Mat(.32f, .33f, .36f); H.Lamp(B, .87, 1.17, .61, .83, .012, 8, 2); B.Col = TL(1, .94f, .82f, On); H.Lamp(B, .89, .985, .645, .80, .017, 3, 2); H.Lamp(B, 1.02, 1.10, .655, .79, .017, 3, 2); H.Lamp(B, .88, 1.17, .612, .628, .017, 6, 1); H.Lamp(B, .62, .76, .455, .52, .018, 2, 1);
	for (int32 e = -1; e < 2; e += 2) { FKit& K = M.P[e < 0 ? BlinkL : BlinkR]; H.OnFront(K, { e * 1.13, .64 }, { e * 1.20, .64 }, { e * 1.20, .82 }, { e * 1.13, .82 }, .018, 3, 2); H.OnSide(K, { F - .52, 1.18 }, { F - .66, 1.18 }, { F - .66, 1.23 }, { F - .52, 1.23 }, .012, e); }
	Plate(M, F + .012, .50, 1, Fi); Mirror(B, B, { F - .12, W + .19, 2.12 }, { F - .36, W, 2.50 }, .095, .25); B.Col = Black; for (int32 e = -1; e < 2; e += 2) B.Beam({ F - .36, e * W, 1.80 }, { F - .12, e * (W + .19), 1.92 }, .03, .03);
	if (!Fi) return;
	B.Col = Black; H.Seam(B, F - .36, 1.10, F - .36, 1.60); H.Seam(B, F - 1.36, 1.13, F - 1.36, 2.60); H.Seam(B, F - .36, 1.10, F - 1.36, 1.13); H.Seam(B, F - .50, 2.60, F - 1.36, 2.60); if (Len > 2) H.Seam(B, X + .10, 1.30, X + .10, 2.70);
	for (int32 e = -1; e < 2; e += 2) { B.Col = Black; B.Box(H.Side(F - 1.22, 1.52, e, .016), { .085, .014, .020 }); B.Beam(H.Side(F - 1.46, 1.35, e, .04), H.Side(F - 1.46, 2.35, e, .02), .025, .025); B.Col = Grey; for (int32 k = 0; k < 2; ++k) B.Box({ F - .50 + k * .04, e * (W - .03), .55 + k * .36 }, { .20, .05, .020 }); B.Col = Black; for (int32 k = 0; k < 14; ++k) { auto Q = [&](int32 q, double r, double y) { const double t = PI * q / 14; return FVector(F - 1.32 + r * cos(t), e * y, .50 + r * sin(t)); }; B.Quad(Q(k, .595, W + .012), Q(k + 1, .595, W + .012), Q(k + 1, .645, W + .010), Q(k, .645, W + .010), FVector(0, e, 0)); } }
	for (int32 k = 0; k < 3; ++k) { const FVector A = H.Front(-.85 + k * .62, 1.64, .025), C = H.Front(-.30 + k * .62, 1.80, .025); B.Beam(A, C, .020, .016); } B.Col = TL(1, .55f, .12f, On); for (int32 k = -2; k <= 2; ++k) B.Box(H.Front(k * .42, 2.76, .01), { .020, .045, .014 });
}
static void Chassis(FKit& B, double X0, double X1, double Z) { B.Col = Black; for (int32 e = -1; e < 2; e += 2) { B.Box({ (X0 + X1) / 2, e * .40, Z }, { (X1 - X0) / 2, .045, .13 }); } for (double x = X0 + .4; x < X1; x += 1.3) B.Box({ x, 0, Z }, { .05, .40, .08 }); }
// Cargo body between X0 and X1: 0 smooth box, 1 curtains with straps, 2 fridge
static void Cargo(FModel& M, double X0, double X1, double Z0, double Z1, int32 Kind, const TL& Skin, const TL& Mark, int32 Lod, float On)
{
	const bool F = Lod == 0; FKit& B = M.P[Body]; const double Xm = (X0 + X1) / 2, Hx = (X1 - X0) / 2, W = 1.245, Zm = (Z0 + Z1) / 2, Hz = (Z1 - Z0) / 2; const TL Frame = Mat(.50f, .51f, .53f); B.Col = Skin; B.Box({ Xm, 0, Zm }, { Hx - .01, W - .012, Hz - .01 }); auto Dim = [](TL c, float k) { c *= k; c.A = 0; return c; };
	B.Col = Frame; for (int32 e = -1; e < 2; e += 2) { B.Box({ Xm, e * (W - .02), Z1 - .05 }, { Hx, .024, .055 }); B.Box({ Xm, e * (W - .02), Z0 + .05 }, { Hx, .026, .07 }); for (double x : { X0 + .045, X1 - .045 }) B.Box({ x, e * (W - .03), Zm }, { .05, .034, Hz }); B.Box({ X0 + .02, 0, e < 0 ? Z0 + .05 : Z1 - .05 }, { .025, W, .055 }); B.Box({ X1 - .02, 0, e < 0 ? Z0 + .05 : Z1 - .05 }, { .025, W, .055 }); }
	// A company's colours: two leaning bands and a block of lettering
	for (int32 e = -1; e < 2; e += 2) { const double y = e * (W - .006), L = 2 * Hx, h = Z1 - Z0; auto P = [&](double u, double v) { return FVector(X1 - .10 - u * (L - .20), y, Z0 + .13 + v * (h - .25)); }; auto Band = [&](double u0, double u1, double lean, const TL& c) { B.Col = c; B.Quad(P(u0, 0), P(u1, 0), P(u1 + lean, 1), P(u0 + lean, 1), FVector(0, e, 0)); }; const double k = 1.6 / L; Band(.05, .05 + 1.4 / L, k, Mark); Band(.05 + 1.65 / L, .05 + 1.95 / L, k, Dim(Mark, .55f)); if (Kind != 1) { B.Col = Dim(Mark, .8f); const double Uw = FMath::Min(.055, .36 / L); for (int32 q = 0; q < 6; ++q) { const double u = .52 + q * Uw * 1.35; if (q == 3) continue; B.Quad(P(u, .55), P(u + Uw, .55), P(u + Uw, .78), P(u, .78), FVector(0, e, 0)); } B.Quad(P(.52, .44), P(.52 + Uw * 7.8, .44), P(.52 + Uw * 7.8, .485), P(.52, .485), FVector(0, e, 0)); } }
	if (Lod < 2) for (int32 e = -1; e < 2; e += 2) if (Kind == 1) { const int32 N = int32(Hx * 2 / .62); for (int32 k = 1; k < N; ++k) { const double x = FMath::Lerp(X0, X1, double(k) / N); B.Col = Dim(Skin, .55f); B.Box({ x, e * (W - .004), Zm }, { .022, .006, Hz - .11 }); if (F) { B.Col = Black; B.Box({ x, e * (W + .004), Z0 + .20 }, { .030, .010, .055 }); B.Box({ x, e * (W - .002), Z0 + .02 }, { .018, .008, .10 }); } } } else { const int32 N = int32(Hx * 2 / 1.22); for (int32 k = 1; k < N; ++k) { B.Col = Dim(Skin, .62f); B.Box({ FMath::Lerp(X0, X1, double(k) / N), e * (W - .005), Zm }, { .006, .004, Hz - .11 }); } if (F) { B.Col = Frame; for (int32 k = 0; k < N * 5; ++k) B.Box({ FMath::Lerp(X0 + .1, X1 - .1, (k + .5) / (N * 5.)), e * (W + .005), Z0 + .05 }, { .012, .006, .012 }); } }
	// Doors with their locking bars, lamps and red-white tape at the back
	B.Col = Dim(Skin, .5f); B.Box({ X0 - .004, 0, Zm }, { .006, .008, Hz - .10 }); if (Lod < 2) { B.Col = Bright; for (double y : { -.86, -.34, .34, .86 }) { B.Cyl({ X0 - .03, y, Z0 + .08 }, { X0 - .03, y, Z1 - .08 }, .016, .016, F ? 10 : 6); if (F) { for (double z : { Z0 + .16, Zm - .3, Zm + .5, Z1 - .18 }) B.Box({ X0 - .022, y, z }, { .016, .045, .030 }); B.Box({ X0 - .045, y + (y < 0 ? .12 : -.12), Z0 + .52 }, { .010, .14, .018 }); } } if (F) { B.Col = Black; for (int32 e = -1; e < 2; e += 2) for (int32 k = 0; k < 4; ++k) B.Box({ X0 - .008, e * (W - .035), Z0 + .30 + k * (Hz * 2 - .6) / 3 }, { .014, .055, .030 }); } }
	for (int32 k = -5; k < 5; ++k) { M.P[Tail].Col = k & 1 ? TL(.72f, .72f, .70f, .02f) : TL(.70f, .02f, .02f, .05f); M.P[Tail].Box({ X0 - .008, (k + .5) * .235, Z0 + .04 }, { .004, .1175, .028 }); } M.P[Tail].Col = TL(1, .03f, .04f, 1); Pair(M.P[Tail], { X0 - .006, W - .10, Z1 - .05 }, { .008, .055, .020 });
	if (Kind == 2) { B.Col = Mat(.60f, .61f, .62f); B.Box({ X1 + .16, 0, Z1 - .72 }, { .17, .92, .62 }); B.Col = Black; for (int32 k = 0; k < (F ? 7 : 3); ++k) B.Box({ X1 + .332, 0, Z1 - 1.18 + k * (F ? .09 : .20) }, { .004, .74, F ? .030 : .06 }); }
	B.Col = TL(1, .45f, .05f, On * .5f); for (int32 e = -1; e < 2; e += 2) for (double x = X0 + .9; x < X1 - .4; x += 2.4) B.Box({ x, e * (W + .010), Z0 - .02 }, { .055, .010, .018 });
}
static void TailBar(FModel& M, double X, double Z, bool bFine) // bumper, lamp clusters, plate and mud flaps
{
	FKit& B = M.P[Body]; B.Col = Black; B.Box({ X + .05, 0, Z }, { .05, 1.20, .065 }); Pair(B, { X + .02, .98, Z + .17 }, { .04, .23, .085 }); Pair(M.P[Tail], { X - .022, 1.06, Z + .17 }, { .006, .10, .060 }); { FKit& T = M.P[Tail]; const TL c = T.Col; T.Col = TL(.50f, .010f, .016f, .12f); Pair(T, { X - .022, .925, Z + .17 }, { .006, .026, .060 }); T.Col = c; } B.Col = Bright; Pair(B, { X - .022, .84, Z + .17 }, { .006, .040, .060 }); for (int32 e = -1; e < 2; e += 2) M.P[e < 0 ? BlinkL : BlinkR].Box({ X - .022, e * 1.18, Z + .17 }, { .006, .022, .060 }); Plate(M, X - .012, Z + .16, -1, bFine);
}
static void Rigid(FModel& M, int32 Lod, float On)
{
	const double F = 4.10, R = .49; FKit& B = M.P[Body]; FHull H; Cab(M, H, F, 2.05, 2.96, Lod, On); Chassis(B, -4.02, F - 1.9, .84); Cargo(M, -4.10, F - 2.16, 1.02, 3.48, 0, Mat(.62f, .63f, .62f), Mat(.05f, .20f, .42f), Lod, On); TailBar(M, -4.10, .56, Lod == 0);
	for (int32 e = -1; e < 2; e += 2) { Wheel(B, F - 1.32, e, 1.21, R, .29, true, false, Lod < 2); Wheel(B, -2.35, e, 1.21, R, .27, true, true, Lod < 2); Well(B, -2.35, e, 1.22, R * 1.16, .60); B.Col = Black; B.Box({ .30, e * 1.14, .62 }, { 1.30, .02, .035 }); B.Box({ .30, e * 1.14, .82 }, { 1.30, .02, .035 }); for (double x : { -.8, .3, 1.4 }) B.Box({ x, e * 1.12, .78 }, { .025, .025, .22 }); } B.Col = Steel; B.Cyl({ .3, -.86, .74 }, { 1.4, -.86, .74 }, .24, .24, 20); B.Col = Grey; B.Box({ .9, .84, .74 }, { .40, .24, .20 });
}
static void Semi(FModel& M, int32 Kind, const TL& Skin, const TL& Mark, int32 Lod, float On)
{
	const double F = 7.80, R = .51, X1 = F - 2.72, X0 = -7.80; const bool Fi = Lod == 0; FKit& B = M.P[Body]; FHull H; Cab(M, H, F, 2.28, 3.72, Lod, On); Chassis(B, F - 6.0, F - 2.2, .86); Cargo(M, X0, X1, 1.18, 3.84, Kind, Skin, Mark, Lod, On); Chassis(B, X0 + .1, X1 - 1.0, 1.02); TailBar(M, X0, .62, Fi);
	for (int32 e = -1; e < 2; e += 2)
	{
		// Side deflectors close the gap behind the cab, tanks and boxes hang between the axles
		M.P[Paint].Box({ F - 2.42, e * 1.18, 2.15 }, { .20, .018, 1.25 }); Wheel(B, F - 1.32, e, 1.21, R, .32, true, false, Lod < 2); Wheel(B, F - 5.00, e, 1.21, R, .28, true, true, Lod < 2); Well(B, F - 5.00, e, 1.22, R * 1.13, .62); for (int32 k = 0; k < 3; ++k) { const double x = X0 + 1.75 + k * 1.31; Wheel(B, x, e, 1.21, R, .36, true, false, Lod < 2); Well(B, x, e, 1.22, R * 1.13, .38); }
		if (e < 0) { B.Col = Bright; B.Cyl({ F - 4.15, e * .88, .74 }, { F - 2.55, e * .88, .74 }, .30, .30, Fi ? 28 : 14); B.Col = Black; for (double x : { F - 3.8, F - 2.9 }) B.Cyl({ x - .03, e * .88, .74 }, { x + .03, e * .88, .74 }, .306, .306, Fi ? 28 : 14); } else { B.Col = Grey; B.Box({ F - 3.0, e * .90, .74 }, { .42, .28, .26 }); B.Col = Steel; B.Cyl({ F - 4.1, e * .88, .72 }, { F - 3.55, e * .88, .72 }, .27, .27, Fi ? 24 : 12); }
		B.Col = Mat(.24f, .25f, .26f); const double a = X0 + 5.15, b = X1 - 3.1; for (double z : { .55, .78, 1.0 }) B.Box({ (a + b) / 2, e * 1.20, z }, { (b - a) / 2, .015, .055 }); for (double x : { a + .1, (a + b) / 2, b - .1 }) B.Box({ x, e * 1.16, .80 }, { .035, .025, .30 }); B.Col = Steel; B.Box({ X1 - 2.55, e * .85, .72 }, { .06, .06, .42 }); B.Box({ X1 - 2.55, e * .85, .30 }, { .12, .14, .015 });
	}
	B.Col = Black; B.Box({ F - 4.7, 0, 1.08 }, { .50, .45, .05 }); if (Fi) for (int32 k = 0; k < 3; ++k) { const TL c[3] = { Mat(.45f, .03f, .03f), Mat(.05f, .12f, .40f), Mat(.03f, .03f, .03f) }; B.Col = c[k]; FVector P(F - 2.28, -.25 + k * .25, 1.75); for (int32 q = 1; q <= 8; ++q) { const double t = q / 8.; const FVector N(FMath::Lerp(F - 2.28, X1, t), -.25 + k * .25, 1.75 - .30 * FMath::Sin(PI * t)); B.Beam(P, N, .022, .022); P = N; } }
}

// ---------------------------------------------------------------- Coach, 11.9 m
static void Coach(FModel& M, int32 Lod, float On)
{
	const bool Fi = Lod == 0; const double F = 5.93, W = 1.25; FKit &B = M.P[Body], &P = M.P[Paint], &G = M.P[Dusk]; P.Col = TL::White; FHull H; H.Bow = .13; H.Rr = .16; H.Az = .50; H.Arch = { { F - 2.70, .60 }, { -F + 3.05, .60 } };
	H.L = { { .30, F - .10, -F + .06, W - .03, .22 }, { .42, F - .02, -F + .01, W, .24 }, { .80, F, -F, W, .24 }, { 1.30, F - .02, -F, W, .24 }, { 2.00, F - .10, -F + .02, W - .005, .24 }, { 2.70, F - .24, -F + .06, W - .02, .25 }, { 2.95, F - .33, -F + .10, W - .045, .27 }, { 3.10, F - .46, -F + .18, W - .10, .30 }, { 3.18, F - .64, -F + .30, W - .20, .32 }, { 3.21, F - .90, -F + .50, W - .36, .34 } }; H.Build(P, B);
	// Glass runs round the whole coach in one dark band
	B.Col = Black; H.OnFront(B, { -1.24, 1.12 }, { 1.24, 1.12 }, { 1.20, 2.94 }, { -1.20, 2.94 }, .004, 28, 8); H.OnFront(G, { -1.17, 1.20 }, { 1.17, 1.20 }, { 1.13, 2.62 }, { -1.13, 2.62 }, .009, 28, 8); H.OnSide(B, { F - .30, 1.42 }, { -F + .40, 1.52 }, { -F + .40, 2.74 }, { F - .52, 2.74 }, .004, 0, 16); H.OnBack(B, .0, 1.04, 1.75, 2.72, .004, true, 6); H.OnBack(G, .0, .96, 1.82, 2.66, .008, true, 6);
	for (int32 k = 0; k < 7; ++k) { const double a = F - 1.50 - k * 1.40, b = a - 1.34; for (int32 e = -1; e < 2; e += 2) if (!(e > 0 && k == 6)) H.OnSide(G, { a, 1.56 }, { b, 1.56 }, { b, 2.68 }, { a, 2.68 }, .008, e, 2, 4); } H.OnSide(G, { F - .38, 1.48 }, { F - 1.42, 1.50 }, { F - 1.42, 2.68 }, { F - .56, 2.68 }, .008, -1, 3, 4);
	B.Col = TL(1, .55f, .08f, FMath::Max(.35f, On)); for (int32 k = 0; k < 11; ++k) if (k != 3 && k != 8) { const double y = .62 - k * .115; H.OnFront(B, { y, 2.74 }, { y - .085, 2.74 }, { y - .085, 2.86 }, { y, 2.86 }, .012, 1, 1); } // destination, too small to read
	// Coloured skirt, bumper and lamps
	B.Col = Mat(.05f, .28f, .30f); H.OnSide(B, { F - .30, 1.00 }, { -F + .30, 1.00 }, { -F + .30, 1.16 }, { F - .30, 1.16 }, .006, 0, 24, 1); { const FVector2D q[4] = { { -3.2, 1.16 }, { -4.6, 1.16 }, { -5.4, 3.0 }, { -4.6, 3.0 } }; H.OnSide(B, q[0], q[1], q[2], q[3], .0095, 0, 4, 12); } B.Col = Black; H.OnFront(B, { -1.24, .31 }, { 1.24, .31 }, { 1.24, .50 }, { -1.24, .50 }, .010, 28, 2); H.OnFront(B, { -.55, .62 }, { .55, .62 }, { .50, .78 }, { -.50, .78 }, .008, 8, 1);
	H.Lamp(B, .70, 1.20, .60, .92, .008, 12, 4); B.Col = Mat(.32f, .33f, .36f); H.Lamp(B, .74, 1.15, .64, .88, .012, 10, 3); B.Col = TL(1, .94f, .82f, On); H.Lamp(B, .77, .87, .68, .84, .017, 3, 2); H.Lamp(B, .91, 1.01, .68, .84, .017, 3, 2); H.Lamp(B, .75, 1.15, .635, .652, .017, 8, 1);
	for (int32 e = -1; e < 2; e += 2) { FKit& K = M.P[e < 0 ? BlinkL : BlinkR]; H.OnFront(K, { e * 1.06, .69 }, { e * 1.15, .69 }, { e * 1.15, .85 }, { e * 1.06, .85 }, .018, 3, 2); const FVector2D q[4] = { { e * 1.01, 1.30 }, { e * 1.15, 1.30 }, { e * 1.15, 1.42 }, { e * 1.01, 1.42 } }; FHull::Grid(K, q, 3, 1, FVector(-1, 0, 0), [&](double y, double z) { return H.Rear(y, z, .012); }); }
	B.Col = Black; H.OnBack(B, .98, 1.18, .88, 1.68, .006); H.OnBack(M.P[Tail], 1.01, 1.15, 1.45, 1.63, .012); H.OnBack(M.P[Tail], 1.01, 1.15, 1.08, 1.26, .012); B.Col = Bright; H.OnBack(B, 1.01, 1.15, .93, 1.03, .012); M.P[Tail].Box(H.Rear(0, 2.80, .01), { .010, .20, .016 }); B.Col = Black; H.OnBack(B, 0, 1.23, .31, .52, .010); H.OnBack(B, 0, .80, .92, 1.45, .006); B.Col = Grey; for (int32 k = 0; k < (Fi ? 9 : 4); ++k) H.OnBack(B, 0, .76, .96 + k * (Fi ? .053 : .12), .985 + k * (Fi ? .053 : .12), .012, true, 1);
	Plate(M, F + .015, .42, 1, Fi); Plate(M, -F - .015, .68, -1, Fi); B.Col = Mat(.55f, .56f, .58f); { FKit A; A.Col = B.Col; A.Blob({ 0, 0, 0 }, { 1.75, .92, .17 }, 10, 0, 1); A.Deform([](const FVector& q) { return FVector(FMath::Clamp(q.X * 1.2, -1.6, 1.6), FMath::Clamp(q.Y * 1.25, -.85, .85), FMath::Clamp(q.Z * 1.3, -.02, .13)); }); A.Smooth(45); B.Append(A, FTransform(FVector(-1.4, 0, 3.20))); }
	for (int32 e = -1; e < 2; e += 2) { B.Col = Black; const FVector A(F - .30, e * 1.10, 2.92), C(F + .20, e * 1.27, 2.86), D(F + .20, e * 1.30, 2.60); B.Beam(A, C, .05, .05); B.Beam(C, D, .05, .05); B.Box({ F + .19, e * 1.30, 2.34 }, { .055, .10, .27 }); B.Col = Mat(.50f, .55f, .60f); B.Box({ F + .132, e * 1.30, 2.34 }, { .003, .08, .24 }); Wheel(B, F - 2.70, e, 1.225, .50, .30, true, false, Lod < 2); Wheel(B, -F + 3.05, e, 1.225, .50, .28, true, true, Lod < 2); }
	if (!Fi) return; const double Dx[2] = { F - .42, F - 1.42 }; B.Col = Black; for (double x : Dx) H.Seam(B, x, .40, x, 2.70, .008, 1); H.Seam(B, (Dx[0] + Dx[1]) / 2, .40, (Dx[0] + Dx[1]) / 2, 2.70, .008, 1); H.OnSide(G, { F - .46, .62 }, { F - 1.38, .62 }, { F - 1.38, 2.66 }, { F - .60, 2.66 }, .0085, 1, 3, 6); // entrance on the kerb side
	for (int32 k = 0; k < 4; ++k) { const double x = 2.35 - k * 1.28; H.Seam(B, x, .40, x, .98, .005); } H.Seam(B, 2.35, .98, -1.49, .98, .005); for (int32 k = 0; k < 3; ++k) for (int32 e = -1; e < 2; e += 2) B.Box(H.Side(1.71 - k * 1.28, .88, e, .010), { .07, .010, .018 });
	for (int32 k = 0; k < 2; ++k) { const FVector A = H.Front(k ? .10 : -.95, 1.17, .02), C = H.Front(k ? .92 : -.12, 1.42, .02); B.Beam(A, C, .022, .018); } B.Col = Mat(.05f, .05f, .055f); for (double x : { 2.6, -4.6 }) B.Box({ x, 0, 3.225 }, { .35, .35, .025 }); B.Col = TL(1, .45f, .05f, On * .5f); for (int32 e = -1; e < 2; e += 2) for (int32 k = 0; k < 4; ++k) B.Box(H.Side(3.9 - k * 2.6, .56, e, .006), { .055, .008, .018 });
}
}

void ADriftWorld::MakeTraffic()
{
	using namespace TrafficModel; const double T0 = FPlatformTime::Seconds(); const FMood& Md = MoodDef(Mood); const float On = Md.Lamps ? 1.f : .12f; auto& Tr = Traffic; Tr.types = drift::TrafficTypes(); UMaterialInstanceDynamic* Bd = Surf(0, .34f, 5, 0); Bd->SetScalarParameterValue(TEXT("Spec"), .6f); auto Glassy = [&](const TCHAR* N) { UMaterialInstanceDynamic* M = DriftMID(this, N); Keep.Add(M); M->SetVectorParameterValue(TEXT("Sky"), FMath::Lerp(Md.Mid, Md.Horizon, .5f)); return M; }; UMaterialInstanceDynamic *Gl = Glassy(TEXT("M_GlassClear")), *Ds = Glassy(TEXT("M_Glass"));
	for (int32 i = 0; i < 2; ++i) { TailMat[i] = Surf(0, .25f, i ? 9.f : (Md.Lamps ? 1.8f : .25f), 0); BlinkMat[i] = Surf(0, .25f, i ? 8.f : .05f, 0); } UMaterialInstanceDynamic* Sg = DriftMID(this, TEXT("M_Sign")); Keep.Add(Sg); Sg->SetScalarParameterValue(TEXT("Glow"), Md.Lamps ? .45f : .85f); UMaterialInstanceDynamic* Po = DriftMID(this, TEXT("M_Glow")); Keep.Add(Po); Po->SetScalarParameterValue(TEXT("Glow"), .10f);
	// Paints: ordinary colours first, then the ones firms like
	struct FCoat { TL C; float Metal; }; static const FCoat Coats[] = { { Mat(.60f, .61f, .62f), 0 }, { Mat(.42f, .44f, .46f), .7f }, { Mat(.15f, .16f, .175f), .7f }, { Mat(.012f, .012f, .014f), .2f }, { Mat(.025f, .060f, .17f), .5f }, { Mat(.36f, .018f, .020f), .2f }, { Mat(.24f, .27f, .29f), .6f }, { Mat(.07f, .11f, .085f), .5f }, { Mat(.42f, .36f, .27f), .5f }, { Mat(.10f, .22f, .36f), .5f }, { Mat(.16f, .065f, .03f), .5f }, { Mat(.52f, .20f, .02f), .1f }, { Mat(.70f, .43f, .02f), 0 }, { Mat(.03f, .16f, .09f), 0 }, { Mat(.04f, .13f, .36f), 0 } };
	TrafficPaint.Reset(); for (const FCoat& c : Coats) { auto* P = DriftMID(this, TEXT("M_Paint")); P->SetVectorParameterValue(TEXT("C1"), c.C); P->SetVectorParameterValue(TEXT("C2"), c.C); P->SetScalarParameterValue(TEXT("Rough"), .40f); P->SetScalarParameterValue(TEXT("Metal"), c.Metal); P->SetScalarParameterValue(TEXT("Gloss"), 1); TrafficPaint.Add(P); }
	const TArray<int32> Usual = { 0, 0, 0, 1, 1, 1, 2, 2, 2, 3, 3, 4, 4, 5, 6, 6, 7, 8, 9, 10 }, Vivid = { 0, 0, 1, 3, 5, 5, 9, 9, 11, 12, 13, 14 }, Work = { 0, 0, 0, 0, 1, 2, 14 }, Post = { 12, 12, 5, 11, 13, 0 }, Haul = { 0, 0, 5, 14, 13, 12, 2 }, Tour = { 0, 0, 1, 14, 8 }; TrafficCols.Reset(); TrafficMesh.Reset();
	static const FRide Rides[9] = { { 10, 2.62, .318, 205, 2.223, .875, 1, 0 }, { 11, 2.64, .345, 215, 2.252, .895, 0, 1 }, { 12, 2.80, .330, 225, 2.38, .885, 3, 2 }, { 13, 2.51, .300, 185, 2.055, .86, 4, 3 }, { 14, 2.50, .290, 175, 2.09, .82, 4, 4 }, { 15, 2.75, .365, 235, 2.298, .91, 0, 5 }, { 16, 2.80, .330, 225, 2.38, .885, 1, 6 }, { 2, 0, 0, 0, 2.143, .89, 2, 7 }, { 17, 2.64, .318, 205, 2.252, .895, 3, 8 } };
	const int32 Nt = int32(Tr.types.size()); TArray<FModel> All; All.SetNum(Nt * 3); drift::Catalogue();
	ParallelFor(Nt * 3, [&](int32 q)
		{
			const int32 i = q / 3, l = q % 3; FModel& m = All[q]; const drift::TrafficType& t = Tr.types[i];
			if (i < 9) { FRide R = Rides[i]; if (i == 7) { const auto& S = drift::Catalogue()[2]; R.Wb = S.wheelbase; R.R = S.radiusF; R.W = S.widthF; } Car(m, R, l, On); }
			else if (i == 9 || i == 11) Van(m, l, On); else if (i == 10) Rigid(m, l, On); else if (i == 13) Coach(m, l, On); else if (i == 12) Semi(m, 1, Mat(.05f, .13f, .30f), Mat(.60f, .61f, .62f), l, On); else Semi(m, 2, Mat(.66f, .67f, .67f), Mat(.04f, .26f, .15f), l, On);
			if (Md.Lamps && l < 2) LightPool(m.P[Pool], t.hx, t.hy * .8); m.Scale(100);
		}, EParallelForFlags::Unbalanced);
	const double T1 = FPlatformTime::Seconds(); FString Say; for (int32 i = 0; i < Nt; ++i)
	{
		FModel* M = &All[i * 3];
		TArray<TArray<const FKit*>> Ls; for (int32 l = 0; l < 3; ++l) { FModel& m = M[l]; TArray<const FKit*> K; for (FKit& k : m.P) K.Add(&k); Ls.Add(K); int32 n = 0; for (const FKit& k : m.P) n += k.I.Num() / 3; Say += FString::Printf(TEXT("%s%d"), l == 0 ? TEXT("  ") : TEXT("/"), n); }
		const bool Big = Tr.types[i].heavy; UStaticMesh* S = FKit::ToMeshLods(this, { Bd, Gl, TailMat[0], BlinkMat[0], BlinkMat[0], TrafficPaint[0], Ds, Sg, Po }, Ls, { 1, Big ? .30f : .16f, Big ? .12f : .055f }); Keep.Add(S); TrafficMesh.Add(S); TrafficCols.Add(i == 3 || i == 4 || i == 7 ? Vivid : i < 9 ? Usual : i == 9 ? Work : i == 11 ? Post : i == 13 ? Tour : Haul);
	}
	UE_LOG(LogTemp, Display, TEXT("DRIFTR capture traffic built in %.2f s (shapes %.2f), triangles near/mid/far:%s"), FPlatformTime::Seconds() - T0, T1 - T0, *Say);
}
void ADriftWorld::ShowTraffic()
{
	while (TrafficC.Num() < int32(Traffic.cars.size())) { UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this); C->SetMobility(EComponentMobility::Movable); C->SetupAttachment(RootComponent); C->SetStaticMesh(TrafficMesh[Traffic.cars[TrafficC.Num()].type]); C->SetCollisionEnabled(ECollisionEnabled::NoCollision); C->RegisterComponent(); TrafficC.Add(C); TrafficLit.Add(-1); }
	const bool Fl = FMath::Fmod(GetWorld()->GetTimeSeconds(), .72) < .36;
	static const TArray<double> Row = [] { TArray<double> R; FString Q; if (FParse::Value(FCommandLine::Get(), TEXT("dfleet="), Q, false)) { TArray<FString> F; Q.ParseIntoArray(F, TEXT(",")); for (const FString& f : F) R.Add(FCString::Atod(*f)); } return R; }(); // -dfleet=first,count,turn,step along,first lane offset,step across: the models lined up for a picture
	for (int32 i = 0; i < TrafficC.Num(); ++i)
	{
		drift::TrafficCar c = Traffic.cars[i]; UStaticMeshComponent* C = TrafficC[i]; if (Row.Num() > 5) { c.on = i < Row[1]; c.type = (int32(Row[0]) + i) % 15; const drift::Node n = Course.At(.25 * Course.length + i * Row[3]); c.s = n.s; c.pos = n.p + n.right * (Row[4] + i * Row[5]); c.yaw = FMath::Atan2(n.dir.y, n.dir.x) + FMath::DegreesToRadians(Row[2]); c.brake = false; c.blink = 0; c.loose = false; }
		const bool Was = C->IsVisible(); if (Was != c.on) C->SetVisibility(c.on); if (!c.on) continue; if (C->GetStaticMesh() != TrafficMesh[c.type]) { C->SetStaticMesh(TrafficMesh[c.type]); TrafficLit[i] = -1; }
		const drift::Node n = Course.At(c.s); const FVector F = FVector(FMath::Cos(c.yaw), FMath::Sin(c.yaw), 0), D(n.dir.x, n.dir.y, n.dir.z); const FVector Fw(F.X, F.Y, D.Z * (F.X * D.X + F.Y * D.Y)); C->SetWorldLocationAndRotation(FVector(c.pos.x, c.pos.y, c.pos.z) * 100, FRotationMatrix::MakeFromX(Fw).ToQuat(), false, nullptr, Was ? ETeleportType::None : ETeleportType::ResetPhysics);
		const bool Haz = c.loose; const int32 R = Haz ? 3 : (c.blink * c.dir > 0 ? 1 : 0) | (c.blink * c.dir < 0 ? 2 : 0); const int32 St = (c.brake ? 1 : 0) | (Fl ? R << 1 : 0); // oncoming lanes are mirrored, so "right" swaps with them
		if (TrafficLit[i] < 0) { const TArray<int32>& Pc = TrafficCols[c.type]; C->SetMaterial(TrafficModel::Paint, TrafficPaint[Pc[(uint32(i) * 2654435761u >> 12) % Pc.Num()]]); } // the number of the car picks its colour, so online everybody sees the same one
		if (TrafficLit[i] != St) { TrafficLit[i] = St; C->SetMaterial(TrafficModel::Tail, TailMat[St & 1]); C->SetMaterial(TrafficModel::BlinkR, BlinkMat[(St >> 1) & 1]); C->SetMaterial(TrafficModel::BlinkL, BlinkMat[(St >> 2) & 1]); }
	}
}
