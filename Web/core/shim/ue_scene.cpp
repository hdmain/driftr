#include "ue.h"
#include "../js.h"
#include "gen/mats.inl"
#include <cstdarg>
#include <cstdio>
#include <unordered_set>
const FVector FVector::ZeroVector(0, 0, 0), FVector::UpVector(0, 0, 1), FVector::ForwardVector(1, 0, 0), FVector::RightVector(0, 1, 0), FVector::OneVector(1, 1, 1); const FVector2D FVector2D::ZeroVector; const FQuat FQuat::Identity; const FRotator FRotator::ZeroRotator; const FTransform FTransform::Identity; const FLinearColor FLinearColor::White(1, 1, 1), FLinearColor::Black(0, 0, 0), FLinearColor::Transparent(0, 0, 0, 0);
#define X(n) const FKey EKeys::n(SK_##n);
SHIM_KEYS(X)
#undef X
uint64 GFrameCounter = 0; UWorld* GWorld = nullptr; ShimInput GInput; static ShimEngine TheEngine; ShimEngine* GEngine = &TheEngine; float GSnow = 0; double GDelta = 0;

// ---------------------------------------------------------------- Text
static std::wstring Format(const TCHAR* f, va_list a)
{
	std::wstring o; for (; *f; ++f)
	{
		if (*f != '%') { o += *f; continue; } if (f[1] == '%') { o += '%'; ++f; continue; } char s[32]; int n = 0; s[n++] = '%'; ++f; int l = 0; while (*f && !((*f >= 'a' && *f <= 'z' && *f != 'l' && *f != 'h') || (*f >= 'A' && *f <= 'Z'))) { if (*f == 'l') ++l; if (*f != 'l' && *f != 'h' && n < 20) s[n++] = char(*f); ++f; } char b[400]; b[0] = 0;
		switch (*f) { case 's': { const TCHAR* w = va_arg(a, const TCHAR*); o += w ? w : L"(null)"; continue; } case 'c': o += wchar_t(va_arg(a, int)); continue; case 'd': case 'i': case 'u': case 'x': case 'X': s[n++] = 'l'; s[n++] = 'l'; s[n++] = char(*f); s[n] = 0; if (l > 1) snprintf(b, sizeof b, s, va_arg(a, long long)); else if (*f == 'd' || *f == 'i') snprintf(b, sizeof b, s, (long long)va_arg(a, int)); else snprintf(b, sizeof b, s, (long long)va_arg(a, unsigned)); break; default: s[n++] = char(*f); s[n] = 0; snprintf(b, sizeof b, s, va_arg(a, double)); }
		for (char* q = b; *q; ++q) o += wchar_t(*q);
	}
	return o;
}
FString FString::Printf(const TCHAR* f, ...) { va_list a; va_start(a, f); FString s(Format(f, a)); va_end(a); return s; }
void WebLog(const TCHAR* f, ...) { va_list a; va_start(a, f); const std::wstring s = Format(f, a); va_end(a); js_log(s.c_str(), int(s.size())); }
FName::FName(const TCHAR* p) { static std::unordered_map<std::wstring, int32> m; static const TCHAR* lp[512]; static int32 li[512]; (void)lp; (void)li; if (!p || !*p) return; auto& i = m[p]; if (!i) i = int32(m.size()); id = i; }
FKey::FKey(const TCHAR* n) { static const TCHAR* N[] = { L"",
#define X(n) L ## #n,
SHIM_KEYS(X)
#undef X
	}; for (int32 i = 1; i < SK_Count; ++i) if (!wcscmp(N[i], n)) id = i; }
const TCHAR* FCommandLine::Get() { static const std::wstring s = [] { wchar_t b[2048]; const int n = js_args(b, 2048); return std::wstring(b, n > 0 ? n : 0); }(); return s.c_str(); } // "-dplace=3 -dtele": tests only
bool FParse::Param(const TCHAR* L, const TCHAR* N) { const std::wstring s = std::wstring(L) + L" "; return s.find(L"-" + std::wstring(N) + L" ") != std::wstring::npos; }
bool FParse::Value(const TCHAR* L, const TCHAR* N, FString& o, bool) { const std::wstring s = L; const size_t i = s.find(L"-" + std::wstring(N)); if (i == std::wstring::npos) return false; const size_t a = i + 1 + wcslen(N), e = s.find(L" -", a); o = FString(s.substr(a, e == std::wstring::npos ? e : e - a)); return true; }
double FPlatformTime::Seconds() { return js_now(); } double FApp::GetDeltaTime() { return GDelta; }

