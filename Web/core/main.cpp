// The way in for JavaScript: start, draw a frame, keys, sound.
#include "Game/DriftGame.h"
#include "Audio/CarAudio.h"
#include "Car/DriftCar.h"
#include "FX/DriftFX.h"
#include "UI/SDriftUI.h"
#include "Camera/CameraComponent.h"
#include "render.h"
#include "js.h"
#define EXPORT(n) extern "C" __attribute__((export_name(#n)))
extern double GDelta; extern int32 GGlyphEpoch; extern std::vector<USynthComponent*> GSynths; void ShimEndLevel(); double GScreenW = 1280, GScreenH = 720; static bool bOpen = false; static UDriftGameInstance* GI_ = nullptr; static UDriftViewport* View_ = nullptr; static FSlateWindowElementList Ui;
void UGameplayStatics::OpenLevel(UObject*, const TCHAR*) { bOpen = true; }

// ---------------------------------------------------------------- What stays between visits: one "name value" a line
template<class A> static void Fields(UDriftSave& S, A&& a)
{
	a("Version", S.Version); a("Rep", S.Rep); a("LongestDrift", S.LongestDrift); a("Car", S.Car); a("Place", S.Place); a("Mood", S.Mood); a("Mode", S.Mode); a("Assist", S.Assist); a("Auto", S.bAuto); a("VolCar", S.VolCar); a("VolMusic", S.VolMusic); a("Cam", S.Cam); a("Mph", S.bMph); a("MouseLook", S.MouseLook); a("FpsCap", S.FpsCap); a("Gfx", S.Gfx); a("Fps", S.bFps); a("MouseInv", S.bMouseInv); a("HudSize", S.HudSize);
	a("NetName", S.NetName); a("NetCode", S.NetCode); a("HostCode", S.HostCode); a("HostMax", S.HostMax); a("LobbyName", S.LobbyName); a("HostHit", S.bHostHit); a("HostTraffic", S.bHostTraffic);
}
static std::string Num(double v) { char b[40]; snprintf(b, sizeof b, "%.17g", v); return b; } static TArray<int32*> Look(FCarLook& L) { return { &L.Paint, &L.Paint2, &L.Livery, &L.Finish, &L.Kit, &L.Wing, &L.Hood, &L.Wheel, &L.Rim, &L.Smoke, &L.Under, &L.Banner, &L.Sticker }; }
bool UGameplayStatics::SaveGameToSlot(USaveGame* G, const TCHAR*, int32)
{
	UDriftSave& S = *Cast<UDriftSave>(G); std::string o; Fields(S, [&](const char* n, auto& v) { o += std::string(n) + " "; if constexpr (std::is_same_v<std::decay_t<decltype(v)>, FString>) o += TCHAR_TO_UTF8(*v); else o += Num(double(v)); o += "\n"; });
	for (auto& [Key, Value] : S.Cars.m) { o += "@car " + std::string(TCHAR_TO_UTF8(*Key)); for (int32* q : Look(Value.Look)) o += " " + std::to_string(*q); for (double t : Value.Tune) o += " " + Num(t); o += "\n"; } for (auto& [Key, Value] : S.Best.m) o += "@best " + std::string(TCHAR_TO_UTF8(*Key)) + " " + Num(Value) + "\n"; js_save(o.data(), int32(o.size())); return true;
}
USaveGame* UGameplayStatics::LoadGameFromSlot(const TCHAR*, int32)
{
	static char b[65536]; const int32 n = js_load(b, sizeof b); if (n <= 0 || n > int32(sizeof b)) return nullptr; UDriftSave* S = NewObject<UDriftSave>(GI_); const std::string all(b, n); size_t at = 0;
	while (at < all.size()) { size_t e = all.find('\n', at); if (e == std::string::npos) e = all.size(); const std::string l = all.substr(at, e - at); at = e + 1; const size_t sp = l.find(' '); if (sp == std::string::npos) continue; const std::string k = l.substr(0, sp), v = l.substr(sp + 1); std::vector<std::string> w; for (size_t i = 0; i <= v.size();) { size_t q = v.find(' ', i); if (q == std::string::npos) q = v.size(); w.push_back(v.substr(i, q - i)); i = q + 1; }
		if (k == "@car" && w.size() >= 14) { FCarSave C; auto L = Look(C.Look); for (int32 i = 0; i < 13; ++i) *L[i] = int32(std::strtod(w[1 + i].c_str(), nullptr)); for (size_t i = 14; i < w.size(); ++i) C.Tune.Add(std::strtod(w[i].c_str(), nullptr)); S->Cars.FindOrAdd(UTF8_TO_TCHAR(w[0].c_str())) = C; } else if (k == "@best" && w.size() == 2) S->Best.FindOrAdd(UTF8_TO_TCHAR(w[0].c_str())) = std::strtod(w[1].c_str(), nullptr);
		else Fields(*S, [&](const char* f, auto& x) { if (k != f) return; using T = std::decay_t<decltype(x)>; if constexpr (std::is_same_v<T, FString>) x = FString(UTF8_TO_TCHAR(v.c_str())); else { const double d = std::strtod(v.c_str(), nullptr); if (std::isfinite(d)) x = T(d); } }); }
	return S;
}

