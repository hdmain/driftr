// The Bayline Expressway: an eight-lane orbital road with live traffic.
#include "World/DriftWorld.h"
#include "Camera/PlayerCameraManager.h"
#include "Car/CarMesh.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"

using HL = FLinearColor; using HW = drift::Highway;
static HL Mt(float R, float G, float B) { return HL(R, G, B, 0); }
static FVector V2(const drift::V3& P) { return FVector(P.x, P.y, P.z); }

void ADriftWorld::StartTraffic(const drift::Player& P)
{
	if (Place != EPlace::Highway) return; if (Net) { if (Traffic.cars.empty()) Traffic.Bind(&Course); } else Traffic.Start(&Course, 64, 46, P);
	ShowTraffic();
}
void ADriftWorld::StepTraffic(float Dt, const drift::Player& P)
{
	if (Place != EPlace::Highway) return; if (Net) { Net->Feed(Traffic, drift::net::Now()); Traffic.Follow(Dt, P); } else { if (Traffic.cars.empty()) return; Traffic.Step(Dt, P); } ShowTraffic();
}
void ADriftWorld::RoadLights()
{
	// A few dozen real lights follow the driver down the road. The poles further off are only bright lamps.
	if (!RoadLamp.Num()) return; APlayerController* C = GetWorld()->GetFirstPlayerController(); if (!C || !C->PlayerCameraManager) return; const FVector P = C->PlayerCameraManager->GetCameraLocation(); const int32 N = LampHead.Num() / 2; double B = 1e18; int32 Bi = LampAt; auto Look = [&](int32 i) { const double d = FVector::DistSquared2D(LampHead[i * 2], P); if (d < B) { B = d; Bi = i; } }; if (LampAt < 0) for (int32 i = 0; i < N; ++i) Look(i); else { for (int32 k = -4; k <= 4; ++k) Look((LampAt + k + N) % N); if (B > 2.5e8) { LampAt = -1; return; } } if (Bi == LampAt) return; LampAt = Bi;
	const int32 H = RoadLamp.Num() / 2; for (int32 k = -H / 2; k < H - H / 2; ++k) { const int32 p = (Bi + k + N) % N, s = ((Bi + k) % H + H) % H; for (int32 e = 0; e < 2; ++e) RoadLamp[s * 2 + e]->SetWorldLocation(LampHead[p * 2 + e]); }
}