// ---------------------------------------------------------------- Objects
static std::unordered_set<const UObject*> Live; UObject::UObject() { Live.insert(this); } UObject::~UObject() { Live.erase(this); } bool ShimAlive(const UObject* o) { return Live.count(o) > 0; } UWorld* UObject::GetWorld() const { return GWorld; }
void ShimConstruct(UObject* O, UObject* Outer) { O->Outer = Outer; if (Outer && !Outer->bLevel) O->bLevel = false; if (auto* C = dynamic_cast<UActorComponent*>(O)) if (auto* A = dynamic_cast<AActor*>(Outer)) { C->Owner = A; A->Own.Add(C); } }
UActorComponent::~UActorComponent() { if (Owner) Owner->Own.Remove(this); } void UActorComponent::DestroyComponent(bool) { delete this; }
AActor::~AActor() { TArray<UActorComponent*> l = Own; Own.Reset(); for (auto* c : l) { c->Owner = nullptr; delete c; } }
bool AActor::Destroy() { bDying = true; bHidden = true; return true; }
static TArray<AActor*> Starting; void UWorld::Begin(AActor* A) { A->bBegun = true; A->BeginPlay(); }
void UWorld::Tick(float Dt)
{
	Time += Dt; TArray<AActor*> L = Actors; std::stable_sort(L.begin(), L.end(), [](AActor* a, AActor* b) { return a->PrimaryActorTick.TickGroup < b->PrimaryActorTick.TickGroup; });
	std::function<void(AActor*)> Go = [&](AActor* A) { if (A->Ticked == GFrameCounter || A->bDying || !A->bTick || !A->PrimaryActorTick.bCanEverTick) return; A->Ticked = GFrameCounter; for (AActor* b : A->Before) if (ShimAlive(b)) Go(b); A->Tick(Dt); };
	for (AActor* A : L) { if (GWorld != this) return; Go(A); } for (int32 i = Actors.Num() - 1; i >= 0; --i) if (Actors[i]->bDying) { AActor* A = Actors[i]; Actors.RemoveAt(i); for (AActor* b : Actors) b->Before.Remove(A); delete A; }
}
FTSTicker& FTSTicker::GetCoreTicker() { static FTSTicker t; return t; }
UObject* ShimLoad(const TCHAR* Path)
{
	static std::unordered_map<std::wstring, UObject*> M; std::wstring n = Path; n = n.substr(n.rfind('.') + 1); auto i = M.find(n); if (i != M.end()) return i->second; UObject* O = nullptr;
	if (n == L"Cube") { UStaticMesh* S = new UStaticMesh(); S->Lods.SetNum(1); S->Lods[0].P.SetNum(1); auto& P = S->Lods[0].P[0]; P.Mat = 0; TArray<FVector> V, N; TArray<int32> I; TArray<FVector2D> U; TArray<FLinearColor> C; for (int32 a = 0; a < 3; ++a) for (int32 s = -1; s < 2; s += 2) { FVector n0, u, v; n0[a] = s; u[(a + 1) % 3] = 1; v[(a + 2) % 3] = s; const int32 b = V.Num(); for (int32 k = 0; k < 4; ++k) { const double x = k == 1 || k == 2 ? 1 : -1, y = k > 1 ? 1 : -1; V.Add((n0 + u * x + v * y) * 50); N.Add(n0); U.Add({ (x + 1) / 2, (y + 1) / 2 }); C.Add(FLinearColor::White); } I.Append({ b, b + 2, b + 1, b, b + 3, b + 2 }); } ShimUpload(P.S, V, I, N, U, {}, C, false, false, false); S->R = 87; S->Mats.Add(nullptr); O = S; }
	else if (n.rfind(L"M_", 0) == 0) { const std::wstring q = n.substr(2); for (int32 k = 0; k < NumShaders; ++k) if (q == GMatDefs[k].name) { auto* m = new UMaterialInterface(); GpuMat& g = m->G(); g.shader = k; if (k == SH_Sign || k == SH_Mirror) g.tex = js_texture(L"T_SignsH", 8); if (k == SH_Wolf) g.tex = js_texture(L"T_Wolf", 6); for (int32 p = 0; p < GMatDefs[k].num; ++p) for (int32 c = 0; c < GMatDefs[k].p[p].n; ++c) g.p[GMatDefs[k].p[p].at + c] = GMatDefs[k].p[p].def[c]; O = m; } if (!O) WebLog(L"no material %s", n.c_str()); }
	else if (n.rfind(L"T_", 0) == 0) { auto* t = new UTexture2D(); t->Name = FString(n); t->Id = js_texture(n.c_str(), int(n.size())); t->W = 1024; t->H = 576; O = t; } else if (n.rfind(L"S_", 0) == 0) { auto* w = new USoundWave(); w->Id = n == L"S_NightRun" ? 2 : 1; O = w; } else if (n == L"MPC_World") O = new UMaterialParameterCollection();
	if (O) O->bLevel = false; return M[n] = O;
}
void ShimEndLevel() { for (bool any = true; any;) { any = false; for (const UObject* o : Live) if (o->bLevel) { delete o; any = true; break; } } } // the order takes care of itself: actors take their components along
UTextureRenderTarget2D::~UTextureRenderTarget2D() { if (Id) js_targetFree(Id); }

