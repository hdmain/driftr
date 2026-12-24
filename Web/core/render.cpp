// Decides what has to be drawn for every view of a frame and writes it down as plain arrays. JavaScript only walks through them.
#include "ue.h"
#include "js.h"
#include "render.h"
extern std::vector<UPrimitiveComponent*> GPrims; extern std::vector<UPointLightComponent*> GLights; extern std::vector<USceneCaptureComponent2D*> GCaptures; extern GpuMat GMats[];
float GF[256]; int32 GI[64]; float GLightTex[256 * 16]; uint8 GGrid[64 * 64 * 16]; static std::vector<Draw> Draws; static std::vector<float> Inst; static FVector Eye;
struct Frustum { FVector n[6]; double d[6]; int32 k = 0; void Add(const FVector& N, double D) { n[k] = N; d[k++] = D; } bool In(const FVector& c, double r) const { for (int32 i = 0; i < k; ++i) if ((n[i] | c) + d[i] < -r) return false; return true; } }; // relative to the eye
static double GDetail = 1; // under 1: coarser shapes from nearer by, for weak graphics cards
struct View { Frustum F; FVector P, X, Y, Z; double Tan = 1, Far = 1e9, MinR = 0; bool bShadow = false; const USceneCaptureComponent2D* Cap = nullptr; };
static int32 PutXf(const FTransform& T) { const int32 at = int32(Inst.size() / 20); const FVector x = T.R.GetAxisX() * T.S.X, y = T.R.GetAxisY() * T.S.Y, z = T.R.GetAxisZ() * T.S.Z, t = T.T - Eye; const float f[20] = { float(x.X), float(y.X), float(z.X), float(t.X), float(x.Y), float(y.Y), float(z.Y), float(t.Y), float(x.Z), float(y.Z), float(z.Z), float(t.Z), 0, 0, 0, 0, .5f, 0, 0, 0 }; Inst.insert(Inst.end(), f, f + 20); return at; }
static const UMaterialInterface* Plain() { static UObject* m = [] { extern UObject* ShimLoad(const TCHAR*); return ShimLoad(TEXT("/Game/Gen/M_Surface.M_Surface")); }(); return static_cast<UMaterialInterface*>(m); }
static void Collect(const View& V, bool bWantOpaque, bool bWantTrans, bool bWantSky)
{
	const size_t First = Draws.size();
	for (UPrimitiveComponent* p : GPrims)
	{
		if (!p->bVisible || p->bHidden || (p->Owner && p->Owner->bHidden)) continue; if (V.bShadow && !p->bCastShadow) continue; if (V.Cap) { bool h = false; for (auto& w : V.Cap->HiddenComponents) h |= w.Get() == p; for (AActor* a : V.Cap->HiddenActors) h |= a == p->Owner; if (h) continue; }
		auto Want = [&](const GpuMat& m) { const MatDef& d = GMatDefs[m.shader]; return V.bShadow ? d.kind == 0 && !d.noshadow : d.kind == 0 ? bWantOpaque : d.kind == 1 ? bWantTrans : bWantSky; };
		auto Put = [&](const GpuSection& S, const UMaterialInterface* M, const FTransform& T, int32& At, double Scale) { if (!S.mesh) return; if (!M) M = Plain(); const GpuMat& m = M->G(); if (!Want(m)) return; for (const GpuChunk& c : S.chunks) { const FVector w = T.TransformPosition(c.c) - Eye; const double r = c.r * Scale; if (GMatDefs[m.shader].kind != 2 && (!V.F.In(w, r) || r < V.MinR)) continue; if (At < 0) At = PutXf(T); const double z = (w - V.P).Size() - r; Draws.push_back({ S.mesh, c.first, c.count, M->Id, At, 1, (T.GetDeterminant() < 0 ? 1 : 0) | (GMatDefs[m.shader].two ? 2 : 0), m.shader, float(z), p->Prio }); } };
		if (auto* P = dynamic_cast<UProceduralMeshComponent*>(p)) { if (!P->Secs.Num()) continue; const FTransform& T = P->GetComponentTransform(); int32 At = -1; const double Sc = T.S.GetAbsMax(); for (int32 i = 0; i < P->Secs.Num(); ++i) if (auto* S = P->Secs[i]; S && S->bVis) Put(S->S, P->GetMaterial(i), T, At, Sc); }
		else if (auto* I = dynamic_cast<UInstancedStaticMeshComponent*>(p))
		{
			const UStaticMesh* M = I->Mesh; if (!M || !I->In.Num() || !M->Lods.Num()) continue; bool any = false; for (int32 s = 0; s < FMath::Max(1, M->Mats.Num()); ++s) { const UMaterialInterface* m = I->GetMaterial(s); any |= Want((m ? m : Plain())->G()); } if (!any) continue;
			static std::vector<int32> L[2]; L[0].clear(); L[1].clear(); const double Cull = I->CullDist > 0 ? FMath::Min(double(I->CullDist), V.Far) : V.Far; const int32 nl = M->Lods.Num(); double Near = 1e18;
			for (int32 k = 0; k < I->In.Num(); ++k) { const FInst& q = I->In[k]; if (q.r < .2) continue; const FVector w = FVector(q.x, q.y, q.z) - Eye; const double d = (w - V.P).Size(); if (d - q.r > Cull || !V.F.In(w, q.r) || q.r < V.MinR) continue; if (I->CullDist > 0 && d > Cull * (.80 + .20 * q.rnd)) continue; Near = FMath::Min(Near, d); L[nl > 1 && (d > M->LodDist * GDetail || V.bShadow) ? 1 : 0].push_back(k); }
			if (I->GetMaterial(0) && I->GetMaterial(0)->G().shader == SH_Smoke) std::sort(L[0].begin(), L[0].end(), [&](int32 a, int32 b) { auto z = [&](int32 k) { const FInst& q = I->In[k]; return (FVector(q.x, q.y, q.z) - Eye).SizeSquared(); }; return z(a) > z(b); });
			for (int32 l = 0; l < 2; ++l) { if (L[l].empty()) continue; const int32 At = int32(Inst.size() / 20); for (int32 k : L[l]) { const FInst& q = I->In[k]; float f[20]; std::memcpy(f, q.m, 48); f[3] = float(q.m[3] - Eye.X); f[7] = float(q.m[7] - Eye.Y); f[11] = float(q.m[11] - Eye.Z); std::memcpy(f + 12, q.c, 16); f[16] = q.rnd; f[17] = f[18] = f[19] = 0; Inst.insert(Inst.end(), f, f + 20); } for (const auto& Pt : M->Lods[FMath::Min(l, nl - 1)].P) { const UMaterialInterface* m = I->GetMaterial(Pt.Mat); if (!m) m = Plain(); if (!Want(m->G())) continue; for (const GpuChunk& c : Pt.S.chunks) Draws.push_back({ Pt.S.mesh, c.first, c.count, m->Id, At, int32(L[l].size()), GMatDefs[m->G().shader].two ? 2 : 0, m->G().shader, float(Near), p->Prio }); } }
		}
		else if (auto* S = dynamic_cast<UStaticMeshComponent*>(p))
		{
			const UStaticMesh* M = S->Mesh; if (!M || !M->Lods.Num()) continue; const FTransform& T = S->GetComponentTransform(); const FVector w = T.TransformPosition(M->C) - Eye; const double Sc = T.S.GetAbsMax(), r = M->R * Sc + M->Extra.X, d = (w - V.P).Size(); if (!V.F.In(w, r) || d - r > V.Far) continue; const double Ss = M->R * Sc / FMath::Max(1., d) / V.Tan * GDetail; int32 l = 0; for (int32 k = 1; k < M->Lods.Num(); ++k) if (Ss < M->Lods[k].Size) l = k; if (V.bShadow) l = FMath::Min(l + 1, M->Lods.Num() - 1); int32 At = -1;
			for (const auto& Pt : M->Lods[l].P) { if (M->Extra.X > 0) { const UMaterialInterface* m = S->GetMaterial(Pt.Mat); if (m && Want(m->G())) { if (At < 0) At = PutXf(T); Draws.push_back({ Pt.S.mesh, 0, Pt.S.chunks[0].count, m->Id, At, 1, 2, m->G().shader, 0, p->Prio }); } } else Put(Pt.S, S->GetMaterial(Pt.Mat), T, At, Sc); }
		}
	}
	if (bWantTrans) std::sort(Draws.begin() + First, Draws.end(), [](const Draw& a, const Draw& b) { return a.prio != b.prio ? a.prio < b.prio : a.z > b.z; }); else std::sort(Draws.begin() + First, Draws.end(), [](const Draw& a, const Draw& b) { return a.shader != b.shader ? a.shader < b.shader : a.mat != b.mat ? a.mat < b.mat : a.z < b.z; });
}
static void Matrix(float* o, const FVector& X, const FVector& Y, const FVector& Z, const FVector& P, double Tx, double Ty, double N, double F) // X right, Y up, Z ahead
{
	const double a = (F + N) / (F - N), b = -2 * F * N / (F - N); const FVector x = X / Tx, y = Y / Ty; const double d[3] = { -(x | P), -(y | P), -(Z | P) }; const double m[16] = { x.X, y.X, Z.X * a, Z.X, x.Y, y.Y, Z.Y * a, Z.Y, x.Z, y.Z, Z.Z * a, Z.Z, d[0], d[1], d[2] * a + b, d[2] }; for (int32 i = 0; i < 16; ++i) o[i] = float(m[i]);
}
static View Persp(const FVector& P, const FVector& X, const FVector& Y, const FVector& Z, double Tx, double Ty, double Far) { View V; V.P = P; V.X = X; V.Y = Y; V.Z = Z; V.Tan = Ty; V.Far = Far; auto pl = [&](FVector n) { n = n.GetSafeNormal(); V.F.Add(n, -(n | P)); }; pl(Z); pl(Z * Tx + X); pl(Z * Tx - X); pl(Z * Ty + Y); pl(Z * Ty - Y); return V; }
template<class T> static T* FindComp() { for (AActor* A : GWorld->Actors) for (auto* c : A->Own) if (T* t = dynamic_cast<T*>(c)) return t; return nullptr; }
static void PutC(int32 i, const FLinearColor& c, float a) { GF[i] = c.R; GF[i + 1] = c.G; GF[i + 2] = c.B; GF[i + 3] = a; } static void PutV(int32 i, const FVector& v, double a) { GF[i] = float(v.X); GF[i + 1] = float(v.Y); GF[i + 2] = float(v.Z); GF[i + 3] = float(a); }