// ---------------------------------------------------------------- Running
static void OpenNow()
{
	bOpen = false; if (GWorld) { for (int32 i = GWorld->Actors.Num() - 1; i >= 0; --i) GWorld->Actors[i]->EndPlay(EEndPlayReason::LevelTransition); ShimEndLevel(); GWorld = nullptr; }
	UWorld* W = new UWorld(); GWorld = W; W->GI = GI_; W->View = View_; auto* PC = NewObject<ADriftPC>(W); W->PC = PC; W->Actors.Add(PC); W->Begin(PC); auto* M = NewObject<ADriftGameMode>(W); W->Mode = M; W->Actors.Add(M); M->StartPlay();
}
EXPORT(boot) void Boot() { GI_ = new UDriftGameInstance(); View_ = new UDriftViewport(); GI_->Init(); bOpen = true; }
EXPORT(wants_level) int32 WantsLevel() { return bOpen; } EXPORT(open_level) void OpenLevelNow() { OpenNow(); }
EXPORT(frame) int32 Frame(double Dt, double W, double H, int32 bDraw, int32 NumCsm, int32 CsmRes) // 1: a picture is ready
{
	GScreenW = W; GScreenH = H; ++GFrameCounter; GDelta = Dt; std::memcpy(GInput.hit, GInput.next, sizeof GInput.hit); std::memset(GInput.next, 0, sizeof GInput.next); GInput.dx = GInput.nx; GInput.dy = GInput.ny; GInput.nx = GInput.ny = 0;
	for (auto& t : FTSTicker::GetCoreTicker().l) t(float(Dt)); GWorld->Tick(float(Dt)); if (bOpen) return 0; auto* PC = Cast<ADriftPC>(GWorld->PC); js_cursor(PC->bShowMouseCursor); js_typing(PC->Edit != nullptr);
	if (PC->Car && PC->Car->Camera) { PC->Cm.P = PC->Car->Camera->GetComponentLocation(); PC->Cm.Q = PC->Car->Camera->GetComponentQuat(); PC->Cm.Fov = PC->Car->Camera->FieldOfView; } if (!bDraw) return 0;
	RenderFrame(W, H, NumCsm, CsmRes); static size_t WasV = 0; Ui.v.clear(); Ui.b.clear(); Ui.v.reserve(WasV); FGeometry G; G.Size = FVector2D(W, H); for (auto& w : View_->Widgets) w->OnPaint({}, G, FSlateRect(0, 0, float(W), float(H)), Ui, 0, {}, true); WasV = Ui.v.size(); GI[49] = int32(reinterpret_cast<uintptr_t>(Ui.v.data())); GI[50] = int32(Ui.v.size()); GI[51] = int32(reinterpret_cast<uintptr_t>(Ui.b.data())); GI[52] = int32(Ui.b.size()); return 1;
}
EXPORT(gf) float* PtrF() { return GF; } EXPORT(gi) int32* PtrI() { return GI; } EXPORT(glyphs_lost) void GlyphsLost() { ++GGlyphEpoch; }
EXPORT(key) void Key(int32 k, int32 d) { ShimKey(k, d); } EXPORT(axis) void Axis(int32 k, float v) { if (k > 0 && k < SK_Count) GInput.axis[k] = v; } EXPORT(mouse) void Mouse(double x, double y, double dx, double dy) { GInput.mx = x; GInput.my = y; GInput.nx += dx; GInput.ny -= dy; }
EXPORT(chr) void Chr(int32 c) { if (GWorld) View_->InputChar(nullptr, 0, TCHAR(c)); } EXPORT(release_all) void ReleaseAll() { std::memset(GInput.down, 0, sizeof GInput.down); std::memset(GInput.axis, 0, sizeof GInput.axis); } EXPORT(pause_game) void PauseGame() { if (GWorld) if (auto* P = Cast<ADriftPC>(GWorld->PC); P && P->Screen == EScreen::Playing) ShimKey(SK_Escape, true), ShimKey(SK_Escape, false); }
EXPORT(sound) float* Sound(int32 n) // n frames of stereo at 48 kHz
{
	static float Mix[8192], One[8192]; n = FMath::Min(n, 4096); std::memset(Mix, 0, sizeof Mix); if (!GWorld || !GWorld->PC) return Mix; const auto& C = GWorld->PC->Cm;
	for (auto* s : GSynths) { if (!s->bPlaying) continue; std::memset(One, 0, sizeof One); s->OnGenerateAudio(One, n * 2); double l = 1, r = 1; if (s->bAllowSpatialization && s->Owner) { const FVector d = (s->Owner->GetActorLocation() - C.P).GetSafeNormal(); const double p = (d | C.Q.GetAxisY()) * .8; l = std::sqrt((1 - p) / 2) * 1.2; r = std::sqrt((1 + p) / 2) * 1.2; } for (int32 i = 0; i < n; ++i) { Mix[i * 2] += One[i * 2] * float(l); Mix[i * 2 + 1] += One[i * 2 + 1] * float(r); } }
	return Mix;
}
EXPORT(set_place) void set_place(int32 p, int32 m) { if (GI_ && GI_->S) { GI_->S->Place = p; GI_->S->Mood = m; } } // for checks that walk through the maps