// ---------------------------------------------------------------- Materials
static std::vector<int32> FreeMat; GpuMat GMats[8192]; static int32 NumMats = 0;
UMaterialInterface::UMaterialInterface() { if (!FreeMat.empty()) { Id = FreeMat.back(); FreeMat.pop_back(); } else Id = NumMats < 8191 ? NumMats++ : 8191; GMats[Id] = GpuMat(); GMats[Id].used = 1; } UMaterialInterface::~UMaterialInterface() { GMats[Id].used = 0; FreeMat.push_back(Id); } GpuMat& UMaterialInterface::G() const { return GMats[Id]; }
UMaterialInstanceDynamic* UMaterialInstanceDynamic::Create(UMaterialInterface* P, UObject* Outer) { auto* M = NewObject<UMaterialInstanceDynamic>(Outer); if (P) { M->G() = P->G(); } return M; }
static const MatParam* FindParam(int32 Sh, FName N) { static std::unordered_map<uint64, const MatParam*> m; const uint64 k = uint64(Sh) << 32 | uint32(N.id); auto i = m.find(k); if (i != m.end()) return i->second; for (int32 p = 0; p < GMatDefs[Sh].num; ++p) m[uint64(Sh) << 32 | uint32(FName(GMatDefs[Sh].p[p].name).id)] = &GMatDefs[Sh].p[p]; i = m.find(k); return i != m.end() ? i->second : (m[k] = nullptr); }
void UMaterialInstanceDynamic::SetScalarParameterValue(FName N, float V) { GpuMat& g = G(); if (const MatParam* p = FindParam(g.shader, N)) g.p[p->at] = V; } void UMaterialInstanceDynamic::SetVectorParameterValue(FName N, const FLinearColor& V) { GpuMat& g = G(); if (const MatParam* p = FindParam(g.shader, N)) if (p->n == 4) std::memcpy(g.p + p->at, &V.R, 16); }
bool UMaterialInstanceDynamic::GetVectorParameterValue(const FMaterialParameterInfo& I, FLinearColor& O) const { const GpuMat& g = G(); if (const MatParam* p = FindParam(g.shader, I.Name)) { std::memcpy(&O.R, g.p + p->at, 16); return true; } return false; }
void UMaterialInstanceDynamic::SetTextureParameterValue(FName N, UTexture* T) { if (!T) return; if (auto* R = dynamic_cast<UTextureRenderTarget2D*>(T)) if (!R->Id) R->Id = js_target(R->W, R->H); static const FName Tex(L"Tex"); if (N == Tex) G().tex = T->Id; }

