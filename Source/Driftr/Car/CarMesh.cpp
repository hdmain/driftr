#include "Car/CarMesh.h"

const TArray<FNamedColor>& PaintColors()
{
	static const TArray<FNamedColor> C = { {TEXT("RISING RED"),{.72f,.03f,.05f}},{TEXT("SUMI BLACK"),{.012f,.012f,.02f}},{TEXT("RICE WHITE"),{.86f,.86f,.83f}},{TEXT("MIDNIGHT PURPLE"),{.13f,.03f,.32f}},{TEXT("BAYSIDE BLUE"),{.02f,.13f,.60f}},{TEXT("SAKURA PINK"),{.93f,.36f,.52f}},
		{TEXT("KOI ORANGE"),{.95f,.24f,.02f}},{TEXT("YUZU YELLOW"),{.95f,.68f,.03f}},{TEXT("MATCHA"),{.28f,.52f,.16f}},{TEXT("NEON CYAN"),{.02f,.68f,.80f}},{TEXT("GUNMETAL"),{.13f,.14f,.17f}},{TEXT("CHAMPAGNE"),{.60f,.46f,.28f}},{TEXT("WISTERIA"),{.46f,.34f,.82f}},{TEXT("DEEP TEAL"),{.01f,.22f,.24f}} };
	return C;
}
const TArray<FNamedColor>& SmokeColors()
{
	static const TArray<FNamedColor> C = { {TEXT("WHITE"),{1,1,1}},{TEXT("LIGHT GREY"),{.75f,.77f,.80f}},{TEXT("SAKURA"),{1,.45f,.65f}},{TEXT("CYBER CYAN"),{.25f,.95f,1}},{TEXT("ONI RED"),{1,.18f,.14f}},{TEXT("WISTERIA"),{.65f,.42f,1}},{TEXT("GOLD LEAF"),{1,.74f,.22f}},{TEXT("GRAPHITE"),{.10f,.08f,.16f}} };
	return C;
}
const TArray<FNamedColor>& UnderColors()
{
	static const TArray<FNamedColor> C = { {TEXT("NONE"),{0,0,0}},{TEXT("CYAN"),{.05f,.8f,1}},{TEXT("MAGENTA"),{1,.05f,.5f}},{TEXT("VIOLET"),{.4f,.12f,1}},{TEXT("GREEN"),{.08f,1,.3f}},{TEXT("AMBER"),{1,.5f,.05f}},{TEXT("RED"),{1,.04f,.04f}} };
	return C;
}
const TArray<FString> LiveryNames = { TEXT("SOLID"), TEXT("PANDA"), TEXT("TWIN STRIPE"), TEXT("DIAGONAL"), TEXT("FADING BLOCKS"), TEXT("FRONT / REAR SPLIT"), TEXT("SIDE SWEEP"), TEXT("SHARDS") };
const TArray<FString> FinishNames = { TEXT("GLOSS"), TEXT("METALLIC"), TEXT("MATTE"), TEXT("PEARL"), TEXT("CHROME") };
const TArray<FString> KitNames = { TEXT("STOCK"), TEXT("STREET AERO"), TEXT("WIDEBODY") };
const TArray<FString> WingNames = { TEXT("NONE"), TEXT("DUCKTAIL"), TEXT("STREET WING"), TEXT("GT WING"), TEXT("SHAKOTAN BLADE"), TEXT("HOOP WING") };
const TArray<FString> HoodNames = { TEXT("STOCK"), TEXT("VENTED"), TEXT("SCOOP") };
const TArray<FString> WheelNames = { TEXT("STAR 5"), TEXT("SIX SPOKE"), TEXT("MESH"), TEXT("EIGHT SPOKE"), TEXT("DEEP DISH"), TEXT("TURBOFAN") };
const TArray<FString> BannerNames = { TEXT("NONE"), TEXT("DRIFTR"), TEXT("NIGHT RUN"), TEXT("SIDEWAYS") };

namespace
{
	struct FStyle { double Fo, Ro, W, Nose, Cowl, Tail, Roof, Xc, Xrf, Xrr, Xrb; int32 Lamp, Rear, Doors; double Lift = 0, Rw = .665; bool Hatch = false, Clad = false, Rails = false; };
	// Overhangs, half width, heights, then greenhouse points measured back from the front axle.
	const FStyle Styles[] = {
		{ .80,.98,.81,.66,.89,.94,1.32, .50,1.12,2.02,2.80, 0,0,2 }, { .92,1.00,.865,.64,.90,.95,1.28, .46,1.22,2.05,2.78, 1,1,2 },
		{ .93,.93,.88,.56,.83,.89,1.21, .58,1.30,1.92,2.86, 2,2,2 }, { .86,1.07,.90,.72,.96,1.00,1.36, .52,1.26,2.22,2.88, 3,3,2 },
		{ .90,1.13,.875,.70,.95,1.00,1.39, .46,1.24,2.50,3.10, 3,1,4 }, { .80,.74,.85,.68,.93,.98,1.36, .42,1.16,2.72,3.18, 1,4,2 },
		{ .88,1.00,.885,.74,.99,1.04,1.43, .42,1.18,2.42,2.98, 4,1,4 }, { .46,.88,.735,.92,.98,.68,1.74, -.36,-.10,.80,.92, 5,5,2 },
		{ .94,1.03,.895,.61,.90,.97,1.265, .60,1.38,1.98,2.96, 6,6,2 },
		{ .87,1.06,.905,.79,.985,1.065,1.39, .54,1.34,2.30,3.32, 7,7,2 },
		// Ordinary cars, only seen in traffic: hatchback, crossover, large saloon, supermini, city car, SUV, estate, small saloon
		{ .86,.966,.865,.76,.98,1.01,1.46, .38,1.20,2.88,3.34, 8,8,4, 0,.72,true }, { .88,.984,.873,.93,1.10,1.13,1.64, .40,1.16,2.98,3.42, 9,9,4, .06,.74,true,true,true },
		{ .90,1.06,.875,.72,.96,1.04,1.45, .40,1.25,2.55,3.32, 8,8,4, 0,.70 }, { .80,.80,.850,.78,1.00,1.03,1.49, .34,1.08,2.70,3.10, 4,4,4, 0,.74,true },
		{ .80,.88,.810,.86,1.04,1.05,1.57, .30,.96,2.88,3.20, 3,4,4, 0,.78,true }, { .88,.966,.888,1.00,1.18,1.20,1.74, .38,1.12,3.08,3.50, 9,9,4, .09,.76,true,true,true },
		{ .90,1.06,.875,.72,.96,1.02,1.47, .40,1.25,3.28,3.64, 8,4,4, 0,.72,true,false,true }, { .86,1.004,.885,.75,.98,1.05,1.46, .36,1.14,2.40,3.06, 3,1,4, 0,.70 } };
	double Gauss(double x, double s) { return FMath::Exp(-x * x / (s * s)); }
}