static void Lights()
{
	struct L { UPointLightComponent* p; FVector w; double d; float i; }; static std::vector<L> v; v.clear(); for (auto* p : GLights) { if (!p->bVisible || p->Intensity <= .003f || (p->Owner && p->Owner->bHidden)) continue; const FVector w = p->GetComponentLocation() - Eye; const double d = w.Size(); float i = p->Intensity; if (p->MaxDrawDistance > 0) { const double Mx = 25000; if (d > Mx) continue; i *= float(FMath::Clamp((Mx - d) / 5000, 0., 1.)); } v.push_back({ p, w, d, i }); }
	std::sort(v.begin(), v.end(), [](const L& a, const L& b) { return a.d < b.d; }); if (v.size() > 250) v.resize(250); std::memset(GGrid, 255, sizeof GGrid); const double Cs = 900, O = -32 * Cs; static float Pw[64 * 64][16];
	const double Ox = std::floor(Eye.X / Cs) * Cs - Eye.X + O, Oy = std::floor(Eye.Y / Cs) * Cs - Eye.Y + O; GF[140] = float(Ox); GF[141] = float(Oy); GF[142] = float(1 / Cs); GI[30] = int32(v.size());
	for (size_t k = 0; k < v.size(); ++k)
	{
		const L& l = v[k]; const double R = l.p->Radius; float* f = GLightTex + k * 16; f[0] = float(l.w.X); f[1] = float(l.w.Y); f[2] = float(l.w.Z); f[3] = float(1 / R); f[4] = l.p->Color.R * l.i; f[5] = l.p->Color.G * l.i; f[6] = l.p->Color.B * l.i; f[7] = l.p->Spec; FVector D(0, 0, 0); f[11] = -2; f[12] = 1; f[13] = f[14] = f[15] = 0;
		if (auto* s = dynamic_cast<USpotLightComponent*>(l.p)) { D = s->GetForwardVector(); const double co = std::cos(s->Outer * PI / 180), ci = std::cos(FMath::Min(double(s->Inner), s->Outer - .5) * PI / 180); f[11] = float(co); f[12] = float(1 / (ci - co)); } f[8] = float(D.X); f[9] = float(D.Y); f[10] = float(D.Z);
		const int32 x0 = FMath::Max(0, int32(std::floor((l.w.X - R - Ox) / Cs))), x1 = FMath::Min(63, int32(std::floor((l.w.X + R - Ox) / Cs))), y0 = FMath::Max(0, int32(std::floor((l.w.Y - R - Oy) / Cs))), y1 = FMath::Min(63, int32(std::floor((l.w.Y + R - Oy) / Cs))); const float Lu = f[4] + f[5] + f[6];
		for (int32 y = y0; y <= y1; ++y) for (int32 x = x0; x <= x1; ++x)
		{
			const double cx = Ox + (x + .5) * Cs, cy = Oy + (y + .5) * Cs, dx = FMath::Max(0., std::fabs(l.w.X - cx) - Cs / 2), dy = FMath::Max(0., std::fabs(l.w.Y - cy) - Cs / 2), d2 = dx * dx + dy * dy; if (d2 > R * R) continue; if (f[11] > .3f && D.Z > -.8) { const FVector c = FVector(cx, cy, l.w.Z) - l.w; const double q = c.Size(); if (q > Cs * 1.2 && (c.GetSafeNormal() | D) < std::cos(FMath::Min(PI, std::acos(double(f[11])) + Cs * .75 / q))) continue; }
			const float w = float(Lu / (d2 + 40000)); uint8* g = GGrid + (y * 64 + x) * 16; float* pw = Pw[y * 64 + x]; int32 s = 0; while (s < 16 && g[s] != 255) ++s; if (s == 16) { s = 0; for (int32 e = 1; e < 16; ++e) if (pw[e] < pw[s]) s = e; if (pw[s] >= w) continue; } g[s] = uint8(k); pw[s] = w;
		}
	}
}
void RenderFrame(double W, double H, int32 NumCsm, int32 CsmRes)
{
	GDetail = NumCsm < 3 ? .45 : 1; Draws.clear(); Inst.clear(); std::memset(GI, 0, sizeof GI); if (!GWorld || !GWorld->PC || !GWorld->PC->Pawn) return; APlayerCameraManager& C = GWorld->PC->Cm; Eye = C.P; const FVector Z = C.Q.GetAxisX(), X = C.Q.GetAxisY(), Y = C.Q.GetAxisZ(); const double Ty = std::tan(C.Fov * PI / 360) / (16 / 9.), Tx = Ty * W / H, Near = 7, Far = 1600000; Matrix(GF, X, Y, Z, FVector(0), Tx, Ty, Near, Far);
	Lights(); const View Main = Persp(FVector(0), X, Y, Z, Tx, Ty, Far); auto List = [&](int32 k, const View& V, bool o, bool t, bool s) { GI[k] = int32(Draws.size()); Collect(V, o, t, s); GI[k + 1] = int32(Draws.size()) - GI[k]; }; List(0, Main, true, false, false); List(2, Main, false, false, true); List(4, Main, false, true, false);
	auto* Sun = FindComp<UDirectionalLightComponent>(); auto* Fog = FindComp<UExponentialHeightFogComponent>(); auto* Sky = FindComp<USkyLightComponent>(); auto* PP = FindComp<UPostProcessComponent>(); const FVector S = Sun ? -Sun->GetForwardVector() : FVector(0, 0, 1); PutV(80, S, Sun ? Sun->Intensity : 0); if (Sun) PutC(84, Sun->Color, 0);
	if (PP) { GF[87] = PP->Settings.AutoExposureBias; GF[104] = PP->Settings.BloomIntensity; GF[105] = PP->Settings.BloomThreshold; GF[106] = PP->Settings.VignetteIntensity; GF[107] = float(PP->Settings.ColorSaturation.X); GF[108] = float(PP->Settings.ColorContrast.X); }
	if (Fog) { PutC(88, Fog->In, Fog->Density); PutC(92, Fog->Dir, Fog->DirExp); GF[96] = Fog->Falloff; GF[97] = float(Fog->GetComponentLocation().Z - Eye.Z); GF[98] = Fog->StartDist; GF[99] = Fog->MaxOp; GF[143] = Fog->Cutoff; } if (Sky) PutC(100, Sky->Lower, Sky->Intensity);
	GF[109] = float(GWorld->Time); GF[110] = GSnow; PutV(112, Eye, Near); PutV(116, Z, Tx); PutV(120, X, Ty); PutV(124, Y, Far);
	// The sun's shadow in steps, fine near the camera and coarse further off
	GI[31] = NumCsm; const double Rng = Sun ? Sun->DynamicShadowDistanceMovableLight : 16000, Ex = 2.6; double Sum = 0, At = 0; for (int32 i = 0; i < NumCsm; ++i) Sum += std::pow(Ex, i); double N0 = Near; const FMatrix Lm = FRotationMatrix::MakeFromX(S); const FVector Lz = -Lm.A[0], Lx = Lm.A[1], Ly = Lm.A[2];
	for (int32 i = 0; i < NumCsm; ++i)
	{
		At += std::pow(Ex, i); const double F0 = Rng * At / Sum, a = Tx * Tx + Ty * Ty; double cz = FMath::Min((F0 + N0) / 2 * (1 + a), F0); const double R0 = std::sqrt(a * F0 * F0 + (F0 - cz) * (F0 - cz)), R = std::ceil(R0 / 50) * 50; FVector c = Z * cz; const double Tl = 2 * R / CsmRes; { const FVector w = c + Eye; const double u = w | Lx, v = w | Ly; c += Lx * (std::floor(u / Tl) * Tl - u) + Ly * (std::floor(v / Tl) * Tl - v); } // whole texels only, or edges crawl
		const double Back = 45000, Deep = R + 20000; float* o = GF + 16 + i * 16; const double sz = 2 / (Back + Deep), oz = -((Lz | c) - Back) * sz - 1; const FVector sx = Lx / R, sy = Ly / R; const double m[16] = { sx.X, sy.X, Lz.X * sz, 0, sx.Y, sy.Y, Lz.Y * sz, 0, sx.Z, sy.Z, Lz.Z * sz, 0, -(sx | c), -(sy | c), oz, 1 }; for (int32 k = 0; k < 16; ++k) o[k] = float(m[k]);
		View V; V.bShadow = true; V.P = FVector(0); V.Tan = Ty; V.MinR = Tl * 1.2; V.Far = 1e9; V.F.Add(Lx, R - (Lx | c)); V.F.Add(-Lx, R + (Lx | c)); V.F.Add(Ly, R - (Ly | c)); V.F.Add(-Ly, R + (Ly | c)); V.F.Add(-Lz, (Lz | c) + Deep); GF[128 + i] = float(F0); GF[132 + i] = float(Tl); if (GF[83] > 0) List(6 + i * 2, V, true, false, false); N0 = F0;
	}
	// One mirror picture at a time
	GI[32] = 0; if (GCaptures.size()) { auto* R = GCaptures.back(); if (ShimAlive(R) && R->TextureTarget && R->TextureTarget->Id) { const FTransform& T = R->GetComponentTransform(); const FVector P = T.T - Eye, z = T.R.GetAxisX(), x = T.R.GetAxisY(), y = T.R.GetAxisZ(); const double tx = std::tan(R->FOVAngle * PI / 360), ty = tx * R->TextureTarget->H / R->TextureTarget->W; Matrix(GF + 64, x, y, z, P, tx, ty, 10, Far); View V = Persp(P, x, y, z, tx, ty, R->MaxViewDistanceOverride > 0 ? R->MaxViewDistanceOverride : Far); V.Cap = R; V.MinR = 6; List(14, V, true, false, false); List(16, V, false, false, true); GI[32] = R->TextureTarget->Id; GI[33] = R->TextureTarget->W; GI[34] = R->TextureTarget->H; PutV(136, P, 1); } GCaptures.clear(); }
	GI[43] = int32(Inst.size() / 20); Inst.resize((Inst.size() / 10240 + 1) * 10240); // whole rows of the data picture
	GI[40] = int32(reinterpret_cast<uintptr_t>(Draws.data())); GI[41] = int32(Draws.size()); GI[42] = int32(reinterpret_cast<uintptr_t>(Inst.data())); GI[44] = int32(reinterpret_cast<uintptr_t>(GMats)); GI[45] = sizeof(GpuMat); GI[46] = int32(reinterpret_cast<uintptr_t>(GLightTex)); GI[47] = int32(reinterpret_cast<uintptr_t>(GGrid)); GI[48] = sizeof(Draw);
}
bool APlayerController::ProjectWorldLocationToScreen(const FVector& W, FVector2D& S, bool) const { const FVector d = W - Cm.P; const double z = d | Cm.Q.GetAxisX(); if (z < 1) return false; const double Ty = std::tan(Cm.Fov * PI / 360) / (16 / 9.), Tx = Ty * GScreenW / GScreenH; S = FVector2D((.5 + (d | Cm.Q.GetAxisY()) / z / Tx / 2) * GScreenW, (.5 - (d | Cm.Q.GetAxisZ()) / z / Ty / 2) * GScreenH); return true; }