// ---------------------------------------------------------------- Meshes
struct Vert { float p[3]; int8 n[4]; uint8 c[4]; float u[2], w[2]; }; static_assert(sizeof(Vert) == 36); static int32 NextMesh = 1;
static Vert Corner(int32 i, const TArray<FVector>& V, const TArray<FVector>& N, const TArray<FVector2D>& U0, const TArray<FVector2D>& U1, const TArray<FLinearColor>& C, bool bSrgb)
{
	Vert v; const FVector& P = V[i]; v.p[0] = float(P.X); v.p[1] = float(P.Y); v.p[2] = float(P.Z); v.n[0] = v.n[1] = v.n[2] = v.n[3] = 0; if (i < N.Num()) { const FVector& q = N[i]; v.n[0] = int8(std::lround(q.X * 127)); v.n[1] = int8(std::lround(q.Y * 127)); v.n[2] = int8(std::lround(q.Z * 127)); } const FColor c = i < C.Num() ? C[i].ToFColor(bSrgb) : FColor(255, 255, 255); v.c[0] = c.R; v.c[1] = c.G; v.c[2] = c.B; v.c[3] = c.A; const FVector2D a = i < U0.Num() ? U0[i] : FVector2D(), b = i < U1.Num() ? U1[i] : FVector2D(); v.u[0] = float(a.X); v.u[1] = float(a.Y); v.w[0] = float(b.X); v.w[1] = float(b.Y); return v;
}
static void Fill(std::vector<Vert>& o, const TArray<FVector>& V, const TArray<FVector>& N, const TArray<FVector2D>& U0, const TArray<FVector2D>& U1, const TArray<FLinearColor>& C, bool bSrgb) { const int32 n = V.Num(); o.resize(n); for (int32 i = 0; i < n; ++i) o[i] = Corner(i, V, N, U0, U1, C, bSrgb); }
void ShimUpload(GpuSection& S, const TArray<FVector>& V, const TArray<int32>& I, const TArray<FVector>& N, const TArray<FVector2D>& U0, const TArray<FVector2D>& U1, const TArray<FLinearColor>& C, bool bSrgb, bool bWeld, bool bDyn)
{
	S.Free(); if (!V.Num() || !I.Num()) return; static std::vector<Vert> v; static std::vector<int32> ix, h, to; static std::vector<std::pair<int32, int32>> k; static std::vector<int32> o; ix.assign(I.begin(), I.end()); // the work space is kept from mesh to mesh
	if (bWeld) { const size_t n = V.Num(); size_t cap = 64; while (cap < n + n / 3) cap *= 2; h.assign(cap, -1); to.resize(n); v.clear(); for (size_t i = 0; i < n; ++i) { const Vert c = Corner(int32(i), V, N, U0, U1, C, bSrgb); uint32 w[9]; std::memcpy(w, &c, 36); uint64 q = 0; for (uint32 x : w) { q = (q ^ x) * 0x9E3779B97F4A7C15ull; q ^= q >> 29; } size_t j = size_t(q) & (cap - 1); while (h[j] >= 0 && std::memcmp(&v[h[j]], &c, 36)) j = (j + 1) & (cap - 1); if (h[j] < 0) { h[j] = int32(v.size()); if (v.size() == v.capacity()) v.reserve(FMath::Max(size_t(4096), v.size() + v.size() / 2)); v.push_back(c); } to[i] = h[j]; } for (int32& q : ix) q = to[q]; } else Fill(v, V, N, U0, U1, C, bSrgb);
	FVector lo(1e30), hi(-1e30); for (const Vert& q : v) for (int32 a = 0; a < 3; ++a) { lo[a] = FMath::Min(lo[a], q.p[a]); hi[a] = FMath::Max(hi[a], q.p[a]); } S.lo = lo; S.hi = hi; S.c = (lo + hi) / 2; double r = 0; for (const Vert& q : v) r = FMath::Max(r, (FVector(q.p[0], q.p[1], q.p[2]) - S.c).SizeSquared()); S.r = std::sqrt(r);
	const int32 nt = int32(ix.size() / 3); const double Cell = 9000;
	if (!bDyn && nt > 3000 && S.r > 14000 && S.r < 400000)
	{
		const int32 nx = int32((hi.X - lo.X) / Cell) + 1; k.resize(nt); for (int32 t = 0; t < nt; ++t) { double x = 0, y = 0; for (int32 c = 0; c < 3; ++c) { x += v[ix[t * 3 + c]].p[0]; y += v[ix[t * 3 + c]].p[1]; } k[t] = { int32((x / 3 - lo.X) / Cell) + nx * int32((y / 3 - lo.Y) / Cell), t }; } std::sort(k.begin(), k.end());
		o.clear(); o.reserve(ix.size()); for (int32 a = 0; a < nt;) { int32 b = a; FVector l(1e30), g(-1e30); while (b < nt && k[b].first == k[a].first) { for (int32 c = 0; c < 3; ++c) { const int32 q = ix[k[b].second * 3 + c]; o.push_back(q); for (int32 e = 0; e < 3; ++e) { l[e] = FMath::Min(l[e], v[q].p[e]); g[e] = FMath::Max(g[e], v[q].p[e]); } } ++b; } S.chunks.Add({ a * 3, (b - a) * 3, (l + g) / 2, ((g - l) / 2).Size() }); a = b; } ix.swap(o);
	}
	else S.chunks.Add({ 0, int32(ix.size()), S.c, S.r });
	S.mesh = NextMesh++; js_mesh(S.mesh, v.data(), int32(v.size()), ix.data(), int32(ix.size()), bDyn);
}
void GpuSection::Free() { if (mesh) js_meshFree(mesh); mesh = 0; chunks.Reset(); } UStaticMesh::~UStaticMesh() { for (auto& l : Lods) for (auto& p : l.P) p.S.Free(); }