void BuildCarBody(const drift::CarSpec& S, const FCarLook& L, FCarKits& O, bool bFine)
{
	const FStyle& T = Styles[FMath::Clamp(S.body, 0, int32(UE_ARRAY_COUNT(Styles)) - 1)]; const bool Road = S.body >= 10, Kei = S.body == 7, Gt = S.body == 8, Mk = S.body == 9; // Mk: the big modern coupe with the tall grilles. // Gt: the rounded nineties coupe
	const double Af = S.wheelbase * (1 - S.frontWeight), Ar = -S.wheelbase * S.frontWeight;     // axle X
	const double Xn = Af + T.Fo, Xt = Ar - T.Ro, Xc = Af - T.Xc, Xrf = Af - T.Xrf, Xrr = Af - T.Xrr, Xrb = Af - T.Xrb;
	const double Kf = L.Kit == 2 ? (Gt ? .115 : (Mk ? .070 : .075)) : (L.Kit == 1 ? .025 : .008), Kr = L.Kit == 2 ? (Gt ? .150 : (Mk ? .085 : .10)) : (L.Kit == 1 ? .035 : .010), Zb = (L.Kit ? .125 : (Road ? .185 : .165)) + T.Lift, W = T.W;
	const double Ra = S.radiusF + .055, Rr = S.radiusR + .055;
	FKit &Pa = O.P[CP_Paint], &Dk = O.P[CP_Dark], &Gl = O.P[CP_Glass], &Hd = O.P[CP_Head], &Tl = O.P[CP_Tail], &Me = O.P[CP_Metal], &Sg = O.P[CP_Sign];
	Dk.Col = FLinearColor(.018f, .018f, .026f, 0); Me.Col = FLinearColor(.55f, .57f, .62f, 0); Hd.Col = FLinearColor(1, .96f, .86f, 1); Tl.Col = FLinearColor(1, .03f, .05f, 1); Pa.Col = Gl.Col = Sg.Col = FLinearColor::White;

	auto Top = [&](double x)
	{
		if (Kei) return x > Xrb - .02 ? FMath::Lerp(T.Cowl, T.Nose, FMath::Clamp((x - Xc) / (Xn - Xc), 0., 1.)) : T.Tail;
		if (x > Xc) { const double t = (Xn - x) / (Xn - Xc); return FMath::Lerp(T.Nose, T.Cowl, FMath::Pow(t, .72)); }
		if (x > Xrb) return FMath::Lerp(T.Cowl, T.Tail, (Xc - x) / (Xc - Xrb));
		return T.Tail - .015 * FMath::Square((Xrb - x) / FMath::Max(.1, Xrb - Xt));
	};
	auto Half = [&](double x)
	{
		double w = W * (1 - .035 * FMath::Square((x - (Xn + Xt) / 2) / ((Xn - Xt) / 2)));
		const double dn = Xn - x, dt = x - Xt; if (!Kei) { if (dn < .5) w *= 1 - .10 * FMath::Square(1 - dn / .5); if (dt < .4) w *= 1 - .06 * FMath::Square(1 - dt / .4); }
		return w;
	};
	auto Flare = [&](double x) { return Kf * Gauss(x - Af, .40) + Kr * Gauss(x - Ar, .42); };
	auto Arch = [&](double x, double z) { const double a = FMath::Abs(x - Af), b = FMath::Abs(x - Ar); if (a < Ra) z = FMath::Max(z, S.radiusF + FMath::Sqrt(Ra * Ra - a * a)); if (b < Rr) z = FMath::Max(z, S.radiusR + FMath::Sqrt(Rr * Rr - b * b)); return z; };

	// ---- Lower body, lofted from cross-sections with the wheel arches cut out
	TArray<double> X; for (double x = Xt; x < Xn; x += .055) X.Add(x); for (double e : { 0., .006, .018, .036, .062, .095, .13, .17 }) { X.Add(Xn - e); X.Add(Xt + e); } if (Kei) { X.Add(Xrb - .021); X.Add(Xrb - .019); }
	for (int32 K = 0; K <= 16; ++K) { const double c = cos(PI * K / 16); X.Add(Af + Ra * c); X.Add(Ar + Rr * c); } X.Add(Xc); X.Add(Xrb); X.Sort();
	const int32 NP = 14; auto Sect = [&](double x, FVector* P)
	{
		// Rocker, tucked sill, full flank, shoulder crease and a crowned bonnet or deck
		const double e = FMath::Min(Xn - x, x - Xt), Er = Kei ? .08 : (Gt ? .27 : .17), rd = e < Er ? 1 - FMath::Sqrt(FMath::Max(0., 1 - FMath::Square(1 - e / Er))) : 0;
		const double top = Top(x) - rd * (Kei ? .05 : (Gt ? .13 : .10)), w = Half(x) - rd * (Gt ? .11 : .06), fl = Flare(x), zb = Zb + rd * (L.Kit ? .02 : .06), sh = top - (Kei ? .03 : .085);
		const double z1 = Arch(x, zb), zr = sh - zb; double z = z1; auto Up = [&](double v, double g) { z = FMath::Max(z + g, v); return z; };
		P[0] = { x, 0, zb }; P[1] = { x, w - .34, zb }; P[2] = { x, w - .33, z1 }; P[3] = { x, w * .955 + fl, z1 };
		P[4] = { x, w * .985 + fl, Up(FMath::Max(z1, Arch(x, zb + zr * .16)), .001) }; P[5] = { x, w + fl, Up(zb + zr * .42, .002) }; P[6] = { x, w * .998 + fl * .92, Up(zb + zr * .66, .002) };
		P[7] = { x, w * .986 + fl * .62, Up(zb + zr * .84, .002) }; P[8] = { x, w * .970 + fl * .34, Up(zb + zr * .945, .002) }; P[9] = { x, w * .940 + fl * .10, Up(sh, .002) };
		P[10] = { x, w * .885, Up(FMath::Lerp(sh, top, .46), .001) }; P[11] = { x, w * .78, Up(FMath::Lerp(sh, top, .74), .001) }; P[12] = { x, w * .45, Up(FMath::Lerp(sh, top, .94) + (Mk && x > Xc ? .016 * FMath::Clamp((Xn - x) / .3, 0., 1.) : 0), .0005) }; P[13] = { x, 0, Up(top, .0005) };
	};
	for (int32 K = 0; K + 1 < X.Num(); ++K)
	{
		if (X[K + 1] - X[K] < 1e-4) continue; FVector A[NP], B[NP]; Sect(X[K], A); Sect(X[K + 1], B);
		const double Xm = (X[K] + X[K + 1]) / 2; const bool bCab = Xm < Xc && Xm > Xrb;
		for (int32 J = 0; J + 1 < NP; ++J)
		{
			if (bCab && J >= 10) continue; // open under the windows, the cabin goes there
			const FVector Out = J < 2 ? FVector(0, -.2, -1) : (J < 3 ? FVector(0, 0, -1) : FVector(0, FMath::Max(.02, 1 - (J - 3) * .12), (J - 5) * .16));
			for (int32 M = 0; M < 2; ++M) { const FVector Q(1, M ? -1 : 1, 1); (J < 3 || (T.Clad && J < 5 && B[4].Z < Zb + .16) ? Dk : Pa).Quad(A[J] * Q, B[J] * Q, B[J + 1] * Q, A[J + 1] * Q, Out * Q); }
		}
	}
	for (int32 E = 0; E < 2; ++E)
	{
		FVector A[NP]; const double x = E ? Xt : Xn; Sect(x, A); const FVector Out(E ? -1 : 1, 0, 0), Mid(x, 0, (A[0].Z + A[NP - 1].Z) / 2);
		for (int32 J = 0; J + 1 < NP; ++J) for (int32 M = 0; M < 2; ++M) { const FVector Q(1, M ? -1 : 1, 1); Pa.Tri(Mid, A[J] * Q, A[J + 1] * Q, Out); }
	}

	// ---- Greenhouse: painted shell with inset glass
	const double Wb = W * (Kei ? .955 : .865), Wr = W * (Kei ? .86 : T.Rw), Zr = T.Roof, Zc = T.Cowl - .02, Zt = Top(Xrb) - .02;
	const FVector F0(Xc, Wb, Zc), F1(Xrf, Wr, Zr - .025), R1(Xrr, Wr, Zr - .035), R0(Xrb, Wb * .97, Zt), Ym(1, -1, 1);
	FKit Gh; // painted cabin shell, smoothed on its own so pillars and roof edges read as one rounded surface
	auto Lp = [](const FVector& A, const FVector& B, double t) { return FMath::Lerp(A, B, t); };
	const double Bv = Kei ? .010 : .030, Bu = Kei ? .004 : .026; auto Bow = [&](double u) { return Bu * (1 - FMath::Square(2 * u - 1)); };
	auto SideP = [&](double u, double v) { FVector P = Lp(Lp(F0, R0, u), Lp(F1, R1, u), v); P.Y += Bv * FMath::Sin(PI * v) + Bow(u); return P; };
	auto EndP = [&](const FVector& Lo, const FVector& Hi, double w, double v, double Bx) { FVector P = Lp(Lo, Hi, v); P.Y = w * (P.Y + Bv * FMath::Sin(PI * v)); P.X += Bx * (1 - w * w) * (1 - v); P.Z += .022 * (1 - w * w) * v; return P; };
	auto RoofP = [&](double u, double v) { const double x = FMath::Lerp(Xrf, Xrr, u); return FVector(x, (Wr + Bow(u)) * v, FMath::Lerp(F1.Z, R1.Z, u) + (.022 + .020 * FMath::Sin(PI * u)) * (1 - v * v) + .012 * FMath::Sin(PI * u)); };
	auto RoofE = [&](double u) { return RoofP(u, 1); };
	struct FWin { double u0, u1, v0, v1; };
	// Lays a grid over a curved panel and sorts each cell into paint, trim or glass
	auto Panel = [&](TFunctionRef<FVector(double, double)> P, const TArray<FWin>& Wn, double a0, double a1, double Tu, double Tv, const FVector& Out)
	{
		TArray<double> Us, Vs; for (int32 k = 0; k <= 14; ++k) Us.Add(FMath::Lerp(a0, a1, k / 14.)); for (int32 k = 0; k <= 8; ++k) Vs.Add(k / 8.); for (const FWin& Q : Wn) { Us.Append({ Q.u0, Q.u0 + Tu, Q.u1 - Tu, Q.u1 }); Vs.Append({ Q.v0, Q.v0 + Tv, Q.v1 - Tv, Q.v1 }); } Us.Sort(); Vs.Sort();
		for (int32 i = 0; i + 1 < Us.Num(); ++i) for (int32 j = 0; j + 1 < Vs.Num(); ++j)
		{
			const double ua = Us[i], ub = Us[i + 1], va = Vs[j], vb = Vs[j + 1]; if (ub - ua < 1e-5 || vb - va < 1e-5) continue; const double um = (ua + ub) / 2, vm = (va + vb) / 2; int32 Kd = 0; for (const FWin& Q : Wn) if (um > Q.u0 && um < Q.u1 && vm > Q.v0 && vm < Q.v1) Kd = um > Q.u0 + Tu && um < Q.u1 - Tu && vm > Q.v0 + Tv && vm < Q.v1 - Tv ? 2 : 1;
			(Kd == 2 ? Gl : (Kd ? Dk : Gh)).Quad(P(ua, va), P(ub, va), P(ub, vb), P(ua, vb), Out);
		}
	};
	if (!Kei) for (int32 k = 0; k < 24; ++k) for (int32 M = -1; M < 2; M += 2) { auto Rim = [&](double u, bool bIn) { FVector P[NP]; const FVector E = SideP(u, 0); Sect(E.X, P); return (bIn ? E : P[10]) * FVector(1, M, 1); }; const double a = k / 24., b = (k + 1) / 24.; Pa.Quad(Rim(a, false), Rim(b, false), Rim(b, true), Rim(a, true), FVector(0, M * .3, 1)); }   // closes the ledge between the flank and the cabin
	const double Xc2 = T.Hatch ? FMath::Max(FMath::Lerp(Xc, Xrb, .76), Ar + .10) : FMath::Lerp(Xc, Xrb, .76), Xc1 = T.Hatch ? FMath::Lerp(Xc, Xc2, .55) : FMath::Lerp(Xc, Xrb, .42), Uc = (Xc - Xc2) / (Xc - Xrb), Ub = (Xc - Xc1) / (Xc - Xrb); // rear edges of the back and front doors
	TArray<FWin> Sw; if (T.Hatch) Sw = { { .095, Ub - .010, .10, .90 }, { Ub + .012, Uc - .012, .10, .90 }, { Uc + .010, .945, .10, .88 } }; else if (Kei) Sw = { { .10, .90, .12, .90 } }; else if (T.Doors == 4) Sw = { { .115, .425, .10, .90 }, { .450, .745, .10, .90 }, { .765, .885, .10, .88 } }; else Sw = { { .115, .560, .10, .90 }, { .590, S.body == 5 ? .93 : .845, .10, .88 } };
	for (int32 M = 0; M < 2; ++M) { const FVector Q = M ? Ym : FVector(1); Panel([&](double u, double v) { FVector P = SideP(u, v); if (v > .999) P.Z = RoofE(u).Z; else P.Z += (RoofE(u).Z - Lp(F1, R1, u).Z) * v * v; return P * Q; }, Sw, 0, 1, .008, .035, FVector(0, M ? -1 : 1, .3)); }
	const double Bf = Kei ? .02 : .05; Panel([&](double w, double v) { return EndP(F0, F1, w, v, Bf); }, { { -.93, .93, .035, .955 } }, -1, 1, .022, .030, FVector(1, 0, .5));
	Panel([&](double w, double v) { return EndP(R0, R1, w, v, -.04); }, { { -.90, .90, .09, .93 } }, -1, 1, .024, .035, FVector(-1, 0, .5));
	for (int32 a = 0; a < 10; ++a) for (int32 b = -6; b < 6; ++b) Gh.Quad(RoofP(a / 10., b / 6.), RoofP((a + 1) / 10., b / 6.), RoofP((a + 1) / 10., (b + 1) / 6.), RoofP(a / 10., (b + 1) / 6.), FVector(0, 0, 1));
	if (Mk) for (int32 a = 0; a < 10; ++a) for (int32 b = -6; b < 6; ++b) { auto R = [&](double u, double v) { return RoofP(FMath::Lerp(.02, .98, u), v * (.84 - .10 * FMath::Square(FMath::Abs(v) < .4 ? .4 - FMath::Abs(v) : 0))) + FVector(0, 0, .003); }; Dk.Quad(R(a / 10., b / 6.), R((a + 1) / 10., b / 6.), R((a + 1) / 10., (b + 1) / 6.), R(a / 10., (b + 1) / 6.), FVector(0, 0, 1)); }   // bare carbon roof
	if (L.Banner > 0)
	{
		const double u0 = (L.Banner - 1) * .25; const FVector fn = FVector(F1.Z - F0.Z, 0, F0.X - F1.X).GetSafeNormal() * .006; const int32 Nb = 10; // atlas row 7, reads left to right from the front
		for (int32 k = 0; k < Nb; ++k) { auto Bp = [&](double t, double v) { return EndP(F0, F1, .88 * (1 - 2 * t), v, Bf) + fn; }; const double ta = double(k) / Nb, tb = double(k + 1) / Nb; Sg.Quad(Bp(ta, .74), Bp(tb, .74), Bp(tb, .935), Bp(ta, .935), FVector(1, 0, .5), FVector2D(u0 + .02 + .21 * ta, .9725), FVector2D(u0 + .02 + .21 * tb, .9025)); }
	}

	// ---- Shut lines, handles, mirrors
	auto Side = [&](double x, double z) { FVector P[NP]; Sect(x, P); for (int32 J = 3; J < 9; ++J) if (P[J + 1].Z >= z) { const double t = FMath::Clamp((z - P[J].Z) / FMath::Max(1e-4, P[J + 1].Z - P[J].Z), 0., 1.); return FMath::Lerp(P[J].Y, P[J + 1].Y, t); } return P[9].Y; };
	auto Seam = [&](double x0, double z0, double x1, double z1) { for (int32 M = -1; M < 2; M += 2) for (int32 K = 0; K < 5; ++K) { const double a = K / 5., b = (K + 1) / 5.; const double xa = FMath::Lerp(x0, x1, a), xb = FMath::Lerp(x0, x1, b), za = FMath::Lerp(z0, z1, a), zb = FMath::Lerp(z0, z1, b);
		const FVector A(xa, M * (Side(xa, za) + .003), za), B(xb, M * (Side(xb, zb) + .003), zb), D = FVector::CrossProduct(B - A, FVector(0, M, 0)).GetSafeNormal() * .006; Dk.Quad(A - D, B - D, B + D, A + D, FVector(0, M, 0)); } };
	const double Dz0 = Zb + .10, Dz1 = Top(Xc) - .08, Xd0 = Xc - .02, Xd1 = Kei ? Xrb + .03 : (T.Doors == 4 ? Xc1 : FMath::Lerp(Xc, Xrb, .55));
	Seam(Xd0 + .03, Dz0 + .02, Xd0, Dz1); Seam(Xd1, Dz0, Xd1, Dz1); Seam(Xd0 + .03, Dz0 + .02, Xd1, Dz0);
	if (T.Doors == 4) { const double x2 = Xc2; Seam(x2 + .04, .62 + T.Lift, x2, Dz1); Seam(Xd1, Dz0, T.Hatch ? Ar + Rr + .03 : FMath::Lerp(Xc, Xrb, .66), Dz0); }
	for (int32 M = -1; M < 2; M += 2)
	{
		auto Handle = [&](double x) { const double y = Side(x, Dz1 - .05); Dk.Box({ x, M * (y - .001), Dz1 - .05 }, { .062, .004, .022 }); Pa.Box({ x + .004, M * (y + .014), Dz1 - .046 }, { .054, .006, .009 }); Pa.Box({ x - .046, M * (y + .006), Dz1 - .046 }, { .008, .012, .009 }); Pa.Box({ x + .050, M * (y + .006), Dz1 - .046 }, { .008, .012, .009 }); Me.Cyl({ x + .076, M * (y - .004), Dz1 - .048 }, { x + .076, M * (y + .003), Dz1 - .048 }, .008, .008, 10); };
		Handle(Xd1 + .11); if (T.Doors == 4) Handle(Xc2 + .12);
		{ FKit Mh; Mh.Col = Pa.Col; Mh.Blob({ 0, 0, 0 }, { .075, .105, .062 }, 10, 0, 1); Mh.Deform([](const FVector& P) { FVector R = P; R.X = FMath::Max(R.X, -.020); return R; }); Mh.Smooth(50); Gh.Append(Mh, FTransform(FQuat(FVector::UpVector, M * -.25), FVector(Xc - .235, M * (Wb + .10), Top(Xc) + .075))); } FKit& Mf = O.MirrorFace; Mf.Col = FLinearColor(.02f, .02f, .025f, 0); Mf.Box({ Xc - .20, M * (Wb - .02), Top(Xc) + .04 }, { .02,.06,.012 }); Mf.Col = FLinearColor(1, .36f, .03f, 0); Mf.Box({ Xc - .175, M * (Wb + .125), Top(Xc) + .072 }, { .008, .055, .005 }, FQuat(FVector::UpVector, M * -.25)); Mf.Col = FLinearColor(.55f, .60f, .66f, 0);
		Mf.Box({ Xc - .256, M * (Wb + .10), Top(Xc) + .075 }, { .003,.080,.042 }, FQuat(FVector::UpVector, M * -.25));
	}

	// ---- Nose
	const double Hf = Half(Xn - .02), Nz = T.Nose; const double Lz = Nz - (Kei ? .30 : .165);
	auto Pair = [&](FKit& K, FVector P, FVector H) { K.Box(P, H); K.Box(P * Ym, H); };
	auto Wide = [](FKit& K, const FVector& P, const FVector& H) { const int32 N = FMath::Clamp(int32(H.Y / .07), 1, 10); for (int32 q = 0; q < N; ++q) K.Box({ P.X, P.Y - H.Y + H.Y * (2 * q + 1) / N, P.Z }, { H.X, H.Y / N, H.Z }); };   // in slices, so it follows the curve of the bumper
	// Where the body skin is, seen from the front or the back, at a given width and height. Panels and light strips drawn with it hug the curves
	auto Face = [&](double y, double z, bool bRear) { const double ay = FMath::Abs(y); double d = 0; for (; d < .55; d += .004) { const double x = bRear ? Xt + d : Xn - d; FVector P[NP]; Sect(x, P); if (P[NP - 1].Z < z) continue; double w = P[9].Y; for (int32 J = 3; J + 1 < NP; ++J) if (P[J + 1].Z >= z) { w = FMath::Lerp(P[J].Y, P[J + 1].Y, FMath::Clamp((z - P[J].Z) / FMath::Max(1e-4, P[J + 1].Z - P[J].Z), 0., 1.)); break; } if (w >= ay) break; } return FVector(bRear ? Xt + d : Xn - d, y, z); };
	auto Patch = [&](FKit& K, const FVector2D (&c)[4], double Off, bool bRear, int32 Nu, int32 Nv) { for (int32 M = -1; M < 2; M += 2) for (int32 i = 0; i < Nu; ++i) for (int32 j = 0; j < Nv; ++j) { auto P = [&](int32 a, int32 b) { const FVector2D q = FMath::Lerp(FMath::Lerp(c[0], c[1], double(a) / Nu), FMath::Lerp(c[3], c[2], double(a) / Nu), double(b) / Nv); FVector R = Face(q.X, q.Y, bRear); R.X += (bRear ? -1 : 1) * Off; R.Y = M * (R.Y + Off * .6); return R; }; K.Quad(P(i, j), P(i + 1, j), P(i + 1, j + 1), P(i, j + 1), FVector(bRear ? -1 : 1, M * .5, .1)); } };   // corners: (y, z)
	auto Strip = [&](FKit& K, FVector2D a, FVector2D b, double w, double Off, bool bRear) { const FVector2D d = (b - a).GetSafeNormal(), n(-d.Y * w, d.X * w); const FVector2D c[4] = { a - n, b - n, b + n, a + n }; Patch(K, c, Off, bRear, FMath::Clamp(int32((b - a).Size() / .035), 1, 14), 1); };
	if (Mk)
	{
		// Two tall grilles, a wide lower opening and an upright duct at each corner
		const FVector2D G[7] = { { .022, .665 }, { .085, .700 }, { .190, .690 }, { .232, .640 }, { .222, .520 }, { .172, .345 }, { .030, .335 } };
		for (int32 M = -1; M < 2; M += 2) { FVector C0(0); for (const FVector2D& q : G) C0 += FVector(Xn + .008, M * q.X, q.Y) / 7; for (int32 k = 0; k < 7; ++k) { const FVector2D &p = G[k], &q = G[(k + 1) % 7]; const FVector A(Xn + .008, M * p.X, p.Y), B(Xn + .008, M * q.X, q.Y); Dk.Tri(C0, A, B, FVector(1, 0, 0)); Me.Col = FLinearColor(.10f, .10f, .11f, 0); Me.Beam(A, B, .034, .015); Me.Cyl(A - FVector(.017, 0, 0), A + FVector(.017, 0, 0), .0078, .0078, 10); }
			Me.Col = FLinearColor(.17f, .17f, .19f, 0); for (int32 k = 0; k < 9; ++k) { const double z = .372 + k * .036, o = z > .52 ? FMath::Lerp(.222, .232, (z - .52) / .12) : FMath::Lerp(.172, .222, (z - .345) / .175); Me.Box({ Xn + .013, M * (.026 + FMath::Min(o, .232)) / 2, z }, { .006, (FMath::Min(o, .232) - .034) / 2, .0055 }); } Me.Col = FLinearColor(.55f, .57f, .62f, 0); }
		const FVector2D D0[4] = { { .62, .262 }, { .79, .262 }, { .825, .44 }, { .735, .47 } }, D1[4] = { { .27, .20 }, { .55, .20 }, { .60, .33 }, { .27, .33 } }; Patch(Dk, D0, .006, false, 8, 6); Patch(Dk, D1, .006, false, 6, 3); for (int32 k = 0; k < 4; ++k) Strip(Me, { .29, .222 + k * .029 }, { .55 + k * .012, .222 + k * .029 }, .003, .010, false);
		Pa.Col = FLinearColor::White; Strip(Pa, { .685, .27 }, { .770, .452 }, .010, .012, false);
	}
	Wide(Dk, { Xn - .02, 0, Zb + (Mk ? .085 : .125) }, { .035, Hf * .62, Mk ? .040 : .075 });                                   // lower intake
	if (!Mk && !Road) Wide(Me, { Xn - .010, 0, Zb + .125 }, { .030, Hf * .46, .050 });                                  // intercooler
	if (!Mk && !Road) for (int32 K = -3; K <= 3; ++K) Wide(Dk, { Xn + .021, 0, Zb + .125 + K * .014 }, { .002, Hf * .46, .0025 });
	if (Gt)
	{
		// Round off the ends of the mouth, and a duct with a round lamp on each side
		for (int32 M = -1; M < 2; M += 2) { Dk.Cyl({ Xn - .05, M * Hf * .62, Zb + .125 }, { Xn + .014, M * Hf * .62, Zb + .125 }, .075, .075, 24);
			const FVector C(Xn + .004, M * Hf * .865, Zb + .15); Dk.Cyl(C - FVector(.08, 0, 0), C + FVector(.012, 0, 0), .068, .066, 26); Me.Cyl(C, C + FVector(.018, 0, 0), .044, .042, 24); Hd.Cyl(C, C + FVector(.022, 0, 0), .035, .030, 22); }
	}
	else if (!Mk) { Pair(Dk, { Xn - .03, Hf * .80, Zb + .13 }, { .04, .085, .055 }); Pair(Hd, { Xn + .004, Hf * .80, Zb + .13 }, { .010, .040, .022 }); }
	// A headlamp: dark housing, chrome reflector, round lenses in rings and a light strip along the bottom
	auto Lens = [&](const FVector& P, const FVector& H)
	{
		Pair(Dk, P, H); const double fx = P.X + H.X, r = FMath::Min(H.Z * .74, .046); if (!bFine || r < .017) { Pair(Hd, { fx, P.Y, P.Z }, { .003, H.Y * .94, H.Z * .82 }); return; }
		Me.Col = FLinearColor(.34f, .35f, .38f, 0); Pair(Me, { fx, P.Y, P.Z }, { .0015, H.Y - .006, H.Z - .005 }); Me.Col = FLinearColor(.55f, .57f, .62f, 0); const int32 N = FMath::Clamp(int32(H.Y / (r * 1.12)), 1, 2);
		for (int32 M = -1; M < 2; M += 2) for (int32 K = 0; K < N; ++K) { const double y = M * (P.Y + (N == 1 ? 0 : (K ? -.5 : .5) * H.Y)), z = P.Z + H.Z * .10; Me.Cyl({ fx, y, z }, { fx + .010, y, z }, r, r * .94, 22); Dk.Cyl({ fx + .009, y, z }, { fx + .0108, y, z }, r * .86, r * .86, 22); Hd.Cyl({ fx + .010, y, z }, { fx + .016, y, z }, r * .66, r * .52, 20); }
		Pair(Hd, { fx + .002, P.Y, P.Z - H.Z * .82 }, { .002, H.Y * .90, H.Z * .07 }); const FLinearColor Tc = Tl.Col; Tl.Col = FLinearColor(1, .36f, .03f, .10f); Pair(Tl, { fx + .002, P.Y + H.Y * .93, P.Z }, { .003, H.Y * .06, H.Z * .80 }); Tl.Col = Tc;
	};
	switch (T.Lamp)
	{
	case 0: Wide(Dk, { Xn - .02, 0, Lz + .01 }, { .028, Hf * .88, .055 }); Lens({ Xn - .014, Hf * .68, Lz + .01 }, { .030, .115, .040 }); Pair(Pa, { Xn - .31, Hf * .60, Nz + .085 }, { .085, .125, .060 }); Lens({ Xn - .222, Hf * .60, Nz + .088 }, { .006, .105, .045 }); break;
	case 1: Pair(Dk, { Xn - .10, Hf * .72, Lz + .055 }, { .115, .175, .050 }); Lens({ Xn - .092, Hf * .75, Lz + .055 }, { .115, .125, .034 }); Wide(Dk, { Xn - .01, 0, Lz + .05 }, { .018, Hf * .40, .026 }); break;
	case 2: Pair(Dk, { Xn - .03, Hf * .66, Lz }, { .040, .13, .030 }); Lens({ Xn - .022, Hf * .66, Lz }, { .040, .105, .019 }); Pair(Pa, { Xn - .40, Hf * .62, Nz + .12 }, { .095, .125, .055 }); Lens({ Xn - .303, Hf * .62, Nz + .122 }, { .006, .105, .040 }); break;
	case 3: Wide(Dk, { Xn - .02, 0, Lz + .03 }, { .028, Hf * .90, .070 }); Lens({ Xn - .018, Hf * .69, Lz + .035 }, { .034, .150, .050 }); for (int32 K = -2; K < 3; ++K) Wide(Me, { Xn + .009, 0, Lz + .03 + K * .022 }, { .003, Hf * .40, .0035 }); break;
	case 4: Pair(Dk, { Xn - .06, Hf * .70, Lz + .03 }, { .075, .170, .062 }); Lens({ Xn - .052, Hf * .72, Lz + .035 }, { .075, .135, .042 }); Wide(Dk, { Xn - .01, 0, Lz - .02 }, { .020, Hf * .44, .085 }); break;
	case 6:
	{
		// One teardrop cover wrapped over the corner of the wing, with three round lamps under it
		auto Skin = [&](double x, double q) { FVector P[NP]; Sect(x, P); const int32 J = FMath::Clamp(int32(q), 0, NP - 2); return FMath::Lerp(P[J], P[J + 1], q - J); };
		auto At = [&](double u, double v) { const double c = 7.7 + .9 * u, h = 2.75 * FMath::Sqrt(FMath::Max(0., FMath::Sin(PI * FMath::Pow(FMath::Lerp(.03, 1., u), .62)))); return Skin(Xn - .012 - .44 * u * (.55 + .45 * u), c + (v - .42) * h); };
		auto Nrm = [&](double u, double v) { FVector n = FVector::CrossProduct(At(u + .03, v) - At(u - .03, v), At(u, v + .06) - At(u, v - .06)).GetSafeNormal(); return n.X < 0 && n.Y < 0 ? -n : (n.Y + n.Z < 0 ? -n : n); };
		const int32 Nu = 18, Nv = 8; for (int32 M = -1; M < 2; M += 2) { const FVector Q(1, M, 1);
			for (int32 i = 0; i < Nu; ++i) for (int32 j = 0; j < Nv; ++j) { auto P = [&](int32 a, int32 b) { const double u = double(a) / Nu, v = double(b) / Nv, rim = a == 0 || a == Nu || b == 0 || b == Nv ? -.004 : .005; return (At(u, v) + Nrm(FMath::Clamp(u, .04, .94), FMath::Clamp(v, .1, .9)) * rim) * Q; }; Dk.Quad(P(i, j), P(i + 1, j), P(i + 1, j + 1), P(i, j + 1), Nrm((i + .5) / Nu, (j + .5) / Nv) * Q); }
			const double Lu[3] = { .20, .46, .70 }, Lr[3] = { .058, .052, .038 }; for (int32 k = 0; k < 3; ++k) { const FVector n = Nrm(Lu[k], .5), d = (n * .75 + FVector(.65, 0, .1)).GetSafeNormal() * Q, o = (At(Lu[k], .5) - n * .012) * Q; const double r = Lr[k]; Me.Cyl(o - d * .02, o + d * .026, r, r * .97, 26); Dk.Cyl(o + d * .024, o + d * .0268, r * .87, r * .87, 26); Hd.Cyl(o + d * .026, o + d * .034, r * .70, r * .52, 22); } }
		break;
	}
	case 7:
	{
		// Slim angular lamp running back round the corner: two slanted light arrows and two lens blocks
		const FVector2D H0[4] = { { .315, .598 }, { .825, .632 }, { .825, .722 }, { .345, .682 } }; Patch(Dk, H0, .005, false, 20, 4); Me.Col = FLinearColor(.26f, .27f, .30f, 0); for (double y : { .455, .665 }) { const FVector2D q[4] = { { y - .055, .628 }, { y + .040, .634 }, { y + .050, .676 }, { y - .045, .670 } }; Patch(Me, q, .009, false, 4, 2); } Me.Col = FLinearColor(.55f, .57f, .62f, 0);
		for (double y : { .455, .665 }) { const FVector2D q[4] = { { y - .040, .638 }, { y + .026, .642 }, { y + .034, .667 }, { y - .033, .663 } }; Patch(Hd, q, .012, false, 3, 1); }
		for (double y : { .535, .755 }) { Strip(Hd, { y - .014, .612 }, { y + .030, .660 }, .0075, .013, false); Strip(Hd, { y + .030, .656 }, { y - .004, .698 }, .0075, .013, false); }
		break;
	}
	case 8:
	{
		// A modern lamp drawn back round the corner: one lens block, a daytime light along its lower edge, a slim grille between the two
		const double z1 = Nz - .085, z0 = Nz - .215; const FVector2D H0[4] = { { Hf * .47, z0 + .030 }, { Hf * .985, z0 + .040 }, { Hf * .985, z1 + .012 }, { Hf * .50, z1 - .012 } }; Patch(Dk, H0, .005, false, 14, 4);
		Me.Col = FLinearColor(.30f, .31f, .34f, 0); for (double q : { .60, .78 }) { const FVector2D R[4] = { { Hf * (q - .055), z0 + .052 }, { Hf * (q + .055), z0 + .054 }, { Hf * (q + .060), z1 - .018 }, { Hf * (q - .050), z1 - .020 } }; Patch(Me, R, .008, false, 4, 2); } Me.Col = FLinearColor(.55f, .57f, .62f, 0);
		for (double q : { .60, .78 }) { const FVector2D R[4] = { { Hf * (q - .034), z0 + .062 }, { Hf * (q + .034), z0 + .064 }, { Hf * (q + .038), z1 - .028 }, { Hf * (q - .030), z1 - .030 } }; Patch(Hd, R, .011, false, 3, 2); }
		Strip(Hd, { Hf * .50, z0 + .040 }, { Hf * .95, z0 + .050 }, .0055, .011, false); const FLinearColor Tc = Tl.Col; Tl.Col = FLinearColor(1, .36f, .03f, .10f); const FVector2D Q[4] = { { Hf * .89, z0 + .060 }, { Hf * .96, z0 + .062 }, { Hf * .96, z1 - .010 }, { Hf * .89, z1 - .012 } }; Patch(Tl, Q, .010, false, 3, 2); Tl.Col = Tc;
		Wide(Dk, { Xn - .012, 0, (z0 + z1) / 2 }, { .020, Hf * .43, .050 }); for (int32 K = -1; K < 2; ++K) Wide(Me, { Xn + .008, 0, (z0 + z1) / 2 + K * .028 }, { .003, Hf * .41, K ? .0025 : .005 }); break;
	}
	case 9:
	{
		// Slim lights high on the wing, the headlamps below them, an upright barred grille and a light skid plate
		const FVector2D H0[4] = { { Hf * .50, Nz - .150 }, { Hf * .98, Nz - .140 }, { Hf * .98, Nz - .088 }, { Hf * .52, Nz - .100 } }, H1[4] = { { Hf * .60, Nz - .345 }, { Hf * .93, Nz - .330 }, { Hf * .95, Nz - .200 }, { Hf * .58, Nz - .205 } }; Patch(Dk, H0, .005, false, 12, 2); Patch(Dk, H1, .006, false, 8, 4);
		Strip(Hd, { Hf * .53, Nz - .126 }, { Hf * .95, Nz - .115 }, .010, .011, false); Me.Col = FLinearColor(.30f, .31f, .34f, 0); const FVector2D R[4] = { { Hf * .63, Nz - .325 }, { Hf * .90, Nz - .312 }, { Hf * .91, Nz - .220 }, { Hf * .62, Nz - .224 } }; Patch(Me, R, .009, false, 6, 3); Me.Col = FLinearColor(.55f, .57f, .62f, 0);
		for (double q : { .69, .83 }) { const FVector2D P[4] = { { Hf * (q - .042), Nz - .305 }, { Hf * (q + .042), Nz - .302 }, { Hf * (q + .042), Nz - .238 }, { Hf * (q - .042), Nz - .240 } }; Patch(Hd, P, .012, false, 3, 2); }
		Wide(Dk, { Xn - .012, 0, Nz - .20 }, { .022, Hf * .45, .100 }); for (int32 K = -4; K <= 4; ++K) Me.Box({ Xn + .010, K * Hf * .092, Nz - .20 }, { .004, .008, .086 }); Wide(Me, { Xn + .006, 0, Nz - .098 }, { .006, Hf * .46, .006 }); Wide(Me, { Xn - .004, 0, Zb + .045 }, { .020, Hf * .50, .022 }); break;
	}
	default: Pair(Dk, { Xn - .01, Hf * .70, Lz }, { .018, .13, .085 }); Lens({ Xn - .002, Hf * .70, Lz }, { .018, .10, .062 }); Wide(Dk, { Xn - .01, 0, Lz }, { .016, Hf * .44, .03 }); break;
	}
	if (L.Kit) { Wide(Dk, { Xn - .10, 0, Zb - .012 }, { .20, Hf * .97, .010 }); Pair(Dk, { Xn - .12, Hf + .015, Zb + .10 }, { .10, .012, .012 }); Pair(Dk, { (Af + Ar) / 2, W + .015, Zb + .012 }, { (Af - Ar) / 2 - Ra, .045, .018 }); }
	Tl.Col = FLinearColor(1, .10f, .02f, .15f); if (!Road) Tl.Box({ Xn + .03, Hf * -.42, Zb + .07 }, { .045, .012, .012 }); Tl.Col = FLinearColor(1, .03f, .05f, 1);  // tow strap

	// ---- Tail
	const double Ht = Half(Xt + .02), Tz = T.Tail - (Kei ? .22 : .165), Bx = Xt;
	// A tail lamp: red lens with ribs, an amber outer cell and a clear reversing cell
	auto Rear = [&](const FVector& P, const FVector& H)
	{
		Pair(Tl, P, H); if (!bFine) return; const double fx = P.X - H.X; const FLinearColor Tc = Tl.Col; for (int32 K = 1; K < 4; ++K) Pair(Dk, { fx - .001, P.Y, P.Z - H.Z + H.Z * K * .5 }, { .0015, H.Y, .0016 });
		if (H.Y > .07) { Tl.Col = FLinearColor(1, .36f, .03f, .10f); Pair(Tl, { fx - .001, P.Y + H.Y * .80, P.Z }, { .003, H.Y * .17, H.Z * .92 }); Tl.Col = Tc; Me.Col = FLinearColor(.75f, .76f, .78f, 0); Pair(Me, { fx - .001, P.Y - H.Y * .78, P.Z }, { .003, H.Y * .15, H.Z * .70 }); Me.Col = FLinearColor(.55f, .57f, .62f, 0); } Pair(Dk, { fx - .001, P.Y, P.Z + H.Z }, { .004, H.Y + .003, .003 }); Pair(Dk, { fx - .001, P.Y, P.Z - H.Z }, { .004, H.Y + .003, .003 });
	};
	switch (T.Rear)
	{
	case 0: Wide(Dk, { Bx + .015, 0, Tz }, { .028, Ht * .90, .062 }); Rear({ Bx + .008, Ht * .66, Tz }, { .030, .165, .045 }); break;
	case 1: Pair(Dk, { Bx + .05, Ht * .72, Tz + .01 }, { .065, .195, .072 }); Rear({ Bx + .044, Ht * .73, Tz + .012 }, { .065, .165, .052 }); break;
	case 2: Wide(Dk, { Bx + .015, 0, Tz }, { .028, Ht * .92, .060 }); for (int32 K = 0; K < 3; ++K) Rear({ Bx + .008, Ht * (.44 + .19 * K), Tz }, { .030, .062, .036 }); break;
	case 3: Pair(Dk, { Bx + .015, Ht * .62, Tz }, { .024, .255, .078 }); for (int32 K = 0; K < 2; ++K) for (int32 M = -1; M < 2; M += 2) { const double y = M * Ht * (.77 - .30 * K), r = K ? .056 : .070; Tl.Cyl({ Bx + .02, y, Tz }, { Bx - .018, y, Tz }, r, r, 20); Dk.Cyl({ Bx - .015, y, Tz }, { Bx - .021, y, Tz }, r * .45, r * .45, 14); } break;
	case 4: Pair(Dk, { Bx + .05, Ht * .84, Tz + .03 }, { .065, .100, .135 }); Rear({ Bx + .044, Ht * .85, Tz + .03 }, { .065, .075, .115 }); break;
	case 6:
		// Four round lamps a side in one rounded cluster, shrinking towards the plate
		for (int32 M = -1; M < 2; M += 2)
		{
			const double y0 = Ht * .285, y1 = Ht * .845, h = .074; Wide(Dk, { Bx + .010, M * (y0 + y1) / 2, Tz + .02 }, { .024, (y1 - y0) / 2, h }); for (double y : { y0, y1 }) Dk.Cyl({ Bx + .034, M * y, Tz + .02 }, { Bx - .014, M * y, Tz + .02 }, h, h, 24);
			const double r[4] = { .062, .057, .050, .043 }, f[4] = { .845, .650, .468, .305 }; const FLinearColor Tc = Tl.Col, Mc = Me.Col; for (int32 K = 0; K < 4; ++K) { const FVector P(Bx - .014, M * Ht * f[K], Tz + .02), d(-1, 0, 0); Me.Col = FLinearColor(.40f, .41f, .44f, 0); Me.Cyl(P, P + d * .006, r[K], r[K] * .97, 26); Tl.Col = K == 2 ? FLinearColor(1, .30f, .03f, .12f) : Tc; Tl.Cyl(P + d * .004, P + d * .014, r[K] * .88, r[K] * .74, 26); if (bFine) { Dk.Cyl(P + d * .0135, P + d * .0146, r[K] * .50, r[K] * .50, 22); Tl.Cyl(P + d * .014, P + d * .018, r[K] * .40, r[K] * .30, 20); } } Tl.Col = Tc; Me.Col = Mc;
		}
		break;
	case 7:
	{
		// Slim L-shaped lamps with glowing threads, joined by the lip of the boot lid
		const FVector2D A0[4] = { { .36, .838 }, { .838, .826 }, { .838, .925 }, { .36, .912 } }, A1[4] = { { .66, .765 }, { .818, .760 }, { .838, .830 }, { .70, .836 } }; Patch(Dk, A0, .005, true, 18, 4); Patch(Dk, A1, .005, true, 8, 3);
		const FLinearColor Tc = Tl.Col; Tl.Col = FLinearColor(.45f, .008f, .015f, .10f); const FVector2D B0[4] = { { .375, .848 }, { .828, .836 }, { .828, .915 }, { .375, .902 } }, B1[4] = { { .69, .775 }, { .812, .770 }, { .828, .836 }, { .72, .842 } }; Patch(Tl, B0, .008, true, 16, 3); Patch(Tl, B1, .008, true, 7, 2); Tl.Col = Tc;
		for (int32 k = 0; k < 3; ++k) { const double o = k * .019; Strip(Tl, { .385, .893 - o * .8 }, { .818 - o, .905 - o }, .0045, .012, true); Strip(Tl, { .818 - o, .905 - o }, { .804 - o, .785 + o * .4 }, .0045, .012, true); Strip(Tl, { .804 - o, .785 + o * .4 }, { .715 + o * .3, .787 + o * .4 }, .0045, .012, true); }
		break;
	}
	case 8:
	{
		// Wide lamps wrapped round the corners, a glowing outline inside and a chrome strip across the lid
		const FVector2D A0[4] = { { Ht * .50, Tz - .035 }, { Ht * .985, Tz - .060 }, { Ht * .985, Tz + .065 }, { Ht * .47, Tz + .050 } }; Patch(Dk, A0, .004, true, 14, 4); const FLinearColor Tc = Tl.Col; Tl.Col = FLinearColor(.50f, .010f, .016f, .12f); const FVector2D B0[4] = { { Ht * .525, Tz - .026 }, { Ht * .975, Tz - .050 }, { Ht * .975, Tz + .056 }, { Ht * .495, Tz + .042 } }; Patch(Tl, B0, .007, true, 14, 3);
		Tl.Col = FLinearColor(1, .36f, .03f, .10f); const FVector2D C0[4] = { { Ht * .70, Tz - .004 }, { Ht * .86, Tz - .008 }, { Ht * .86, Tz + .018 }, { Ht * .70, Tz + .018 } }; Patch(Tl, C0, .009, true, 5, 1); Tl.Col = Tc;
		Strip(Tl, { Ht * .52, Tz + .034 }, { Ht * .955, Tz + .044 }, .0065, .011, true); Strip(Tl, { Ht * .955, Tz + .044 }, { Ht * .955, Tz - .036 }, .0065, .011, true); Strip(Tl, { Ht * .955, Tz - .036 }, { Ht * .56, Tz - .016 }, .0065, .011, true); Wide(Me, { Bx + .004, 0, Tz + .010 }, { .010, Ht * .45, .007 }); break;
	}
	case 9:
	{
		// Upright lamps at the corners joined by one line of light
		const FVector2D A0[4] = { { Ht * .74, Tz - .190 }, { Ht * .965, Tz - .200 }, { Ht * .985, Tz + .060 }, { Ht * .60, Tz + .055 } }; Patch(Dk, A0, .004, true, 8, 8); const FLinearColor Tc = Tl.Col; Tl.Col = FLinearColor(.50f, .010f, .016f, .12f); const FVector2D B0[4] = { { Ht * .765, Tz - .178 }, { Ht * .950, Tz - .188 }, { Ht * .968, Tz + .048 }, { Ht * .64, Tz + .044 } }; Patch(Tl, B0, .007, true, 8, 7);
		Tl.Col = FLinearColor(1, .36f, .03f, .10f); const FVector2D C0[4] = { { Ht * .79, Tz - .150 }, { Ht * .925, Tz - .156 }, { Ht * .930, Tz - .110 }, { Ht * .785, Tz - .106 } }; Patch(Tl, C0, .009, true, 4, 2); Tl.Col = Tc;
		Strip(Tl, { Ht * .64, Tz + .030 }, { Ht * .955, Tz + .034 }, .0075, .011, true); Strip(Tl, { Ht * .935, Tz + .030 }, { Ht * .925, Tz - .095 }, .0075, .011, true); Wide(Dk, { Bx + .006, 0, Tz + .030 }, { .012, Ht * .60, .016 }); Wide(Tl, { Bx - .004, 0, Tz + .030 }, { .005, Ht * .60, .0055 }); Wide(Me, { Bx + .010, 0, Zb + .050 }, { .070, Ht * .46, .020 }); break;
	}
	default: Rear({ Bx - .002, Ht * .80, .52 }, { .012, .055, .075 }); break;
	}
	Wide(Dk, { Bx + .03, 0, Zb + .070 }, { .085, Ht * .66, .080 }); if (L.Kit) for (int32 K = -2; K <= 2; ++K) Wide(Dk, { Bx - .02, K * .17, Zb + .035 }, { .075, .006, .040 });
	const double Pz = Kei ? .40 : Tz - .125; Sg.Quad({ Bx - .012, -.165, Pz - .0825 }, { Bx - .012, .165, Pz - .0825 }, { Bx - .012, .165, Pz + .0825 }, { Bx - .012, -.165, Pz + .0825 }, FVector(-1, 0, 0), FVector2D(.752, .998), FVector2D(.998, .877));
	O.NumExhaust = (S.body == 3 || S.body == 2 || Mk) ? 2 : 1;
	if (Road) { O.Exhaust[0] = FVector(Bx - .02, Ht * .60, Zb + .02); Dk.Cyl({ Bx + .20, Ht * .60, Zb + .03 }, { Bx - .015, Ht * .60, Zb + .015 }, .026, .026, 12); }
	else for (int32 K = 0; K < O.NumExhaust; ++K) { const double y = Ht * (O.NumExhaust == 2 ? (K ? .56 : -.56) : .58); const FVector e(Bx - (Gt ? .15 : .09), y, Zb + (Gt ? .105 : .075)); const double g = Gt ? 1.35 : 1; Me.Cyl({ Bx + .10, y, Zb + .06 }, e, .058 * g, .062 * g, 24, false); Me.Cyl(e, { Bx + .02, y, Zb + .065 }, .050 * g, .046 * g, 24, false); Dk.Cyl({ Bx - .02, y, Zb + .068 }, { Bx - .03, y, Zb + .068 }, .050 * g, .050 * g, 24); Me.Cyl(e + FVector(.03, 0, 0), e - FVector(.006, 0, 0), .061 * g, .063 * g, 24); Dk.Cyl(e, e - FVector(.0075, 0, 0), .054 * g, .054 * g, 24); O.Exhaust[K] = e; if (Mk) { const FVector d(0, K ? -.150 : .150, 0); Me.Cyl(FVector(Bx + .10, y, Zb + .06) + d, e + d, .058, .062, 24, false); Me.Cyl(e + d + FVector(.03, 0, 0), e + d - FVector(.006, 0, 0), .061, .063, 24); Dk.Cyl(e + d, e + d - FVector(.0075, 0, 0), .054, .054, 24); } }

	// ---- The small things: shut lines, trim, wipers, badges
	{
		auto Deck = [&](double x, double y) { FVector P[NP]; Sect(x, P); y = FMath::Abs(y); for (int32 J = 9; J + 1 < NP; ++J) if (y >= P[J + 1].Y) return FMath::Lerp(P[J + 1].Z, P[J].Z, FMath::Clamp((y - P[J + 1].Y) / FMath::Max(1e-4, P[J].Y - P[J + 1].Y), 0., 1.)); return P[NP - 1].Z; };
		auto Line = [&](FVector2D a, FVector2D b, int32 N, double w) { for (int32 K = 0; K < N; ++K) { const FVector2D p = FMath::Lerp(a, b, double(K) / N), q = FMath::Lerp(a, b, double(K + 1) / N); const FVector A(p.X, p.Y, Deck(p.X, p.Y) + .0025), B(q.X, q.Y, Deck(q.X, q.Y) + .0025), D = FVector::CrossProduct(B - A, FVector::UpVector).GetSafeNormal() * w; Dk.Quad(A - D, B - D, B + D, A + D, FVector(0, 0, 1)); } }; auto Both = [&](FVector2D a, FVector2D b, int32 N, double w) { Line(a, b, N, w); Line({ a.X, -a.Y }, { b.X, -b.Y }, N, w); };
		const double yb = W * .80, yn = Hf * .74, xn = Xn - (Kei ? .10 : .20); if (!Kei) { Both({ Xc + .02, yb }, { xn + .06, yn }, 14, .0032); Both({ xn + .06, yn }, { xn, yn * .82 }, 3, .0032); Line({ xn, -yn * .82 }, { xn, yn * .82 }, 10, .0032); }
		if (!Kei && Xrb - Xt > .34) { Both({ Xrb - .07, W * .74 }, { Xt + .13, Ht * .76 }, 8, .0032); Line({ Xt + .13, -Ht * .76 }, { Xt + .13, Ht * .76 }, 10, .0032); }
		const double zf = Zb + (Top(Af) - Zb) * .52; if (!Kei) { Seam(Af + Ra * .93, zf, Xn - .20, zf + .02); Seam(Ar - Rr * .93, zf, Xt + .20, zf + .03); }
		for (int32 M = -1; M < 2; M += 2)
		{
			const double xi = Af - Ra - .07, zi = FMath::Lerp(Zb, Top(Af), .66); const FLinearColor Tc = Tl.Col; Tl.Col = FLinearColor(1, .36f, .03f, .10f); Tl.Box({ xi, M * (Side(xi, zi) + .003), zi }, { .030, .004, .009 }); Tl.Col = FLinearColor(.8f, .02f, .02f, .05f); Tl.Box({ Xt - .003, M * Ht * .78, Zb + .20 }, { .005, .060, .012 }); Tl.Col = Tc;
			// Rubber along the window base, and the roof gutters
			for (int32 K = 0; K < 12; ++K) { const FVector A = SideP(K / 12., .022) * FVector(1, M, 1), B = SideP((K + 1) / 12., .022) * FVector(1, M, 1), n(0, M * .006, 0), z(0, 0, .008); Dk.Quad(A + n - z, B + n - z, B + n + z, A + n + z, FVector(0, M, 0)); Dk.Quad(A + n + z, B + n + z, B - n + z, A - n + z, FVector(0, 0, 1)); if (!Kei) { const FVector E = RoofP(K / 12., M * .90) + FVector(0, 0, .002), F = RoofP((K + 1) / 12., M * .90) + FVector(0, 0, .002), d(0, .004, 0); Dk.Quad(E - d, F - d, F + d, E + d, FVector(0, 0, 1)); } }
		}
		if (!Kei) { const double x0 = Ar + (T.Hatch ? -.09 : .02), z0 = FMath::Max(Arch(Ar, 0) + .055, Top(Ar) - .24); auto Fl = [&](double xa, double za, double xb, double zb2) { const FVector A(xa, Side(xa, za) + .003, za), B(xb, Side(xb, zb2) + .003, zb2), D = FVector::CrossProduct(B - A, FVector(0, 1, 0)).GetSafeNormal() * .003; Dk.Quad(A - D, B - D, B + D, A + D, FVector(0, 1, 0)); }; Fl(x0, z0, x0 + .13, z0); Fl(x0 + .13, z0, x0 + .13, z0 + .12); Fl(x0 + .13, z0 + .12, x0, z0 + .12); Fl(x0, z0 + .12, x0, z0); }   // fuel flap
		// Number plate and badge up front, badge and high brake light behind
		const double Fz = Zb + .268, Fx = Xn + (Mk ? .024 : 0); Dk.Box({ Fx + .004, 0, Fz }, { .008, .172, .062 }); Sg.Quad({ Fx + .0135, .165, Fz - .057 }, { Fx + .0135, -.165, Fz - .057 }, { Fx + .0135, -.165, Fz + .057 }, { Fx + .0135, .165, Fz + .057 }, FVector(1, 0, 0), FVector2D(.752, .998), FVector2D(.998, .877));
		if (bFine)
		{
			Me.Cyl({ Xn - .01, 0, Nz - .050 }, { Xn + .006, 0, Nz - .050 }, .026, .023, 20); Me.Cyl({ Bx + .01, 0, T.Tail - .055 }, { Bx - .006, 0, T.Tail - .055 }, .024, .021, 20); if (!Mk) for (int32 K = -9; K <= 9; ++K) Dk.Box({ Xn + .021, K * Hf * .05, Zb + .125 }, { .002, .0022, .050 });
			for (int32 K = 0; K < 5; ++K) Me.Box({ Bx - .004, -Ht * .26 - K * .026, T.Tail - .055 }, { .003, .008, K & 1 ? .008 : .011 });   // model script
			const FVector fn = FVector(F1.Z - F0.Z, 0, F0.X - F1.X).GetSafeNormal() * .012; for (int32 K = 0; K < 2; ++K) { const double w0 = K ? -.10 : -.72, w1 = K ? .62 : .02; const FVector A = EndP(F0, F1, w0, .015, Bf) + fn, B = EndP(F0, F1, w1, .20, Bf) + fn; Dk.Cyl(A - fn, A + fn * .4, .016, .014, 10); Dk.Beam(A, FMath::Lerp(A, B, .55), .013, .010); Dk.Beam(EndP(F0, F1, w0 + .22, .075, Bf) + fn * .8, EndP(F0, F1, w1 + .22, .245, Bf) + fn * .8, .009, .012); }
			{ const FVector A = EndP(R0, R1, 0, .955, -.04); Tl.Box(A + FVector(-.012, 0, .004), { .008, .115, .007 }); const FVector rn = FVector(R0.Z - R1.Z, 0, R0.X - R1.X).GetSafeNormal() * -.003; if (S.body == 5 || T.Hatch) { const FVector P0 = EndP(R0, R1, 0, .08, -.04) + rn * 4, P1 = EndP(R0, R1, .55, .22, -.04) + rn * 4; Dk.Beam(P0, P1, .012, .012); Dk.Cyl(P0 - rn * 4, P0 + rn, .020, .018, 12); } }
			{ const FVector A = RoofP(.90, 0); Dk.Tri(A + FVector(.075, 0, -.004), A + FVector(-.045, .020, -.004), A + FVector(-.040, 0, .050), FVector(0, 1, .2)); Dk.Tri(A + FVector(.075, 0, -.004), A + FVector(-.045, -.020, -.004), A + FVector(-.040, 0, .050), FVector(0, -1, .2)); Dk.Tri(A + FVector(-.045, .020, -.004), A + FVector(-.045, -.020, -.004), A + FVector(-.040, 0, .050), FVector(-1, 0, 0)); }   // aerial fin
			if (!Kei) for (int32 M = -1; M < 2; M += 2) { const double x = Xc + .10, y = M * .28; Dk.Box({ x, y, Deck(x, y) + .005 }, { .012, .010, .006 }); }   // washer jets
			for (int32 M = -1; M < 2; M += 2) { Me.Cyl({ Xt + .30, M * .50, Zb + .04 }, { Xt + .02, M * .50, Zb + .04 }, .010, .010, 8); if (!Kei && !Road) { const double x = Af - Ra - .10, z = FMath::Lerp(Zb, Top(Af), .45); for (int32 K = 0; K < 3; ++K) Dk.Box({ x - K * .030, M * (Side(x - K * .030, z) + .001), z }, { .008, .004, .045 }, FQuat(FVector::RightVector, .30)); } }   // wing vents
		}
	}

	{ const double Hn = Half(Xn - .02), z1 = T.Nose - .105, zr = T.Tail - .165; FVector2D A0[4] = { { Hn * .88, z1 - .078 }, { Hn * .95, z1 - .074 }, { Hn * .95, z1 - .005 }, { Hn * .88, z1 - .010 } }; const FVector2D A1[4] = { { Hn * .55, z1 - .066 }, { Hn * .92, z1 - .058 }, { Hn * .92, z1 - .048 }, { Hn * .55, z1 - .056 } }; if (T.Lamp == 9) { const double d = -.042; for (int32 k = 0; k < 4; ++k) A0[k] = FVector2D(Hn * (k == 0 || k == 3 ? .80 : .955), z1 + d + (k < 2 ? 0 : .030)); } Patch(O.Amber, A0, .015, false, 4, 2); if (T.Lamp == 8) Patch(O.Amber, A1, .015, false, 10, 1);
	const double Hb = Half(Xt + .02); const FVector2D B0[4] = { { Hb * .74, zr - .012 }, { Hb * .90, zr - .016 }, { Hb * .90, zr + .022 }, { Hb * .74, zr + .022 } }; Patch(O.Amber, B0, .014, true, 6, 1); }
	if (T.Rails) for (int32 M = -1; M < 2; M += 2) { for (int32 K = 0; K < 8; ++K) Dk.Beam(RoofP(.10 + .10 * K, M * .90) + FVector(0, 0, .040), RoofP(.20 + .10 * K, M * .90) + FVector(0, 0, .040), .034, .024); for (double u : { .10, .50, .90 }) Dk.Beam(RoofP(u, M * .90), RoofP(u, M * .90) + FVector(0, 0, .034), .030, .022); }
	if (T.Hatch) { const double zs = Zr - .030; for (int32 K = -6; K < 6; ++K) { auto E = [&](int32 k, double b, double h) { const double v = k / 6. * .94; return RoofP(1, v) + FVector(-b, 0, h - .5 * b * .25); }; Gh.Quad(E(K, -.03, .006), E(K + 1, -.03, .006), E(K + 1, .13, .006), E(K, .13, .006), FVector(0, 0, 1)); Dk.Quad(E(K, .13, .006), E(K + 1, .13, .006), E(K + 1, .10, -.020), E(K, .10, -.020), FVector(-1, 0, 0)); Dk.Quad(E(K, .10, -.020), E(K + 1, .10, -.020), E(K + 1, -.02, -.012), E(K, -.02, -.012), FVector(0, 0, -1)); } (void)zs; }   // lip over the tailgate glass
	// ---- Bonnet and wing options
	auto Deckz = [&](double x, double y) { FVector P[NP]; Sect(x, P); y = FMath::Abs(y); for (int32 J = 9; J + 1 < NP; ++J) if (y >= P[J + 1].Y) return FMath::Lerp(P[J + 1].Z, P[J].Z, FMath::Clamp((y - P[J + 1].Y) / FMath::Max(1e-4, P[J].Y - P[J + 1].Y), 0., 1.)); return P[NP - 1].Z; };
	const double Hx = (Xn + Xc) / 2 - .05;
	if (!Kei && L.Hood == 1) for (int32 K = 0; K < 3; ++K) for (int32 M = -1; M < 2; M += 2) { FVector P[NP]; const double x = Hx - .22 + K * .11; Sect(x, P); auto Zy = [&](double y) { for (int32 J = 9; J + 1 < NP; ++J) if (y >= P[J + 1].Y) return FMath::Lerp(P[J + 1].Z, P[J].Z, (y - P[J + 1].Y) / FMath::Max(1e-4, P[J].Y - P[J + 1].Y)); return P[NP - 1].Z; }; const double za = Zy(.12), zb = Zy(.36), sl = (Top(x + .05) - Top(x - .05)) / .1; Dk.Box({ x, M * .24, (za + zb) / 2 - .003 }, { .032, .13, .009 }, FQuat(FVector::ForwardVector, M * FMath::Atan2(zb - za, .24)) * FQuat(FVector::RightVector, -FMath::Atan(sl) - .06)); }   // louvres laid on the curve of the bonnet
	if (!Kei && L.Hood == 2) { Pa.Box({ Hx - .12, 0, Top(Hx - .12) + .025 }, { .22, .20, .035 }, FQuat(FVector::RightVector, .10)); Dk.Box({ Hx + .099, 0, Top(Hx + .1) + .030 }, { .006, .17, .022 }); }
	const double Wx = Xt + .12, Wz = Top(Xt + .1);
	if (Kei) { Pa.Box({ (Xrb + Xt) / 2 - .02, W * .965, T.Tail + .13 }, { (Xrb - Xt) / 2 - .03, .018, .15 }); Pa.Box({ (Xrb + Xt) / 2 - .02, -W * .965, T.Tail + .13 }, { (Xrb - Xt) / 2 - .03, .018, .15 }); Pa.Box({ Xt + .03, 0, T.Tail + .13 }, { .018, W * .97, .15 }); Dk.Box({ (Xrb + Xt) / 2, 0, T.Tail + .004 }, { (Xrb - Xt) / 2 - .04, W * .94, .006 }); for (int32 M = -1; M < 2; M += 2) { Me.Beam({ Xrb - .08, M * W * .9, T.Tail }, { Xrb - .08, M * W * .82, T.Roof - .10 }, .035, .035); } Me.Beam({ Xrb - .08, -W * .82, T.Roof - .10 }, { Xrb - .08, W * .82, T.Roof - .10 }, .035, .035); }
	const double Wz0 = Kei ? T.Tail + .28 : Wz;
	if (Mk && L.Wing != 1) for (int32 K = -8; K < 8; ++K) { auto E = [&](int32 k, double x, double h) { const double y = Ht * .86 * k / 8.; return FVector(Xt + x, y, Deckz(Xt + FMath::Max(.03, x), y) + h); }; const int32 q = K + 1; Dk.Quad(E(K, .15, .001), E(q, .15, .001), E(q, .025, .034), E(K, .025, .034), FVector(.3, 0, 1)); Dk.Quad(E(K, .025, .034), E(q, .025, .034), E(q, .035, -.004), E(K, .035, -.004), FVector(-1, 0, 0)); }   // slim carbon lip along the boot
	if (L.Wing == 1) Pa.Box({ Wx - .03, 0, Wz0 + .022 }, { .13, Ht * .88, .020 }, FQuat(FVector::RightVector, .30));
	else if (L.Wing == 2) { Pa.Box({ Wx, 0, Wz0 + .17 }, { .11, Ht * .86, .014 }, FQuat(FVector::RightVector, .10)); Pair(Pa, { Wx + .01, Ht * .74, Wz0 + .08 }, { .06, .014, .09 }); }
	else if (L.Wing == 3) { Dk.Box({ Wx - .06, 0, Wz0 + .34 }, { .135, Ht * .98, .014 }, FQuat(FVector::RightVector, .16)); Dk.Box({ Wx - .20, 0, Wz0 + .385 }, { .045, Ht * .98, .009 }, FQuat(FVector::RightVector, .45)); Pair(Me, { Wx - .02, Ht * .42, Wz0 + .16 }, { .055, .008, .18 }); Pair(Pa, { Wx - .08, Ht * .985, Wz0 + .33 }, { .19, .007, .095 }); }
	else if (L.Wing == 4) { Pa.Box({ Wx - .10, 0, Wz0 + .12 }, { .24, Ht * .93, .016 }, FQuat(FVector::RightVector, .42)); Pair(Pa, { Wx - .05, Ht * .92, Wz0 + .07 }, { .17, .012, .08 }); }
	else if (L.Wing == 5)
	{
		// A tall hoop in one piece: it grows out of the rear corners, turns over in a soft radius and arches across the tail
		const double Hy = Ht * .90, Hh = .275, Rc = .115; TArray<FVector> C, U; auto Add = [&](double y, double z, double ny, double nz) { C.Add({ Wx + .02 - .07 * FMath::Clamp(z / Hh, 0., 1.), y, Wz0 - .03 + z }); U.Add({ 0, ny, nz }); };
		for (int32 K = 0; K < 5; ++K) Add(Hy + .012 * (1 - K / 4.), (Hh - Rc) * K / 4., 1, 0); for (int32 K = 1; K <= 7; ++K) { const double a = PI / 2 * K / 7.; Add(Hy - Rc + Rc * cos(a), Hh - Rc + Rc * sin(a), cos(a), sin(a)); }
		for (int32 K = 1; K < 14; ++K) { const double y = (Hy - Rc) * (1 - K / 7.); Add(y, Hh + .030 * (1 - FMath::Square(y / (Hy - Rc))), 0, 1); }
		for (int32 K = 7; K >= 0; --K) { const double a = PI / 2 * K / 7.; Add(-(Hy - Rc + Rc * cos(a)), Hh - Rc + Rc * sin(a), -cos(a), sin(a)); } for (int32 K = 3; K >= 0; --K) Add(-(Hy + .012 * (1 - K / 4.)), (Hh - Rc) * K / 4., -1, 0);
		const double Sx[8] = { .105, .070, .010, -.060, -.118, -.060, .010, .070 }, Sn[8] = { .000, .013, .018, .014, .010, -.004, -.010, -.008 }; // wing section: along the car, and outwards from the hoop
		for (int32 K = 0; K + 1 < C.Num(); ++K) for (int32 J = 0; J < 8; ++J)
		{
			auto P = [&](int32 i, int32 j) { const double leg = 1 + .30 * (1 - FMath::Clamp((C[i].Z - Wz0 + .03) / (Hh - Rc), 0., 1.)); return C[i] + FVector(Sx[j & 7] * leg, 0, FMath::Abs(U[i].Z) * -.10 * Sx[j & 7]) + U[i] * Sn[j & 7]; }; const int32 j = J, k = (J + 1) & 7;
			Pa.Quad(P(K, j), P(K + 1, j), P(K + 1, k), P(K, k), (U[K] + U[K + 1]) * .5 * (J < 4 ? 1. : -1.) + FVector(J == 0 || J == 7 ? .4 : (J == 3 || J == 4 ? -.4 : 0), 0, 0));
		}
		Tl.Box({ Wx - .172, 0, Wz0 - .03 + Hh + .036 }, { .004, .16, .006 });
	}

	// Curve the flat nose and tail in plan view, taking all the lamps and trim with them
	auto Bend = [&](const FVector& P) { FVector R = P; const double y2 = FMath::Square(P.Y / W); if (P.X > Af) R.X -= (Kei ? .05 : (Gt || Mk ? .27 : .17)) * y2 * FMath::Square((P.X - Af) / T.Fo); if (P.X < Ar) R.X += (Gt || Mk ? .16 : .09) * y2 * FMath::Square((Ar - P.X) / T.Ro); if (P.X <= Xc + .3 && P.X > Xrf - .2 && P.Z > T.Cowl - .05 && !Kei) R.X -= .10 * y2 * FMath::Clamp((T.Roof - P.Z) / (T.Roof - T.Cowl), 0., 1.) * FMath::Clamp((P.X - Xrf + .1) / .2, 0., 1.); return R; };
	for (int32 K = 0; K < CP_Num; ++K) if (K != CP_Sign || true) O.P[K].Deform(Bend); O.MirrorFace.Deform(Bend); O.Amber.Deform(Bend);
	// Bolt-on arches
	if ((L.Kit == 2 && !Gt && !Mk) || T.Clad) for (int32 A = 0; A < 2; ++A) // the two wide coupes have their arches moulded in
	{
		const double ax = A ? Ar : Af, r = A ? Rr : Ra, wr = A ? S.radiusR : S.radiusF;
		for (int32 M = -1; M < 2; M += 2) for (int32 K = 0; K < 18; ++K)
		{
			const double t0 = PI * (K / 18. * 1.12 - .06), t1 = PI * ((K + 1) / 18. * 1.12 - .06); auto Q = [&](double t, double rr, double y) { const double x = ax + rr * cos(t), z = wr + rr * sin(t); return FVector(x, M * (Half(x) + y), z); };
			const double out = T.Clad ? .022 : (A ? Kr : Kf) + .035; const FVector u(cos((t0 + t1) / 2), 0, sin((t0 + t1) / 2));
			Dk.Quad(Q(t0, r, out), Q(t1, r, out), Q(t1, r + .055, out - .01), Q(t0, r + .055, out - .01), FVector(0, M, 0)); Dk.Quad(Q(t0, r + .055, out - .01), Q(t1, r + .055, out - .01), Q(t1, r + .075, .01), Q(t0, r + .075, .01), u + FVector(0, M, 0)); Dk.Quad(Q(t0, r, out), Q(t1, r, out), Q(t1, r, 0), Q(t0, r, 0), -u);
		}
	}
	for (int32 K = 0; K < Pa.V.Num(); ++K) { Pa.UV[K] = FVector2D(Pa.V[K].X, Pa.V[K].Z); Pa.UV1[K] = FVector2D(Pa.V[K].Y, 0); }
	Gh.Deform(Bend); Gh.Smooth(62); Pa.Smooth(38); O.BodyIndices = Pa.I.Num(); Pa.Append(Gh); O.Lining = Gh; { FKit& Q = O.Lining; for (int32 K = 0; K < Q.V.Num(); ++K) { Q.V[K] -= Q.N[K] * .009; Q.N[K] = -Q.N[K]; Q.C[K] = FLinearColor(.045f, .046f, .050f, 0); } for (int32 K = 0; K + 2 < Q.I.Num(); K += 3) Swap(Q.I[K + 1], Q.I[K + 2]); } for (int32 K = 0; K < Pa.V.Num(); ++K) { Pa.UV[K] = FVector2D(Pa.V[K].X, Pa.V[K].Z); Pa.UV1[K] = FVector2D(Pa.V[K].Y, 0); }
	Dk.Smooth(30); Me.Smooth(40); Tl.Smooth(30); Gl.Smooth(35);
	O.Cabin = { Xc, Xrf, Xrr, Xrb, T.Cowl, Kei ? T.Cowl : T.Tail, T.Roof, W, F1.Y }; O.HalfW = W + (T.Clad ? .022 : FMath::Max(Kf, Kr)); O.NoseX = Xn; O.TailX = Xt; O.RoofZ = T.Roof;
}