void ADriftWorld::BuildHighway()
{
	const FMood& M = MoodDef(Mood); Course = drift::MakeHighway(); const int32 N = int32(Course.n.size()); auto Nd = [&](int32 i) -> const drift::Node& { return Course.n[((i % N) + N) % N]; };
	auto At = [&](int32 i, double lat, double up) { const auto& q = Nd(i); return (V2(q.p) + V2(q.right) * lat + FVector(0, 0, up)) * 100; }; auto Z0 = [&](int32 i, double lat) { FVector P = At(i, lat, 0); P.Z = 0; return P; };
	const double R0 = HW::Median + .3, R1 = HW::Right, L0 = HW::Mirror(R0), L1 = HW::Mirror(R1); FKit Rd, Ln, Br, Bank, Wl, Rail, Pst;
	for (int32 i = 0; i < N; ++i)
	{
		const double s0 = Nd(i).s, s1 = s0 + 8; const FVector2D U0(900, s0), U1(900, s1); for (int32 q = 0; q < 2; ++q) { const double a = q ? L1 : R0, b = q ? L0 : R1; for (int32 k = 0; k < 4; ++k) { const double x0 = FMath::Lerp(a, b, k / 4.), x1 = FMath::Lerp(a, b, (k + 1) / 4.); Rd.Quad(At(i, x0, 0), At(i, x1, 0), At(i + 1, x1, 0), At(i + 1, x0, 0), FVector::UpVector, U0, U1); } }
		Rd.Quad(At(i, L0, 0), At(i, R0, 0), At(i + 1, R0, 0), At(i + 1, L0, 0), FVector::UpVector, U0, U1);
		for (int32 q = 0; q < 2; ++q) { auto X = [&](double l) { return q ? HW::Mirror(l) : l; }; auto Str = [&](double l, double w, double t0, double t1) { const FVector A = At(i, X(l - w), .015), B = At(i, X(l + w), .015), C = At(i + 1, X(l + w), .015), D = At(i + 1, X(l - w), .015); Ln.Quad(FMath::Lerp(A, D, t0), FMath::Lerp(B, C, t0), FMath::Lerp(B, C, t1), FMath::Lerp(A, D, t1), FVector::UpVector); };
			Ln.Col = Mt(.74f, .74f, .72f); Str(7.45, .10, 0, 1); Ln.Col = Mt(.80f, .50f, .07f); Str(-7.45, .10, 0, 1); Ln.Col = Mt(.74f, .74f, .72f); if (i % 2 == 0) for (double l : { -3.6, 0., 3.6 }) Str(l, .075, 0, .8);
			// Steel guard rail with posts and reflectors
			const double g = X(R1), sd = q ? -1 : 1; const FVector In = -V2(Nd(i).right) * sd; Rail.Col = Mt(.58f, .60f, .62f); for (int32 k = 0; k < 2; ++k) { const double z = .46 + k * .22; Rail.Quad(At(i, g, z), At(i + 1, g, z), At(i + 1, g + sd * .05, z + .08), At(i, g + sd * .05, z + .08), In); Rail.Quad(At(i, g + sd * .05, z + .08), At(i + 1, g + sd * .05, z + .08), At(i + 1, g, z + .16), At(i, g, z + .16), In); Rail.Quad(At(i, g + sd * .10, z), At(i + 1, g + sd * .10, z), At(i + 1, g + sd * .10, z + .16), At(i, g + sd * .10, z + .16), -In); }
			for (int32 k = 0; k < 2; ++k) { const FVector A = FMath::Lerp(At(i, g + sd * .16, 0), At(i + 1, g + sd * .16, 0), k * .5); Pst.Col = Mt(.32f, .33f, .35f); Pst.Box(A + FVector(0, 0, 40), { 5, 5, 45 }); } Pst.Col = HL(1, .55f, .10f, M.Lamps ? .9f : .1f); Pst.Box(At(i, g + sd * .02, .92), { 4, 4, 5 });
			// Verge down to the plain
			const double h = Nd(i).p.z, h1 = Nd(i + 1).p.z; Bank.Col = Mt(.095f, .135f, .055f); Bank.Quad(At(i, g, -.01), At(i, g + sd * 2, -.12), At(i + 1, g + sd * 2, -.12), At(i + 1, g, -.01), FVector::UpVector); Bank.Quad(At(i, g + sd * 2, -.12), Z0(i, g + sd * (3 + h * 1.9)), Z0(i + 1, g + sd * (3 + h1 * 1.9)), At(i + 1, g + sd * 2, -.12), FVector::UpVector);
		}
		// Concrete median, sloped like the real thing
		{ const double c = HW::Median; const double P[4][2] = { {.32,0},{.20,.28},{.10,.95},{0,.95} }; Br.Col = Mt(.46f, .46f, .45f); for (int32 e = -1; e < 2; e += 2) for (int32 k = 0; k < 3; ++k) Br.Quad(At(i, c + e * P[k][0], P[k][1]), At(i + 1, c + e * P[k][0], P[k][1]), At(i + 1, c + e * P[k + 1][0], P[k + 1][1]), At(i, c + e * P[k + 1][0], P[k + 1][1]), k == 2 ? FVector::UpVector : V2(Nd(i).right) * e + FVector(0, 0, .2)); }
		Wl.Quad(At(i, HW::Left - .1, -.4), At(i + 1, HW::Left - .1, -.4), At(i + 1, HW::Left - .1, 3.2), At(i, HW::Left - .1, 3.2), V2(Nd(i).right)); Wl.Quad(At(i, R1, -.4), At(i + 1, R1, -.4), At(i + 1, R1, 3.2), At(i, R1, 3.2), -V2(Nd(i).right));
	}
	UMaterialInstanceDynamic* Rm = DriftMID(this, TEXT("M_Road")); Keep.Add(Rm); Rm->SetScalarParameterValue(TEXT("Mode"), 0); Rm->SetScalarParameterValue(TEXT("Half"), 5); Rm->SetScalarParameterValue(TEXT("Wet"), Mood == EMood::Midnight ? .25f : M.Wet); Rd.Smooth(50); Add(Rd, Rm, GroundCol); Add(Ln, Surf(.35f, .6f), NoCol, false); Br.Smooth(20); Add(Br, Surf(.8f, .85f)); Rail.Smooth(20); UMaterialInstanceDynamic* Rs = Surf(.15f, .38f); Rs->SetScalarParameterValue(TEXT("Metal"), .6f); Add(Rail, Rs); Add(Pst, Surf(.2f), NoCol, false); Bank.Smooth(60); Add(Bank, Surf(.9f), GroundCol, true, TEXT("Dirt")); if (auto* P = Add(Wl, DriftMat(TEXT("M_Surface")), WallCol, false)) P->SetVisibility(false);

	// The plain, and the bay the road runs round
	{ FKit G; G.Col = Mt(.085f, .120f, .050f); const double E = 5200; for (int32 i = -8; i < 8; ++i) for (int32 j = -8; j < 8; ++j) { const double q = E / 8; G.Quad(FVector(i * q, j * q, -.05) * 100, FVector((i + 1) * q, j * q, -.05) * 100, FVector((i + 1) * q, (j + 1) * q, -.05) * 100, FVector(i * q, (j + 1) * q, -.05) * 100, FVector::UpVector); } Add(G, Surf(1), GroundCol, false, TEXT("Dirt")); }
	auto Shore = [](double t) { return 700 + 60 * FMath::Sin(t * 3 + 2) + 35 * FMath::Sin(t * 7) + 14 * FMath::Sin(t * 17 + 1); }; { FKit W, S; S.Col = Mt(.30f, .27f, .20f); for (int32 k = 0; k < 180; ++k) { const double a = 2 * PI * k / 180, b = 2 * PI * (k + 1) / 180; auto P = [&](double t, double r, double z) { return FVector(FMath::Cos(t) * r, FMath::Sin(t) * r, z) * 100; }; W.Tri(P(0, 0, .35), P(a, Shore(a), .35), P(b, Shore(b), .35), FVector::UpVector); S.Quad(P(a, Shore(a) - 6, .2), P(b, Shore(b) - 6, .2), P(b, Shore(b) + 12, .9), P(a, Shore(a) + 12, .9), FVector::UpVector); S.Quad(P(a, Shore(a) + 12, .9), P(b, Shore(b) + 12, .9), P(b, Shore(b) + 30, -.1), P(a, Shore(a) + 30, -.1), FVector::UpVector); } UMaterialInstanceDynamic* Wm = DriftMID(this, TEXT("M_Water")); Wm->SetVectorParameterValue(TEXT("Deep"), FMath::Lerp(M.Zenith, HL(.01f, .05f, .06f), .6f) * .5f); Keep.Add(Wm); Add(W, Wm, NoCol, false); Add(S, Surf(.8f), NoCol, false); }

	// How built-up it is at an angle round the loop: towers on one side, villages and woods on the other
	auto Town = [](double t) { return FMath::Clamp(.5 + 1.1 * FMath::Cos(t - .75), 0., 1.); }; auto Clear = [&](double x, double y, double need) { const drift::Node& q = Course.n[Course.Nearest(drift::V3(x, y, 12), -1, 0)]; const double d = (x - q.p.x) * q.right.x + (y - q.p.y) * q.right.y; return d > 0 ? d > need + 11 : -d > need + 29; };
	TArray<FTransform> Bd; FKit Rf; for (int32 i = 0; i < 1500; ++i)
	{
		const int32 k = Rng.RandHelper(N); const auto& q = Nd(k); const double t = FMath::Atan2(q.p.y, q.p.x), T = Town(t); const bool In = Rng.FRand() < .45; const double l = In ? 50 + Rng.FRand() * 170 : -(66 + FMath::Square(Rng.FRand()) * 620); const double x = q.p.x + q.right.x * l, y = q.p.y + q.right.y * l, rr = FMath::Sqrt(x * x + y * y); if (rr < Shore(FMath::Atan2(y, x)) + 45 || Rng.FRand() > .12 + T) continue;
		const double w = T > .45 ? Rng.FRandRange(9, 19) : Rng.FRandRange(4.5, 8), d = T > .45 ? Rng.FRandRange(9, 19) : Rng.FRandRange(4.5, 7), h = T > .45 ? (9 + 62 * T * FMath::Pow(Rng.FRand(), 1.7)) : Rng.FRandRange(2.6, 4.8); if (!Clear(x, y, FMath::Max(w, d) * 1.45 + q.p.z * 1.9)) continue;
		const double Yw = FMath::RadiansToDegrees(FMath::Atan2(q.dir.y, q.dir.x)); Bd.Add(FTransform(FRotator(0, Yw, 0), FVector(x, y, h) * 100, FVector(w, d, h) * 2)); const FQuat Q = FRotator(0, Yw, 0).Quaternion(); if (h < 5) { Rf.Col = (i & 1) ? Mt(.30f, .11f, .07f) : Mt(.12f, .12f, .14f); auto P = [&](double a, double b, double c) { return FVector(x, y, 0) * 100 + Q.RotateVector(FVector(a * (w + .5), b * (d + .5), c)) * 100; }; const double z = h * 2, r = z + d * .55; for (int32 e = -1; e < 2; e += 2) { Rf.Quad(P(-1, e, z), P(1, e, z), P(1, 0, r), P(-1, 0, r), Q.RotateVector(FVector(0, e, 1.4))); Rf.Tri(P(e, -1, z), P(e, 1, z), P(e, 0, r), Q.RotateVector(FVector(e, 0, 0))); } }
	}
	UMaterialInstanceDynamic* Bm = DriftMID(this, TEXT("M_Building")); Keep.Add(Bm); Bm->SetScalarParameterValue(TEXT("Lit"), M.Lit); Bm->SetScalarParameterValue(TEXT("Emis"), M.Lamps ? 1.8f : .4f); if (!M.Lamps || Mood == EMood::Sunset) { Bm->SetVectorParameterValue(TEXT("ColA"), HL(.42f, .43f, .45f)); Bm->SetVectorParameterValue(TEXT("ColB"), HL(.62f, .56f, .50f)); Bm->SetVectorParameterValue(TEXT("Glass"), HL(.10f, .15f, .20f)); } Inst(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")), Bd, 0, true, Bm); Add(Rf, Surf(.6f), NoCol, false);
	{ TArray<FTransform> Tf[6]; for (int32 i = 0; i < 9000; ++i) { const auto& q = Nd(Rng.RandHelper(N)); const double T = Town(FMath::Atan2(q.p.y, q.p.x)); if (Rng.FRand() < T * .82) continue; const double u = Rng.FRand(), l = Rng.FRand() < .42 ? 14 + q.p.z * 1.3 + 150 * u * u : -(32 + q.p.z * 1.3 + 230 * u * u); const double x = q.p.x + q.right.x * l + Rng.FRandRange(-5, 5), y = q.p.y + q.right.y * l + Rng.FRandRange(-5, 5); if (FMath::Sqrt(x * x + y * y) < Shore(FMath::Atan2(y, x)) + 34) continue; const double a = l > 0 ? l - R1 : L1 - l; const double z = FMath::Max(0., q.p.z - (a - 2) / 1.9 * 1) - .3; const double g = FMath::Sin(x * .011) + FMath::Cos(y * .014) + Rng.FRandRange(-.6, .6); const int32 v = g > .5 ? 3 + Rng.RandHelper(3) : Rng.RandHelper(3); const double Sz = Rng.FRandRange(.75, 1.3), Yw = Rng.FRand() * 360; Tf[v].Add(FTransform(FRotator(0, Yw, 0), FVector(x, y, z) * 100, FVector(Sz))); } const int32 Kd[6] = { 0,0,0,1,3,3 }; for (int32 v = 0; v < 6; ++v) if (Tf[v].Num()) Inst(TreeMesh(Kd[v], v), Tf[v], 620); }

	// Lamp posts on the median, overhead signs, bridges and noise walls: the things that tell you how fast you are going
	FKit Lp, Dk, Pn, Sg; { FKit A; A.Col = Mt(.30f, .31f, .33f); A.Cyl({ 0,0,80 }, { 0,0,1080 }, 13, 8, 10, false); for (int32 e = -1; e < 2; e += 2) { A.Beam({ 0,0,1070 }, { 0, e * 330., 1130 }, 9, 9); A.Col = M.Lamps ? HL(1, .74f, .42f, 1) : Mt(.7f, .7f, .7f); A.Box({ 0, e * 360., 1128 }, { 16, 52, 6 }); A.Col = Mt(.30f, .31f, .33f); } UStaticMesh* S = FKit::ToMesh(this, { { &A, Surf(.1f, .5f, 9, 0) } }); Keep.Add(S); TArray<FTransform> T; for (int32 i = 0; i < N; i += 5) { const FVector P = At(i, HW::Median, 0); T.Add(FTransform(FRotator(0, FMath::RadiansToDegrees(FMath::Atan2(Nd(i).dir.y, Nd(i).dir.x)), 0), P)); LampHead.Add(At(i, HW::Median + 3.6, 11)); LampHead.Add(At(i, HW::Median - 3.6, 11)); Solids.Post(P.X * .01, P.Y * .01, .16, P.Z * .01, P.Z * .01 + 11); } Inst(S, T); }
	if (M.Lamps) for (int32 i = 0; i < 28; ++i) { UPointLightComponent* L = Lamp(LampHead[i], HL(1, .72f, .42f), 720, 34, true); if (L) { L->MaxDrawDistance = 0; RoadLamp.Add(L); } }
	auto Q = [&](int32 i) { FVector D = V2(Nd(i).dir); D.Z = 0; return FRotationMatrix::MakeFromXZ(D, FVector::UpVector).ToQuat(); }; auto PostAt = [&](FKit& K, int32 i, double lat, double r, double h) { const FVector P = At(i, lat, -.6); K.Cyl(P, P + FVector(0, 0, h * 100), r * 100, r * 100, 14, false); Solids.Post(P.X * .01, P.Y * .01, r, P.Z * .01, P.Z * .01 + h); };
	int32 Gn = 0; for (int32 i = 60; i < N - 20; i += 104, ++Gn) for (int32 q = 0; q < 2; ++q) { const double sd = q ? -1 : 1; auto X = [&](double l) { return q ? HW::Mirror(l) : l; }; Lp.Col = Mt(.40f, .41f, .43f); PostAt(Lp, i, X(R1 + .7), .17, 8.4); for (double z : { 6.4, 7.7 }) Lp.Beam(At(i, X(R1 + .7), z), At(i, X(-7.2), z), 14, 14); for (int32 k = 0; k < 7; ++k) Lp.Beam(At(i, X(R1 + .7 - k * 2.55), 6.4), At(i, X(R1 + .7 - (k + 1) * 2.55), k & 1 ? 6.4 : 7.7), 8, 8);
		const FVector Bk = V2(Nd(i).dir) * (q ? 1 : -1); for (int32 k = 0; k < 2; ++k) { const FVector C = At(i, X(k ? -3.4 : 4.6), 7.05) + Bk * 22; const int32 Id = (Gn * 2 + k + q * 3) % 8; const FVector R = FVector::CrossProduct(Bk, FVector::UpVector).GetSafeNormal() * 330, Zz(0, 0, 165); const double u = (Id % 2) * .5, v = (Id / 2) * .25; Sg.Quad(C - R - Zz, C + R - Zz, C + R + Zz, C - R + Zz, Bk, FVector2D(u + .002, v + .248), FVector2D(u + .498, v + .002)); Lp.Col = Mt(.20f, .21f, .22f); Lp.Box(C - Bk * 6, { 4, 334, 169 }, Q(i)); Lp.Col = Mt(.40f, .41f, .43f); } }
	for (int32 i = 118; i < N - 30; i += 171) // bridges over the road
	{
		const FQuat q = Q(i); const FVector C = At(i, HW::Median, 0); Dk.Col = Mt(.42f, .42f, .41f); Dk.Box(C + FVector(0, 0, 690), { 480, 4200, 62 }, q); Dk.Box(C + FVector(0, 0, 610), { 380, 4200, 40 }, q); for (int32 e = -1; e < 2; e += 2) { Dk.Col = Mt(.52f, .52f, .50f); Dk.Box(C + FVector(0, 0, 790) + q.RotateVector(FVector(e * 465, 0, 0)), { 14, 4200, 50 }, q); }
		Dk.Col = Mt(.44f, .44f, .43f); for (double l : { HW::Median, R1 + 1.6, L1 - 1.6 }) for (int32 e = -1; e < 2; e += 2) { const FVector P = At(i, l, -3) + q.RotateVector(FVector(e * 250, 0, 0)); Dk.Cyl(P, P + FVector(0, 0, 900), l == HW::Median ? 30 : 55, l == HW::Median ? 30 : 55, 16, false); Solids.Post(P.X * .01, P.Y * .01, l == HW::Median ? .30 : .55, P.Z * .01, P.Z * .01 + 9); }
	}
	for (int32 i = 0; i < N; ++i) { const double T = Town(FMath::Atan2(Nd(i).p.y, Nd(i).p.x)); if (T < .72 || (i / 40) % 4 == 3) continue; for (int32 q = 0; q < 2; ++q) { const double g = q ? HW::Mirror(R1 + .8) : R1 + .8, sd = q ? -1 : 1; const FVector Out = V2(Nd(i).right) * sd; Pn.Col = (i / 40) & 1 ? Mt(.20f, .30f, .27f) : Mt(.36f, .37f, .38f); for (int32 f = -1; f < 2; f += 2) Pn.Quad(At(i, g + f * .06, .1), At(i + 1, g + f * .06, .1), At(i + 1, g + f * .06, 3.6), At(i, g + f * .06, 3.6), Out * f); Pn.Col = Mt(.26f, .27f, .28f); for (int32 k = 0; k < 2; ++k) { const FVector P = FMath::Lerp(At(i, g, 0), At(i + 1, g, 0), k * .5); Pn.Box(P + FVector(0, 0, 185), { 9, 14, 190 }, Q(i)); } } }
	for (int32 i = 30; i < N; i += 58) { const double T = Town(FMath::Atan2(Nd(i).p.y, Nd(i).p.x)); if (T < .35) continue; const double sd = (i / 58) & 1 ? 1 : -1, l = sd > 0 ? R1 + 5.5 : L1 - 5.5; const FVector P = At(i, l, 0); const FVector Fc = (V2(Nd(i).dir) * (sd > 0 ? -1. : 1.) - V2(Nd(i).right) * sd * .25).GetSafeNormal2D(); Lp.Col = Mt(.16f, .17f, .19f); Lp.Cyl(P - FVector(0, 0, 500), P + FVector(0, 0, 900), 32, 26, 12); Solids.Post(P.X * .01, P.Y * .01, .32, P.Z * .01 - 5, P.Z * .01 + 9); Lp.Box(P + FVector(0, 0, 1150) - Fc * 18, { 14, 660, 330 }, FRotationMatrix::MakeFromXZ(Fc, FVector::UpVector).ToQuat()); Sign(BoardKit, P + FVector(0, 0, 1150), Fc, 1280, 640, false, Rng.RandHelper(24)); }
	Add(Lp, Surf(.2f, .55f)); Dk.Smooth(35); Add(Dk, Surf(.8f, .85f)); Add(Pn, Surf(.35f, .5f)); auto Sm = [&](const TCHAR* T, float G) { UMaterialInstanceDynamic* S = DriftMID(this, TEXT("M_Sign")); if (T) S->SetTextureParameterValue(TEXT("Tex"), LoadObject<UTexture>(nullptr, T)); S->SetScalarParameterValue(TEXT("Glow"), G); S->SetScalarParameterValue(TEXT("Flick"), 0); Keep.Add(S); return S; }; Add(Sg, Sm(TEXT("/Game/Gen/T_Gantry.T_Gantry"), M.Lamps ? .75f : .85f), NoCol, false); Add(BoardKit, Sm(nullptr, M.Lamps ? 1.4f : .7f), NoCol, false); BoardKit = FKit();
	Mountains(420000, -1500, 3, 1.2); MakeTraffic(); Start = At(4, HW::Shoulder, .05); StartYaw = FMath::Atan2(Nd(4).dir.y, Nd(4).dir.x); LampAt = -1;
}