// ---------------------------------------------------------------- Components
USceneComponent::~USceneComponent() { if (Parent) Parent->Kids.Remove(this); for (auto* k : Kids) k->Parent = nullptr; } void USceneComponent::SetupAttachment(USceneComponent* P) { if (Parent) Parent->Kids.Remove(this); Parent = P; if (P) P->Kids.Add(this); Dirty(); }
void USceneComponent::Dirty() { if (bDirty) return; bDirty = true; for (auto* k : Kids) k->Dirty(); }
const FTransform& USceneComponent::GetComponentTransform() const { if (bDirty) { if (!Parent) Wld = Rel; else { const FTransform& P = Parent->GetComponentTransform(); Wld = Rel * P; if (bAbsP) Wld.T = Rel.T; if (bAbsR) Wld.R = Rel.R; } bDirty = false; } return Wld; }
void USceneComponent::SetWorldLocation(const FVector& p) { Rel.T = Parent && !bAbsP ? Parent->GetComponentTransform().InverseTransformPosition(p) : p; Dirty(); } void USceneComponent::SetWorldRotation(const FQuat& q) { Rel.R = Parent && !bAbsR ? Parent->GetComponentTransform().R.Inverse() * q : q; Dirty(); }
std::vector<UPrimitiveComponent*> GPrims; std::vector<UPointLightComponent*> GLights; std::vector<USynthComponent*> GSynths; std::vector<USceneCaptureComponent2D*> GCaptures; template<class T> static void Drop(std::vector<T*>& v, T* p) { for (size_t i = 0; i < v.size(); ++i) if (v[i] == p) { v[i] = v.back(); v.pop_back(); return; } }
UPrimitiveComponent::UPrimitiveComponent() { GPrims.push_back(this); } UPrimitiveComponent::~UPrimitiveComponent() { Drop(GPrims, this); } UPointLightComponent::UPointLightComponent() { GLights.push_back(this); } UPointLightComponent::~UPointLightComponent() { Drop(GLights, this); } USynthComponent::USynthComponent() { GSynths.push_back(this); } USynthComponent::~USynthComponent() { Drop(GSynths, this); }
void USynthComponent::Start() { if (!bBoot) { int32 r = 48000; bBoot = true; Init(r); } bPlaying = true; } void USceneCaptureComponent2D::CaptureSceneDeferred() { GCaptures.push_back(this); }
void UPrimitiveComponent::SetMaterial(int32 i, UMaterialInterface* m) { while (Ov.Num() <= i) Ov.Add(nullptr); Ov[i] = m; } UMaterialInstanceDynamic* UPrimitiveComponent::CreateDynamicMaterialInstance(int32 i) { auto* M = UMaterialInstanceDynamic::Create(GetMaterial(i), this); SetMaterial(i, M); return M; }
UProceduralMeshComponent::~UProceduralMeshComponent() { ClearAllMeshSections(); } void UProceduralMeshComponent::ClearMeshSection(int32 i) { if (Secs.IsValidIndex(i) && Secs[i]) { Secs[i]->S.Free(); delete Secs[i]; Secs[i] = nullptr; } } void UProceduralMeshComponent::ClearAllMeshSections() { for (int32 i = 0; i < Secs.Num(); ++i) ClearMeshSection(i); Secs.Reset(); }
void UProceduralMeshComponent::CreateMeshSection_LinearColor(int32 i, const TArray<FVector>& V, const TArray<int32>& I, const TArray<FVector>& N, const TArray<FVector2D>& U0, const TArray<FVector2D>& U1, const TArray<FVector2D>&, const TArray<FVector2D>&, const TArray<FLinearColor>& C, const TArray<FProcMeshTangent>&, bool bCol, bool bSrgb)
{
	ClearMeshSection(i); while (Secs.Num() <= i) Secs.Add(nullptr); FSec* S = Secs[i] = new FSec(); S->bOn = true; ShimUpload(S->S, V, I, N, U0, U1, C, bSrgb, V.Num() > 64, false); if (bCol) { S->bCol = true; S->Tree.Build(V, I); }
}
void UProceduralMeshComponent::UpdateMeshSection_LinearColor(int32 i, const TArray<FVector>& V, const TArray<FVector>& N, const TArray<FVector2D>& U0, const TArray<FLinearColor>& C, const TArray<FProcMeshTangent>&, bool bSrgb)
{
	if (!Secs.IsValidIndex(i) || !Secs[i] || !Secs[i]->S.mesh) return; static std::vector<Vert> v; Fill(v, V, N, U0, {}, C, bSrgb); FVector lo(1e30), hi(-1e30); for (const FVector& p : V) for (int32 a = 0; a < 3; ++a) { lo[a] = FMath::Min(lo[a], p[a]); hi[a] = FMath::Max(hi[a], p[a]); } GpuSection& S = Secs[i]->S; S.c = (lo + hi) / 2; S.r = ((hi - lo) / 2).Size(); S.chunks[0].c = S.c; S.chunks[0].r = S.r; js_meshUpdate(S.mesh, v.data(), int32(v.size()));
}
static void PutInst(FInst& q, const FTransform& T, const UStaticMesh* M) { const FVector x = T.R.GetAxisX() * T.S.X, y = T.R.GetAxisY() * T.S.Y, z = T.R.GetAxisZ() * T.S.Z; const float m[12] = { float(x.X), float(y.X), float(z.X), float(T.T.X), float(x.Y), float(y.Y), float(z.Y), float(T.T.Y), float(x.Z), float(y.Z), float(z.Z), float(T.T.Z) }; std::memcpy(q.m, m, 48); const FVector c = M ? T.TransformPosition(M->C) : T.T; q.x = float(c.X); q.y = float(c.Y); q.z = float(c.Z); q.r = float((M ? M->R : 100) * T.S.GetAbsMax()); }
TArray<int32> UInstancedStaticMeshComponent::AddInstances(const TArray<FTransform>& T, bool, bool) { static FRandomStream R(77); for (const FTransform& t : T) { FInst q{}; PutInst(q, t, Mesh); q.rnd = R.FRand(); In.Add(q); } return {}; }
bool UInstancedStaticMeshComponent::UpdateInstanceTransform(int32 i, const FTransform& T, bool, bool, bool) { if (!In.IsValidIndex(i)) return false; PutInst(In[i], T, Mesh); return true; }
void UAudioComponent::SetVolumeMultiplier(float v) { js_music(W ? W->Id : 0, v); } void UAudioComponent::Stop() { js_music(0, 0); } UAudioComponent* UGameplayStatics::SpawnSound2D(UObject*, USoundWave* W, float V) { auto* A = NewObject<UAudioComponent>(GWorld); A->W = W; js_music(W->Id, V); return A; }