void BuildWheel(double R, double Wmm, int32 St, FKit& Ru, FKit& Lt, FKit& Rm)
{
	const double w = Wmm * .0005 + .012, r = R - (.044 + Wmm * .00012); Ru.Col = FLinearColor(.020f, .020f, .026f, 0);
	Ru.Lathe({ { r, -w * .92 }, { R - .022, -w }, { R - .004, -w * .82 }, { R, -w * .56 }, { R, -w * .44 }, { R - .008, -w * .43 }, { R - .008, -w * .33 }, { R, -w * .32 }, { R, -w * .06 }, { R - .008, -w * .05 }, { R - .008, w * .05 }, { R, w * .06 }, { R, w * .32 }, { R - .008, w * .33 }, { R - .008, w * .43 }, { R, w * .44 }, { R, w * .56 }, { R - .004, w * .82 }, { R - .013, w * .94 }, { R - .016, w * .985 }, { R - .022, w }, { FMath::Lerp(r, R, .5), w * 1.01 }, { r + .010, w * .985 }, { r + .007, w * 1.0 }, { r, w * .92 } }, 44);
	Lt.Col = FLinearColor(.75f, .75f, .72f, 0); for (int32 K = 0; K < 2; ++K) for (int32 J = 0; J < 5; ++J) { const double a = PI * K + J * .13, b = a + .085; auto P = [&](double t, double q) { return FVector(q * cos(t), w + .002, q * sin(t)); }; Lt.Quad(P(a, R - .050), P(b, R - .050), P(b, R - .030), P(a, R - .030), FVector(0, 1, 0)); }  // tyre lettering
	const FLinearColor Face(1, 1, 1, 0), Dim(.30f, .30f, .32f, 0); const double lip = w * .93, dish = St == 4 ? w * .10 : (St == 1 ? w * .55 : w * .42);
	Rm.Col = Face; Rm.Lathe({ { r - .022, lip - .004 }, { r + .002, lip }, { r + .004, lip - .008 } }, 40); for (int32 K = 0; K < 40; ++K) { const double a = 2 * PI * K / 40, b = 2 * PI * (K + 1) / 40; auto P = [&](double t, double q, double y) { return FVector(q * cos(t), y, q * sin(t)); }; Rm.Col = Face; Rm.Quad(P(a, r - .020, lip), P(b, r - .020, lip), P(b, r + .003, lip), P(a, r + .003, lip), FVector(0, 1, 0)); Rm.Quad(P(a, r - .020, lip), P(b, r - .020, lip), P(b, r - .030, dish), P(a, r - .030, dish), FVector(-cos(a), .1, -sin(a))); Rm.Col = Dim * .4f; Rm.Quad(P(a, r - .030, dish), P(b, r - .030, dish), P(b, r - .030, -w * .9), P(a, r - .030, -w * .9), FVector(-cos(a), 0, -sin(a))); }
	const double hy = dish + .010; Rm.Col = Face; const double rr = r - .024;
	auto Spoke = [&](double a, double w0, double w1, double y0, double y1, double th, double lean) { const FVector d(cos(a), 0, sin(a)), e(cos(a + lean), 0, sin(a + lean)), s(-sin(a), 0, cos(a)), n(0, 1, 0); const FVector A = d * .035 + n * y0, B = e * rr + n * y1; FVector q[4] = { A - s * w0, A + s * w0, B + s * w1, B - s * w1 }; Rm.Quad(q[0], q[1], q[2], q[3], n); for (int32 K = 0; K < 4; ++K) { const FVector &u = q[K], &v = q[(K + 1) % 4]; Rm.Quad(u, v, v - n * th, u - n * th, (u + v) * .5 - (A + B) * .5); } };
	const double T2 = 2 * PI;
	switch (St)
	{
	case 0: for (int32 K = 0; K < 5; ++K) Spoke(T2 * K / 5, .030, .020, hy, hy - .005, .035, 0); break;
	case 1: for (int32 K = 0; K < 6; ++K) Spoke(T2 * K / 6, .020, .024, hy, hy, .04, 0); break;
	case 2: for (int32 K = 0; K < 12; ++K) { Spoke(T2 * K / 12, .006, .007, hy, hy, .02, .24); Spoke(T2 * K / 12, .006, .007, hy - .001, hy - .001, .02, -.24); } break;
	case 3: for (int32 K = 0; K < 8; ++K) Spoke(T2 * K / 8, .012, .024, hy, hy - .004, .03, 0); break;
	case 4: for (int32 K = 0; K < 4; ++K) Spoke(T2 * K / 4, .045, .032, hy, hy, .03, 0); break;
	default: for (int32 K = 0; K < 18; ++K) Spoke(T2 * K / 18, .005, .026, hy + .012, hy, .02, .35); break;
	}
	Rm.Cyl({ 0, hy - .05, 0 }, { 0, hy + .012, 0 }, .036, .030, 20); Rm.Col = FLinearColor(.10f, .10f, .11f, 0); Rm.Cyl({ 0, hy + .010, 0 }, { 0, hy + .015, 0 }, .021, .019, 18); for (int32 K = 0; K < 5; ++K) { const double a = T2 * (K + .5) / 5; const FVector P(cos(a) * .047, 0, sin(a) * .047); Rm.Col = Dim; Rm.Cyl(P + FVector(0, hy - .02, 0), P + FVector(0, hy + .010, 0), .0085, .0075, 6); }   // cap and nuts
	Rm.Col = Face * .8f; Rm.Col.A = 0; Rm.Cyl({ cos(.35) * (r - .012), lip - .002, sin(.35) * (r - .012) }, { cos(.35) * (r - .020), lip + .012, sin(.35) * (r - .020) }, .003, .0025, 6);   // valve
	{ const double Rd = rr * .82; Rm.Col = FLinearColor(.42f, .42f, .44f, 0); Rm.Cyl({ 0, -.022, 0 }, { 0, -.002, 0 }, Rd, Rd, 40); Rm.Col = FLinearColor(.16f, .16f, .17f, 0); Rm.Cyl({ 0, -.01, 0 }, { 0, .014, 0 }, Rd * .50, Rd * .44, 24); Rm.Col = FLinearColor(.03f, .03f, .03f, 0); for (int32 K = 0; K < 36; ++K) { const double a = T2 * K / 36, q = Rd * (.62 + .13 * (K % 3)); const FVector P(cos(a) * q, 0, sin(a) * q); Rm.Cyl(P + FVector(0, -.003, 0), P + FVector(0, -.0012, 0), .0042, .0042, 6); } }   // drilled brake disc
	Rm.Smooth(30); Ru.Smooth(50);
}