// ---------------------------------------------------------------- Collision
void TriTree::Build(const TArray<FVector>& V, const TArray<int32>& I)
{
	const int32 n = I.Num() / 3; tri.resize(size_t(n) * 9); order.resize(n); static std::vector<float> c; c.resize(size_t(n) * 3); for (int32 t = 0; t < n; ++t) { order[t] = t; for (int32 a = 0; a < 3; ++a) { float s = 0; for (int32 k = 0; k < 3; ++k) { const float q = float(V[I[t * 3 + k]][a]); tri[t * 9 + k * 3 + a] = q; s += q; } c[t * 3 + a] = s / 3; } } nodes.clear(); if (!n) return; nodes.reserve(n);
	std::function<void(int32, int32, int32)> Go = [&](int32 k, int32 a, int32 b) { Node N; for (int32 e = 0; e < 3; ++e) { N.lo[e] = 1e30f; N.hi[e] = -1e30f; } float cl[3] = { 1e30f, 1e30f, 1e30f }, ch[3] = { -1e30f, -1e30f, -1e30f }; for (int32 i = a; i < b; ++i) for (int32 e = 0; e < 3; ++e) { const float* q = &tri[order[i] * 9]; for (int32 z = 0; z < 3; ++z) { N.lo[e] = std::min(N.lo[e], q[z * 3 + e]); N.hi[e] = std::max(N.hi[e], q[z * 3 + e]); } cl[e] = std::min(cl[e], c[order[i] * 3 + e]); ch[e] = std::max(ch[e], c[order[i] * 3 + e]); }
		for (int32 e = 0; e < 3; ++e) { N.lo[e] -= .01f; N.hi[e] += .01f; } if (b - a <= 4) { N.a = a; N.n = b - a; nodes[k] = N; return; } int32 ax = 0; for (int32 e = 1; e < 3; ++e) if (ch[e] - cl[e] > ch[ax] - cl[ax]) ax = e; const int32 m = (a + b) / 2; std::nth_element(order.begin() + a, order.begin() + m, order.begin() + b, [&](int32 x, int32 y) { return c[x * 3 + ax] < c[y * 3 + ax]; }); const int32 l = int32(nodes.size()); nodes.resize(l + 2); N.a = l; N.n = 0; nodes[k] = N; Go(l, a, m); Go(l + 1, m, b); };
	nodes.resize(1); Go(0, 0, n);
}
bool TriTree::Ray(const FVector& A, const FVector& D, double& t, FVector& N) const
{
	if (nodes.empty()) return false; const double o[3] = { A.X, A.Y, A.Z }, d[3] = { D.X, D.Y, D.Z }; int32 st[64], n = 0; st[n++] = 0; bool hit = false;
	while (n) { const Node& q = nodes[st[--n]]; double a = 0, b = t; bool ok = true; for (int32 e = 0; e < 3 && ok; ++e) { if (std::fabs(d[e]) < 1e-9) { ok = o[e] >= q.lo[e] && o[e] <= q.hi[e]; continue; } double x = (q.lo[e] - o[e]) / d[e], y = (q.hi[e] - o[e]) / d[e]; if (x > y) std::swap(x, y); a = std::max(a, x); b = std::min(b, y); ok = a <= b; } if (!ok) continue; if (!q.n) { st[n++] = q.a; st[n++] = q.a + 1; continue; }
		for (int32 i = q.a; i < q.a + q.n; ++i) { const float* z = &tri[order[i] * 9]; const FVector P(z[0], z[1], z[2]), E(z[3] - z[0], z[4] - z[1], z[5] - z[2]), F(z[6] - z[0], z[7] - z[1], z[8] - z[2]), H = D ^ F; const double g = E | H; if (std::fabs(g) < 1e-12) continue; const FVector S = A - P; const double u = (S | H) / g; if (u < -1e-7 || u > 1 + 1e-7) continue; const FVector Q = S ^ E; const double v = (D | Q) / g; if (v < -1e-7 || u + v > 1 + 1e-7) continue; const double w = (F | Q) / g; if (w >= 0 && w < t) { t = w; N = (F ^ E).GetSafeNormal(1e-20); if ((N | D) > 0) N = -N; hit = true; } } }
	return hit;
}
bool UProceduralMeshComponent::Trace(int32 Ch, const FVector& A, const FVector& B, double& t, FVector& N)
{
	if (!bCollide || !bBlock[Ch]) return false; const FTransform& W = GetComponentTransform(); const FVector a = W.InverseTransformPosition(A), b = W.InverseTransformPosition(B); bool h = false; for (FSec* S : Secs) if (S && S->bCol) h |= S->Tree.Ray(a, b - a, t, N); if (h) N = W.R.RotateVector(N); return h;
}
bool TriTree::Touch(const FVector& C, double R) const
{
	if (nodes.empty()) return false; int32 st[64], n = 0; st[n++] = 0; const double c[3] = { C.X, C.Y, C.Z };
	while (n) { const Node& q = nodes[st[--n]]; double d = 0; for (int32 e = 0; e < 3; ++e) { const double g = c[e] < q.lo[e] ? q.lo[e] - c[e] : c[e] > q.hi[e] ? c[e] - q.hi[e] : 0; d += g * g; } if (d > R * R) continue; if (!q.n) { st[n++] = q.a; st[n++] = q.a + 1; continue; }
		for (int32 i = q.a; i < q.a + q.n; ++i) { const float* z = &tri[order[i] * 9]; const FVector p[3] = { { z[0], z[1], z[2] }, { z[3], z[4], z[5] }, { z[6], z[7], z[8] } }; const FVector N = ((p[1] - p[0]) ^ (p[2] - p[0])).GetSafeNormal(1e-20); const double h = (C - p[0]) | N; bool in = std::fabs(h) <= R; for (int32 k = 0; k < 3; ++k) { const FVector E = p[(k + 1) % 3] - p[k], w = C - p[k]; if (((E ^ w) | N) < 0) in = false; const double t = FMath::Clamp((w | E) / FMath::Max(1e-12, E | E), 0., 1.); if ((w - E * t).SizeSquared() <= R * R) return true; } if (in) return true; } }
	return false;
}
bool UProceduralMeshComponent::Touch(int32 Ch, const FVector& C, double R) { if (!bCollide || !bBlock[Ch]) return false; const FTransform& W = GetComponentTransform(); for (FSec* S : Secs) if (S && S->bCol && S->Tree.Touch(W.InverseTransformPosition(C), R)) return true; return false; }
bool UWorld::LineTraceSingleByChannel(FHitResult& H, const FVector& A, const FVector& B, ECollisionChannel C) const { double t = 1; FVector N; UPrimitiveComponent* W = nullptr; for (auto* p : GPrims) if (p->bCollide && p->Trace(C, A, B, t, N)) W = p; H = FHitResult(); if (!W) return false; H.bBlockingHit = true; H.Time = t; H.ImpactPoint = H.Location = A + (B - A) * t; H.ImpactNormal = H.Normal = N; H.Distance = t * (B - A).Size(); H.Component = W; return true; }
bool UWorld::SweepSingleByChannel(FHitResult& H, const FVector& A, const FVector& B, const FQuat&, ECollisionChannel C, const FCollisionShape& S) const
{
	H = FHitResult(); for (auto* p : GPrims) if (p->bCollide && p->Touch(C, A, S.R)) { H.bBlockingHit = true; return true; } return false; // only ever asked whether a ball touches anything where it stands
}

// ---------------------------------------------------------------- Input, settings, screens
void ShimKey(int32 k, bool d) { if (k <= 0 || k >= SK_Count) return; if (d && !GInput.down[k]) GInput.next[k] = true; GInput.down[k] = d; } void ShimEngine::SetMaxFPS(float f) { js_maxFps(f); }
IConsoleManager& IConsoleManager::Get() { static IConsoleManager m; return m; } IConsoleVariable* IConsoleManager::FindConsoleVariable(const TCHAR* n) { static std::unordered_map<std::wstring, IConsoleVariable> m; auto& v = m[n]; v.N = FString(n); return &v; } void IConsoleVariable::Set(float v, int) { V = v; if (N == TEXT("r.ScreenPercentage")) js_quality(v < 60 ? (v < 1 ? 2 : 0) : 1); }
void APlayerController::ConsoleCommand(const TCHAR* c) { WebLog(L"command %s", c); } void FScreenshotRequest::RequestScreenshot(const FString& n, bool, bool) { WebLog(L"SCREENSHOT %s", *n); } void FPlatformApplicationMisc::ClipboardPaste(FString& o) { wchar_t b[256]; const int n = js_paste(b, 256); o = FString(std::wstring(b, n > 0 ? n : 0)); }

// ---------------------------------------------------------------- Interface drawing
void FSlateWindowElementList::Tex(int32 t) { if (b.empty() || b.back().tex != t) b.push_back({ t, int32(v.size()), 0 }); } void FSlateWindowElementList::Tri(const UiVert& p, const UiVert& q, const UiVert& r) { v.push_back(p); v.push_back(q); v.push_back(r); b.back().count += 3; }
static uint32 Pk(const FColor& c) { return uint32(c.R) | uint32(c.G) << 8 | uint32(c.B) << 16 | uint32(c.A) << 24; }
static float Adv(int32 f, wchar_t c) { static std::unordered_map<uint32, float> m; const uint32 k = uint32(c) | uint32(f) << 24; auto i = m.find(k); return i != m.end() ? i->second : (m[k] = js_advance(f, int32(c))); }
FVector2D FSlateFontMeasure::Measure(const FString& T, const FSlateFontInfo& F) const { const float e = F.Size * 96 / 72; float w = 0; for (wchar_t c : T.s) w += Adv(F.Font, c); return FVector2D(w * e, 1.172 * e); }
struct GlyphQ { float g[8]; int32 epoch; }; static std::unordered_map<uint64, GlyphQ> Glyphs; int32 GGlyphEpoch = 1;
void FSlateDrawElement::MakeText(FSlateWindowElementList& O, int32, const FPaintGeometry& G, const FString& T, const FSlateFontInfo& F, ESlateDrawEffect, const FLinearColor& C)
{
	const float e = F.Size * 96 / 72; const int32 px = e <= 40 ? FMath::Max(6, int32(std::ceil(e))) : e <= 96 ? int32(std::ceil(e / 8)) * 8 : FMath::Min(256, int32(std::ceil(e / 32)) * 32); const float k = e / px; float x = G.Pos.X; const float y = G.Pos.Y + .928f * e; const uint32 c = Pk(C.ToFColor(true)); O.Tex(0);
	for (wchar_t w : T.s) { const uint64 id = uint64(uint32(w)) | uint64(F.Font) << 32 | uint64(px) << 40; auto i = Glyphs.find(id); if (i == Glyphs.end() || i->second.epoch != GGlyphEpoch) { GlyphQ q; js_glyph(F.Font, int32(w), px, q.g); q.epoch = GGlyphEpoch; i = Glyphs.insert_or_assign(id, q).first; } const float* g = i->second.g; if (g[6] > 0) { const float l = x + g[4] * k, t = y + g[5] * k, r = l + g[6] * k, b = t + g[7] * k; const UiVert a{ l, t, g[0], g[1], c }, p{ r, t, g[2], g[1], c }, q{ r, b, g[2], g[3], c }, s{ l, b, g[0], g[3], c }; O.Tri(a, p, q); O.Tri(a, q, s); } x += Adv(F.Font, w) * e; }
}
void FSlateDrawElement::MakeCustomVerts(FSlateWindowElementList& O, int32, const FSlateResourceHandle&, const TArray<FSlateVertex>& V, const TArray<SlateIndex>& I, void*, int, int) { O.Tex(0); auto q = [&](int32 k) { const auto& v = V[I[k]]; return UiVert{ v.P.X, v.P.Y, 0, 0, Pk(v.C) }; }; for (int32 k = 0; k + 2 < I.Num(); k += 3) O.Tri(q(k), q(k + 1), q(k + 2)); }
void FSlateDrawElement::MakeLines(FSlateWindowElementList& O, int32, const FPaintGeometry&, TArray<FVector2f>&& P, ESlateDrawEffect, const FLinearColor& C, bool, float W)
{
	TArray<FVector2D> p; for (auto& q : P) if (!p.Num() || (FVector2D(q) - p.Last()).Size() > .3) p.Add(FVector2D(q)); const int32 n = p.Num(); if (n < 2) return; O.Tex(0); FColor c = C.ToFColor(true); const uint32 a = Pk(c); c.A = 0; const uint32 z = Pk(c); const double h = FMath::Max(.3, W / 2 - .5), o = h + 1; TArray<FVector2D> m;
	for (int32 i = 0; i < n; ++i) { const FVector2D d0 = (p[i] - p[FMath::Max(0, i - 1)]).GetSafeNormal(), d1 = (p[FMath::Min(n - 1, i + 1)] - p[i]).GetSafeNormal(), d = (d0 + d1).GetSafeNormal(); const FVector2D nn(-d.Y, d.X), n1 = i + 1 < n ? FVector2D(-d1.Y, d1.X) : FVector2D(-d0.Y, d0.X); m.Add(nn * (1 / FMath::Max(.45, nn.Dot(n1)))); }
	auto v = [&](int32 i, double k, uint32 q) { const FVector2D r = p[i] + m[i] * k; return UiVert{ float(r.X), float(r.Y), 0, 0, q }; }; for (int32 i = 0; i + 1 < n; ++i) { const double k[4] = { -o, -h, h, o }; const uint32 q[4] = { z, a, a, z }; for (int32 j = 0; j < 3; ++j) { O.Tri(v(i, k[j], q[j]), v(i, k[j + 1], q[j + 1]), v(i + 1, k[j + 1], q[j + 1])); O.Tri(v(i, k[j], q[j]), v(i + 1, k[j + 1], q[j + 1]), v(i + 1, k[j], q[j])); } }
}
void FSlateDrawElement::MakeBox(FSlateWindowElementList& O, int32, const FPaintGeometry& G, const FSlateBrush* B, ESlateDrawEffect, const FLinearColor& C) { auto* T = dynamic_cast<UTexture2D*>(B->Res); if (!T) return; O.Tex(T->Id); const float l = G.Pos.X, t = G.Pos.Y, r = l + G.Size.X, b = t + G.Size.Y; const uint32 c = Pk(C.ToFColor(true)); const UiVert a{ l, t, B->Uv.Min.X, B->Uv.Min.Y, c }, p{ r, t, B->Uv.Max.X, B->Uv.Min.Y, c }, q{ r, b, B->Uv.Max.X, B->Uv.Max.Y, c }, s{ l, b, B->Uv.Min.X, B->Uv.Max.Y, c }; O.Tri(a, p, q); O.Tri(a, q, s); }
void FPlatformProcess::LaunchURL(const TCHAR* u, const TCHAR*, FString*) { js_link(u, int32(wcslen(u))); }