void BuildRimBlur(const FKit& K, FKit& O)
{
	constexpr int32 NR = 40, NA = 90; double Ro = 0; for (const FVector& P : K.V) Ro = FMath::Max(Ro, FMath::Sqrt(P.X * P.X + P.Z * P.Z)); Ro -= .0005;
	TArray<double> Y; Y.Init(-1e9, NR * NA); TArray<FLinearColor> Cl; Cl.Init(FLinearColor(0, 0, 0, 0), NR * NA); auto Rr = [&](int32 i) { return Ro * (i + .5) / NR; }; auto Sm = [&](int32 i, int32 j) { const double a = 2 * PI * j / NA; return FVector2D(cos(a), sin(a)) * Rr(i); };
	for (int32 t = 0; t + 2 < K.I.Num(); t += 3) // what is in front at every point of the rim
	{
		const int32 a = K.I[t], b = K.I[t + 1], c = K.I[t + 2]; const FVector2D A(K.V[a].X, K.V[a].Z), B(K.V[b].X, K.V[b].Z), D(K.V[c].X, K.V[c].Z); const double De = (B.Y - D.Y) * (A.X - D.X) + (D.X - B.X) * (A.Y - D.Y); if (FMath::Abs(De) < 1e-10) continue;
		const double x0 = FMath::Min3(A.X, B.X, D.X), x1 = FMath::Max3(A.X, B.X, D.X), y0 = FMath::Min3(A.Y, B.Y, D.Y), y1 = FMath::Max3(A.Y, B.Y, D.Y), rx = FMath::Max3(A.Size(), B.Size(), D.Size());
		for (int32 i = 0; i < NR && Rr(i) <= rx; ++i) for (int32 j = 0; j < NA; ++j)
		{
			const FVector2D P = Sm(i, j); if (P.X < x0 || P.X > x1 || P.Y < y0 || P.Y > y1) continue; const double u = ((B.Y - D.Y) * (P.X - D.X) + (D.X - B.X) * (P.Y - D.Y)) / De, v = ((D.Y - A.Y) * (P.X - D.X) + (A.X - D.X) * (P.Y - D.Y)) / De, w = 1 - u - v; if (u < 0 || v < 0 || w < 0) continue;
			const double h = u * K.V[a].Y + v * K.V[b].Y + w * K.V[c].Y; double& Yh = Y[i * NA + j]; if (h > Yh) { Yh = h; Cl[i * NA + j] = K.C[a]; }
		}
	}
	TArray<double> H; TArray<FLinearColor> C; double Last = 0; for (int32 i = 0; i < NR; ++i)
	{
		TArray<double> Q; for (int32 j = 0; j < NA; ++j) if (Y[i * NA + j] > -1) Q.Add(Y[i * NA + j]); Q.Sort(); if (Q.Num()) Last = Q[Q.Num() * 92 / 100]; H.Add(Last);
		FLinearColor S(0, 0, 0, 0); for (int32 j = 0; j < NA; ++j) if (Y[i * NA + j] > -1) S += Cl[i * NA + j] * float(FMath::Clamp(1 - (Last - Y[i * NA + j]) * 16, .06, 1.)); S = S * (1.f / NA); S.A = 0; C.Add(S); // things deep behind the spokes sit in shade
	}
	TArray<FVector2D> Pr; Pr.Add({ Ro, H[NR - 1] + .003 }); for (int32 i = NR - 1; i >= 0; --i) { const double h = i > 0 && i < NR - 3 ? FMath::Max(H[i], (H[i - 1] + H[i] + H[i + 1]) / 3) : H[i]; Pr.Add({ Rr(i), h + .003 }); } Pr.Add({ .0002, H[0] + .003 });
	O.Lathe(Pr, 48); for (int32 v = 0; v < O.V.Num(); ++v) { const double q = FMath::Clamp(FMath::Sqrt(O.V[v].X * O.V[v].X + O.V[v].Z * O.V[v].Z) / Ro * NR - .5, 0., NR - 1.001); const int32 i = int32(q); O.C[v] = FMath::Lerp(C[i], C[i + 1], float(q - i)); } O.Smooth(50);
}

void BuildCaliper(double R, double Wmm, bool bRear, FKit& K)
{
	// Sits still while the wheel turns: clamps the disc on its trailing side
	const double rr = R - (.044 + Wmm * .00012) - .024, Rd = rr * .82, a0 = bRear ? .1 : PI - .1, Sp = bRear ? .34 : .46; const int32 N = 8; K.Col = FLinearColor(1, 1, 1, 0);
	for (int32 i = 0; i < N; ++i) { const double a = a0 + Sp * (2. * i / N - 1), b = a0 + Sp * (2. * (i + 1) / N - 1); auto P = [&](double t, double q, double y) { return FVector(cos(t) * q, y, sin(t) * q); }; const double ri = Rd * .64, ro = FMath::Min(Rd * 1.07, rr - .002), y0 = -.045, y1 = .020; const FVector m(cos((a + b) / 2), 0, sin((a + b) / 2)); K.Quad(P(a, ri, y1), P(b, ri, y1), P(b, ro, y1 - .006), P(a, ro, y1 - .006), FVector(0, 1, 0)); K.Quad(P(a, ro, y1 - .006), P(b, ro, y1 - .006), P(b, ro, y0), P(a, ro, y0), m); K.Quad(P(a, ri, y1), P(b, ri, y1), P(b, ri, .002), P(a, ri, .002), -m); if (i == 0 || i == N - 1) { const double t = i ? b : a; K.Quad(P(t, ri, .002), P(t, ro, .002), P(t, ro, y1 - .006), P(t, ri, y1), FVector(-sin(t), 0, cos(t)) * (i ? 1. : -1.)); } }
	K.Smooth(30); for (int32 i = -1; i < 2; i += 2) { const double t = a0 + Sp * .5 * i; const FVector P(cos(t) * Rd * .86, 0, sin(t) * Rd * .86); K.Col = FLinearColor(.7f, .7f, .7f, 0); K.Cyl(P + FVector(0, .012, 0), P + FVector(0, .022, 0), .015, .013, 14); }
}
