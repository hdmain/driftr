#include "Game/DriftGame.h"
#include "Audio/CarAudio.h"
#include "Camera/CameraComponent.h"
#include "Car/DriftCar.h"
#include "Components/AudioComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Engine.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "FX/DriftFX.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/PlatformApplicationMisc.h"
#include "HighResScreenshot.h"
#include "Input/WheelDevice.h"
#include "Widgets/SWindow.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Sound/SoundWave.h"
#include "UI/SDriftUI.h"
#include "UnrealClient.h"
#if PLATFORM_WINDOWS
#include "Windows/AllowWindowsPlatformTypes.h"
#include <timeapi.h>
#include <processthreadsapi.h>
#include "Windows/HideWindowsPlatformTypes.h"
#endif

const TArray<FString> ModeNames = { TEXT("FREE ROAM"), TEXT("SCORE ATTACK"), TEXT("COURSE RUN") }, AssistNames = { TEXT("SIMULATION"), TEXT("SPORT"), TEXT("STREET") }, CamNames = { TEXT("CHASE"), TEXT("LOW DRIFT"), TEXT("HOOD"), TEXT("DIRECTOR"), TEXT("FIRST PERSON") };
static const int32 FpsCaps[10] = { 0, 30, 60, 75, 90, 120, 144, 165, 180, 240 };
const TArray<FString> GfxNames = { TEXT("LOW"), TEXT("MEDIUM"), TEXT("HIGH") };
// What each graphics level costs the card. High is the look the game was made with, Medium drops what is hard to see
static void ApplyGraphics(int32 Q)
{
	struct FLevel { const TCHAR* Name; float V[3]; }; static const FLevel Ls[] = {
		{ TEXT("r.ScreenPercentage"), { 55, 67, 0 } }, { TEXT("r.TSR.History.ScreenPercentage"), { 100, 100, 200 } }, { TEXT("r.TSR.History.UpdateQuality"), { 0, 1, 3 } }, { TEXT("r.TSR.RejectionAntiAliasingQuality"), { 0, 1, 2 } }, { TEXT("r.TSR.ShadingRejection.Flickering"), { 0, 1, 1 } }, { TEXT("r.TSR.ReprojectionField"), { 0, 0, 1 } },
		{ TEXT("r.Shadow.MaxCSMResolution"), { 1024, 1536, 2048 } }, { TEXT("r.Shadow.CSM.MaxCascades"), { 2, 3, 4 } }, { TEXT("r.Shadow.RadiusThreshold"), { .06f, .03f, .01f } }, { TEXT("r.Shadow.DistanceScale"), { .6f, .85f, 1 } },
		{ TEXT("r.SSR.Quality"), { 1, 2, 3 } }, { TEXT("r.AmbientOcclusionLevels"), { 0, 1, -1 } }, { TEXT("r.MotionBlurQuality"), { 0, 2, 3 } }, { TEXT("r.TranslucencyLightingVolume.Dim"), { 24, 24, 64 } } };
	Q = FMath::Clamp(Q, 0, 2); for (const FLevel& L : Ls) if (IConsoleVariable* C = IConsoleManager::Get().FindConsoleVariable(L.Name)) C->Set(L.V[Q], ECVF_SetByConsole); else UE_LOG(LogTemp, Warning, TEXT("DRIFTR capture no setting %s"), L.Name);
}
#ifdef DRIFTR_WEB
static const bool bWeb = true; // a page cannot start servers, reach other addresses or talk to a wheel
#else
static const bool bWeb = false;
#endif
static const int32 NextCam[5] = { 4, 2, 3, 0, 1 }; // C walks chase, first person, low, hood, director
// Pictures of every map in every mood: -dmaps=0-15 walks through them and saves the shots the menu uses
static int32 TourAt = -1, TourEnd = -1;

// One list drives saving, loading and versioning of tunes
static TArray<double> Pack(const drift::Tune& t) { return { double(t.engineStage), t.boost, t.finalDrive, t.springF, t.springR, t.damping, t.reboundBias, t.arbF, t.arbR, t.rideF, t.rideR, t.camberF, t.camberR, t.toeF, t.toeR, t.caster, t.psiF, t.psiR, double(t.compoundF), double(t.compoundR), t.brakeBias, t.brakePower, t.handbrake, double(int32(t.diff)), t.diffLock, t.diffPreload, double(t.layout), t.frontSplit, t.steerLock, t.weight, t.wing }; }
static bool Unpack(const TArray<double>& a, drift::Tune& t) { if (a.Num() != 31) return false; for (double v : a) if (!FMath::IsFinite(v)) return false; int32 i = 0; t.engineStage = FMath::Clamp(int32(a[i++]), 0, 3); t.boost = a[i++]; t.finalDrive = a[i++]; t.springF = a[i++]; t.springR = a[i++]; t.damping = a[i++]; t.reboundBias = a[i++]; t.arbF = a[i++]; t.arbR = a[i++]; t.rideF = a[i++]; t.rideR = a[i++]; t.camberF = a[i++]; t.camberR = a[i++]; t.toeF = a[i++]; t.toeR = a[i++]; t.caster = a[i++]; t.psiF = a[i++]; t.psiR = a[i++]; t.compoundF = FMath::Clamp(int32(a[i++]), 0, 3); t.compoundR = FMath::Clamp(int32(a[i++]), 0, 3); t.brakeBias = a[i++]; t.brakePower = a[i++]; t.handbrake = a[i++]; t.diff = drift::DiffType(FMath::Clamp(int32(a[i++]), 0, 4)); t.diffLock = a[i++]; t.diffPreload = a[i++]; t.layout = FMath::Clamp(int32(a[i++]), -1, 2); t.frontSplit = a[i++]; t.steerLock = a[i++]; t.weight = a[i++]; t.wing = a[i++]; return true; }

drift::Tune DefaultTune(const drift::CarSpec& S) { return drift::FactoryTune(S); }
FCarLook DefaultLook(int32 C)
{
	//                          paint p2 liv fin kit wing hood wheel rim smoke under banner
	static const int32 D[10][12] = { {2,1,1,0,1,1,0,3,0,0,0,0},{10,0,0,1,1,2,1,1,0,0,0,0},{0,1,0,0,1,1,1,2,0,0,0,0},{4,2,0,1,1,2,1,1,0,0,0,0},{1,11,0,1,1,1,0,4,0,0,0,0},{7,1,0,0,1,1,0,0,2,0,0,0},{2,4,2,0,1,3,2,1,0,0,0,0},{13,2,0,0,1,0,0,3,0,0,0,0},{6,1,0,1,2,5,1,0,12,0,5,1},{4,1,0,1,2,0,0,3,11,0,0,0} };
	FCarLook L; const int32* d = D[FMath::Clamp(C, 0, 9)]; int32* f[12] = { &L.Paint,&L.Paint2,&L.Livery,&L.Finish,&L.Kit,&L.Wing,&L.Hood,&L.Wheel,&L.Rim,&L.Smoke,&L.Under,&L.Banner }; for (int32 i = 0; i < 12; ++i) *f[i] = d[i]; L.Sticker = C == 1 ? 1 : (C == 4 ? 2 : (C == 6 ? 3 : 0)); return L; // three of the ten wear the wolf
}
static void ClampLook(FCarLook& L) { auto C = [](int32& v, int32 n) { v = FMath::Clamp(v, 0, n - 1); }; C(L.Paint, PaintColors().Num()); C(L.Paint2, PaintColors().Num()); C(L.Livery, LiveryNames.Num()); C(L.Finish, FinishNames.Num()); C(L.Kit, KitNames.Num()); C(L.Wing, WingNames.Num()); C(L.Hood, HoodNames.Num()); C(L.Wheel, WheelNames.Num()); C(L.Rim, PaintColors().Num() + 1); C(L.Smoke, SmokeColors().Num()); C(L.Under, UnderColors().Num()); C(L.Banner, BannerNames.Num()); L.Sticker = FMath::Min(L.Sticker, StickerNames.Num() - 1); }

// Windows wakes sleeping programs only every 15.6 ms unless told otherwise, and then a 60 fps limit gives 49
static void PreciseTimer()
{
#if PLATFORM_WINDOWS
	::timeBeginPeriod(1); PROCESS_POWER_THROTTLING_STATE St = {}; St.Version = PROCESS_POWER_THROTTLING_CURRENT_VERSION; St.ControlMask = 0x4; St.StateMask = 0; // 0x4: ignore timer resolution, switched off
	::SetProcessInformation(::GetCurrentProcess(), ProcessPowerThrottling, &St, sizeof(St));
#endif
}
void UDriftGameInstance::Init()
{
	PreciseTimer();
	Super::Init(); const bool Demo = FParse::Param(FCommandLine::Get(), TEXT("dclean")); if (!Demo) S = Cast<UDriftSave>(UGameplayStatics::LoadGameFromSlot(TEXT("Driftr"), 0)); if (!S) S = NewObject<UDriftSave>(this); const bool bOldTunes = S->Version < 2; if (bOldTunes) { S->Version = 2; S->Assist = 2; } // version 1 stored drift setups for the old tyre model
	const auto& C = drift::Catalogue(); S->Car = FMath::Clamp(S->Car, 0, int32(C.size()) - 1); S->Place = FMath::Clamp(S->Place, 0, NumPlaces - 1); S->Mood = FMath::Clamp(S->Mood, 0, NumMoods - 1); S->Mode = FMath::Clamp(S->Mode, 0, 2); S->Assist = FMath::Clamp(S->Assist, 0, 2); S->Cam = FMath::Clamp(S->Cam, 0, 4); S->FpsCap = FMath::Clamp(S->FpsCap, 0, 9); S->Gfx = FMath::Clamp(S->Gfx, 0, 2); FParse::Value(FCommandLine::Get(), TEXT("dfps="), S->FpsCap); FParse::Value(FCommandLine::Get(), TEXT("dgfx="), S->Gfx); S->MouseLook = FMath::Clamp(S->MouseLook, 0.f, 2.f); S->HostMax = FMath::Clamp(S->HostMax, 1, 11);
	S->HudSize = FMath::Clamp(S->HudSize, .4f, 1.2f); S->WheelSens = FMath::Clamp(S->WheelSens, .5f, 5.f); S->WheelCurve = FMath::Clamp(S->WheelCurve, 1.f, 2.f); S->WheelDead = FMath::Clamp(S->WheelDead, 0.f, .1f); S->WheelBrake = FMath::Clamp(S->WheelBrake, .5f, 3.f); S->WheelForce = FMath::Clamp(S->WheelForce, 0.f, 1.f); S->WheelBox = FMath::Clamp(S->WheelBox, 0, 2); if (S->WheelBinds.Num() == drift::wbHand2) S->WheelBinds.Add(-1); bool Bad = S->WheelBinds.Num() != drift::wbCount; for (int32 c : S->WheelBinds) Bad |= !drift::GoodBind(c); if (Bad) S->WheelBinds = TArray<int32>(drift::G29Binds(), drift::wbCount); FParse::Value(FCommandLine::Get(), TEXT("dhand2="), S->WheelBinds[drift::wbHand2]); FWheelDevice::Get().Start();
	Pump = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(this, [this](float) { const double T = drift::net::Now(); Net.Poll(T); Find.Poll(T); Hall.Poll(T); return true; }));
	for (int32 i = 0; i < int32(C.size()); ++i) { drift::Tune T = DefaultTune(C[i]); FCarLook L = DefaultLook(i); if (const FCarSave* V = S->Cars.Find(UTF8_TO_TCHAR(C[i].id.c_str()))) { const int32 Own = L.Sticker; L = V->Look; ClampLook(L); if (L.Sticker < 0) L.Sticker = Own; drift::Tune U = T; if (!bOldTunes && Unpack(V->Tune, U)) T = U; } Tunes.Add(T); Looks.Add(L); }
}
void UDriftGameInstance::Save() { if (FParse::Param(FCommandLine::Get(), TEXT("dclean"))) return; const auto& C = drift::Catalogue(); for (int32 i = 0; i < Looks.Num(); ++i) { FCarSave& V = S->Cars.FindOrAdd(UTF8_TO_TCHAR(C[i].id.c_str())); V.Look = Looks[i]; V.Tune = Pack(Tunes[i]); } UGameplayStatics::SaveGameToSlot(S, TEXT("Driftr"), 0); }

// ---------------------------------------------------------------- Online
static std::string Utf(const FString& T) { return std::string(TCHAR_TO_UTF8(*T)); }
static FString Str(const std::string& T) { return FString(UTF8_TO_TCHAR(T.c_str())); }
static TArray<int32*> LookParts(FCarLook& L) { return { &L.Paint, &L.Paint2, &L.Livery, &L.Finish, &L.Kit, &L.Wing, &L.Hood, &L.Wheel, &L.Rim, &L.Smoke, &L.Under, &L.Banner, &L.Sticker }; }
drift::net::Identity UDriftGameInstance::Me() const { drift::net::Identity I; I.name = Utf(S->NetName); I.car = S->Car; FCarLook L = Looks[S->Car]; const auto P = LookParts(L); for (int32 i = 0; i < 13; ++i) I.look[i] = uint8(*P[i]); return I; }
void UDriftGameInstance::Tell(const FString& T, const FLinearColor& C) { Chat.Add({ T, C, FPlatformTime::Seconds() }); if (Chat.Num() > 9) Chat.RemoveAt(0); }
void UDriftGameInstance::Join(const FString& Addr, const FString& Code) { Net.Leave(); NetError.Reset(); MapSeen = RaceSeen = 0; bRace = false; Chat.Reset(); LobbyCode.Reset(); Net.Join(Utf(Addr), Utf(Code), Me()); }
void UDriftGameInstance::ToHall() { FString A = S->LobbyServer; FParse::Value(FCommandLine::Get(), TEXT("dserver="), A); Hall.Start(Utf(A)); }
void UDriftGameInstance::Enter(const drift::net::Lobby& L) { FString A = S->LobbyServer; FParse::Value(FCommandLine::Get(), TEXT("dserver="), A); const FString Cd = L.id == drift::net::NewLobby ? S->HostCode : L.code ? S->NetCode : FString(); Quit(); NetError.Reset(); Chat.Reset(); LobbyCode = Cd; Net.Join(Utf(A), Utf(Cd), Me(), 0, L); }
void UDriftGameInstance::Create() { drift::net::Lobby L; L.id = drift::net::NewLobby; L.name = Utf(S->LobbyName.TrimStartAndEnd()); L.place = S->Place; L.mood = S->Mood; L.max = S->HostMax + 1; L.collide = S->bHostHit; L.traffic = S->bHostTraffic; Enter(L); }
void UDriftGameInstance::Host()
{
	Quit(); NetError.Reset(); Chat.Reset(); FString Exe; for (const FString& D : { FPaths::RootDir(), FPaths::ProjectDir() / TEXT(".."), FPaths::ProjectDir() / TEXT("Build/Windows"), FString(FPlatformProcess::BaseDir()) }) { const FString F = FPaths::ConvertRelativePathToFull(D / TEXT("DriftrServer.exe")); if (FPaths::FileExists(F)) { Exe = F; break; } }
	if (Exe.IsEmpty()) { NetError = TEXT("DriftrServer.exe is missing. It belongs next to Driftr.exe"); return; }
	int32 Port = 0; for (int32 p = drift::net::DefaultPort; p < drift::net::DefaultPort + 4 && !Port; ++p) { drift::net::Socket K; if (K.Open(uint16(p))) Port = p; } if (!Port) { NetError = TEXT("Ports 7777 to 7780 are all in use"); return; }
	static_assert(NumPlaces == drift::net::NumMaps); const FString Pl = Str(drift::net::PlaceIds[S->Place]); static_assert(NumMoods == drift::net::NumSkies); const FString Md = Str(drift::net::MoodIds[S->Mood]); auto Safe = [](const FString& T) { FString R; for (TCHAR c : T) if (c != '"' && c != '\\') R.AppendChar(c); return R; };
	const uint64 Key = drift::net::RandomBits() | 1; const FString Args = FString::Printf(TEXT("-single -port=%d -max=%d -map=%s -mood=%s -collisions=%s -traffic=%s -admin=%llu -parent=%u \"-name=%s\" \"-code=%s\""), Port, S->HostMax + 1, *Pl, *Md, S->bHostHit ? TEXT("true") : TEXT("false"), S->bHostTraffic ? TEXT("true") : TEXT("false"), Key, FPlatformProcess::GetCurrentProcessId(), *Safe(S->NetName + TEXT("'s game")), *Safe(S->HostCode));
	void* Rd = nullptr; FPlatformProcess::CreatePipe(Rd, ToServer, true); Server = FPlatformProcess::CreateProc(*Exe, *Args, false, true, true, nullptr, 0, *FPaths::GetPath(Exe), nullptr, Rd); FPlatformProcess::ClosePipe(Rd, nullptr);
	if (!Server.IsValid()) { StopServer(); NetError = TEXT("Windows would not start DriftrServer.exe"); return; } HostPort = Port; MapSeen = RaceSeen = 0; bRace = false; Net.Join("127.0.0.1:" + std::to_string(Port), "", Me(), Key);
}
void UDriftGameInstance::StopServer()
{
	if (Server.IsValid()) { if (ToServer) FPlatformProcess::WritePipe(ToServer, TEXT("quit")); for (int32 i = 0; i < 40 && FPlatformProcess::IsProcRunning(Server); ++i) FPlatformProcess::Sleep(.025f); if (FPlatformProcess::IsProcRunning(Server)) FPlatformProcess::TerminateProc(Server); FPlatformProcess::CloseProc(Server); Server.Reset(); }
	if (ToServer) { FPlatformProcess::ClosePipe(nullptr, ToServer); ToServer = nullptr; } HostPort = 0;
}
void UDriftGameInstance::Quit() { Net.Leave(); LobbyCode.Reset(); StopServer(); MapSeen = RaceSeen = 0; bRace = false; }
void UDriftGameInstance::Shutdown() { FTSTicker::GetCoreTicker().RemoveTicker(Pump); FWheelDevice::Get().Close(); Quit(); Super::Shutdown(); }
bool UDriftViewport::InputChar(FViewport* V, int32 Id, TCHAR C) { if (ADriftPC* P = GetWorld() ? Cast<ADriftPC>(GetWorld()->GetFirstPlayerController()) : nullptr; P && P->Edit) { P->TypeChar(C); return true; } return Super::InputChar(V, Id, C); }
void ADriftPC::TypeChar(TCHAR C)
{
	if (!Edit) return; if (C == 27) { *Edit = EditWas; StopEdit(); return; } if (C == '\r' || C == '\n') { const bool Ch = bChat; StopEdit(); if (Ch) { GI()->Net.Say(Utf(ChatBuf)); ChatBuf.Reset(); } else GI()->Save(); return; } if (C == 8) { if (Edit->Len()) Edit->LeftChopInline(1); return; }
	FString In; if (C == 22) FPlatformApplicationMisc::ClipboardPaste(In); else In.AppendChar(C); for (TCHAR c : In) if (Edit->Len() < EditMost && ((c >= 32 && c < 127) || (c >= 0xA1 && c <= 0x24F) || (c >= 0x370 && c <= 0x52F))) Edit->AppendChar(c);
}
// Everybody else's car: built when they join or change it, gone when they leave
void ADriftPC::SyncCars()
{
	auto& N = GI()->Net; bool Ch = false;
	for (int32 i = 0; i < 12; ++i)
	{
		const auto& P = N.peer[i]; if (!P.used || i == N.me) { if (Others[i]) { Others[i]->Destroy(); Others[i] = nullptr; Ch = true; } OthersRev[i] = 0; continue; } if (Others[i]) Others[i]->Volume = GI()->S->VolCar; if (OthersRev[i] == P.rev) continue; OthersRev[i] = P.rev; const auto& C = drift::Catalogue(); const int32 c = FMath::Clamp(P.who.car, 0, int32(C.size()) - 1); FCarLook L; const auto Pt = LookParts(L); for (int32 k = 0; k < 13; ++k) *Pt[k] = P.who.look[k]; ClampLook(L);
		if (!Others[i]) { ADriftCar* A = GetWorld()->SpawnActor<ADriftCar>(); A->InitPeer(i); A->Init(World, Car->Fx()); Others[i] = A; Car->AddTickPrerequisiteActor(A); Ch = true; } Others[i]->Configure(C[c], DefaultTune(C[c]), L);
	}
	if (Ch) { World->Others.Reset(); for (auto& A : Others) if (A) World->Others.Add(A); }
}
void ADriftPC::NetTick(float Dt)
{
	UDriftGameInstance* G = GI(); auto& N = G->Net; using St = drift::net::Client::State; const FLinearColor Or(1, .56f, .16f), Gy(.60f, .64f, .70f);
	{ static bool bAuto = false; if (!bAuto && ScreenT > 1) { bAuto = true; FString Q; if (FParse::Value(FCommandLine::Get(), TEXT("dnetname="), Q)) G->S->NetName = Q; if (FParse::Param(FCommandLine::Get(), TEXT("dhost"))) G->Host(); else if (FParse::Value(FCommandLine::Get(), TEXT("djoin="), Q)) G->Join(Q, FString()); else if (FParse::Param(FCommandLine::Get(), TEXT("dlobby"))) { FParse::Value(FCommandLine::Get(), TEXT("dcode="), G->S->HostCode); G->Create(); } } } // -dhost, -djoin=address and -dlobby with -dserver=address skip the menus in tests
	if (N.st == St::Failed)
	{
		G->NetError = Str(N.error); if (G->Hosting() && !G->MapSeen) G->NetError = TEXT("The server did not answer. Windows may have blocked DriftrServer.exe"); const bool Was = G->MapSeen > 0; UE_LOG(LogTemp, Display, TEXT("DRIFTR net lost: %s"), *G->NetError); G->Quit(); if (Was) { G->bGoPlay = false; G->Open = EScreen::Online; UGameplayStatics::OpenLevel(this, TEXT("/Game/Maps/Main")); }
		return;
	}
	if (NetMenu(Screen) && !Edit)
	{
		FString Sg = FString::FromInt(int32(G->Hall.st)); for (const auto& F : G->Find.found) Sg += Str(F.at.Str() + F.name) + FString::Printf(TEXT("%d%d%d|"), F.players, F.place, F.max); for (const auto& L : G->Hall.lobbies) Sg += FString::Printf(TEXT("%u %d %d %d %d|"), L.id, L.players, L.place, L.code, L.racing);
		if (Sg != NetSig) { NetSig = Sg; const FRow Old = Rows.IsValidIndex(Sel) ? Rows[Sel] : FRow(); const int32 Se = Sel; BuildRows(); const int32 At = Rows.IndexOfByPredicate([&](const FRow& R) { return !R.bHead && R.Id == Old.Id && (Old.Id || R.Label == Old.Label); }); Sel = At >= 0 ? At : FMath::Min(Se, Rows.Num() - 1); while (Sel > 0 && Rows[Sel].bHead) --Sel; } // the same lobby stays chosen when others come and go
	}
	if (!N.Online()) return;
	for (const auto& W : N.news)
	{
		const bool Known = W.id >= 0 && W.id < 12 && N.peer[W.id].used; const FString Who = Known ? Str(N.peer[W.id].who.name) : Str(W.text); using T = drift::net::News;
		switch (W.type)
		{
		case T::Joined: if (W.id != N.me) G->Tell(Who + TEXT(" is here"), Gy); break; case T::Left: G->Tell(Str(W.text) + TEXT(" left"), Gy); break; case T::Said: G->Tell((W.id < 0 ? FString(TEXT("SERVER")) : Who) + TEXT(":  ") + Str(W.text)); UE_LOG(LogTemp, Display, TEXT("DRIFTR net chat %s"), *Str(W.text)); break;
		case T::NewLeader: if (W.id == N.me && !G->Hosting()) G->Tell(TEXT("You lead now: ESC to pick the map and start races"), Or); break;
		case T::Rules: G->Tell(FString::Printf(TEXT("Collisions %s, traffic %s"), N.collide ? TEXT("on") : TEXT("off"), N.traffic ? TEXT("on") : TEXT("off")), Gy); break;
		case T::Bumped: if (Car && G->MapSeen == N.mapNo) Car->Knocked(W); break;
		case T::Finished: { const int32 Ps = int32(N.race.done.size()); G->Tell(FString::Printf(TEXT("%s finished in %d:%05.2f"), *Str(W.text), int32(W.a / 60), FMath::Fmod(W.a, 60.)), Or); (void)Ps; break; }
		case T::RaceOver: if (G->bRace) Popups.Add({ FString(), TEXT("RACE OVER"), FLinearColor::White, 0, 2.5f, 1.2f }); G->bRace = false; Countdown = 0; break; default: break;
		}
	}
	N.news.clear();
	if (N.mapNo && G->MapSeen != N.mapNo) { UE_LOG(LogTemp, Display, TEXT("DRIFTR net map %d place %d mood %d"), N.mapNo, N.place, N.mood); G->MapSeen = N.mapNo; G->bRace = false; G->Find.Stop(); G->Hall.Stop(); G->bGoPlay = true; G->Save(); UGameplayStatics::OpenLevel(this, TEXT("/Game/Maps/Main")); return; }
	// The leader only has to pick a map. It waits a moment, so that passing by the others does not load each of them
	if (MapGo > 0 && (MapGo -= Dt) <= 0 && (RoomPlace != N.place || RoomMood != N.mood)) TravelAll();
	if (MapWait > 0 && (MapWait -= Dt) <= 0) G->Tell(TEXT("The server did not change the map. Try again"), Or);
	if (!World->Net || !Car) return; SyncCars();
	// A race puts everybody on the grid, whatever they were doing
	if (N.race.on && N.race.no != G->RaceSeen) { G->RaceSeen = N.race.no; int32 Slot = -1; for (size_t i = 0; i < N.race.grid.size(); ++i) if (N.race.grid[i] == N.me) Slot = int32(i); if (Slot >= 0 && N.ServerNow(drift::net::Now()) < N.race.startMs * .001 + 1) { G->bRace = true; if (Screen != EScreen::Playing) Go(EScreen::Playing); StartRun(); Car->PlaceGrid(Slot); UE_LOG(LogTemp, Display, TEXT("DRIFTR net race %d slot %d"), N.race.no, Slot); } }
	// Nothing stops for the others while this player is in a menu, so the car rolls to a halt
	if (Screen != EScreen::Playing && !Car->bAI) { Car->In = drift::Input(); if (Car->Sim.Speed() > 4) Car->In.brake = .5; else Car->In.handbrake = 1; }
	if (Screen == EScreen::Room) { FString Sg = FString::Printf(TEXT("%d %d %d %d"), N.leader, N.race.on, N.collide, N.traffic); for (int32 i = 0; i < 12; ++i) if (N.peer[i].used) Sg += FString::Printf(TEXT("|%d%s"), i, *Str(N.peer[i].who.name)); if (Sg != NetSig && !Edit) { NetSig = Sg; const int32 Se = Sel; BuildRows(); Sel = FMath::Min(Se, Rows.Num() - 1); while (Sel > 0 && Rows[Sel].bHead) --Sel; } }
	static const bool bTele = FParse::Param(FCommandLine::Get(), TEXT("dtele")); static float Tt = 0; if (bTele && (Tt -= Dt) <= 0) { Tt = 1; FString L; for (const auto& A : Others) if (A) L += FString::Printf(TEXT(" [%d %s %.1f,%.1f,%.1f v%.0f d%.1f]"), A->Peer, A->Seen() ? TEXT("on") : TEXT("off"), A->Sim.pos.x, A->Sim.pos.y, A->Sim.pos.z, A->Sim.Speed() * 3.6, (A->Sim.pos - Car->Sim.pos).Len()); UE_LOG(LogTemp, Display, TEXT("DRIFTR net me=%d lead=%d ping=%.0f t=%.2f at %.1f,%.1f v%.0f hits%d race=%d cd=%.1f run=%.1f traffic=%d%s"), N.me, N.leader, N.rtt * 1000, N.ServerNow(drift::net::Now()), Car->Sim.pos.x, Car->Sim.pos.y, Car->Sim.Speed() * 3.6, Car->Hits(), G->bRace, Countdown, RunTime, int32(std::count_if(World->Traffic.cars.begin(), World->Traffic.cars.end(), [](const drift::TrafficCar& c) { return c.on; })), *L); }
}

ADriftGameMode::ADriftGameMode() { DefaultPawnClass = nullptr; PlayerControllerClass = ADriftPC::StaticClass(); }
void ADriftGameMode::StartPlay()
{
	Super::StartPlay(); UDriftGameInstance* G = GetGameInstance<UDriftGameInstance>(); int32 P = G->S->Place, M = G->S->Mood; FParse::Value(FCommandLine::Get(), TEXT("dplace="), P); FParse::Value(FCommandLine::Get(), TEXT("dmood="), M); FParse::Value(FCommandLine::Get(), TEXT("dcar="), G->S->Car); if (TourEnd < 0) { FString Tr; TourEnd = 0; if (FParse::Value(FCommandLine::Get(), TEXT("dmaps="), Tr)) { FString A, B; if (Tr.Split(TEXT("-"), &A, &B)) { TourAt = FCString::Atoi(*A); TourEnd = FCString::Atoi(*B); } } } if (TourAt >= 0) { P = TourAt / NumMoods; M = TourAt % NumMoods; } const bool On = G->Net.Online(); if (On) { P = G->Net.place; M = G->Net.mood; } P = FMath::Clamp(P, 0, NumPlaces - 1); M = FMath::Clamp(M, 0, NumMoods - 1); if (!On) { G->S->Place = P; G->S->Mood = M; } G->S->Car = FMath::Clamp(G->S->Car, 0, int32(drift::Catalogue().size()) - 1);
	World = GetWorld()->SpawnActor<ADriftWorld>(); World->Net = On ? &G->Net : nullptr; World->Build(EPlace(P), EMood(M)); FX = GetWorld()->SpawnActor<ADriftFX>(); FX->Init(World->Mood, World->Snowy()); Car = GetWorld()->SpawnActor<ADriftCar>(); Car->Init(World, FX); if (ADriftPC* C = Cast<ADriftPC>(GetWorld()->GetFirstPlayerController())) C->Attach(World, Car);
}

ADriftPC::ADriftPC() { PrimaryActorTick.bCanEverTick = true; PrimaryActorTick.TickGroup = TG_PrePhysics; bShowMouseCursor = true; }
UDriftGameInstance* ADriftPC::GI() const { return GetGameInstance<UDriftGameInstance>(); }
void ADriftPC::BeginPlay()
{
	Super::BeginPlay(); if (UGameViewportClient* V = GetWorld()->GetGameViewport()) { UI = SNew(SDriftUI).PC(this); V->AddViewportWidgetContent(UI.ToSharedRef(), 10); } SetInputMode(FInputModeGameOnly().SetConsumeCaptureMouseDown(false));
	FParse::Value(FCommandLine::Get(), TEXT("dshots="), Demo, false); if (!Demo.IsEmpty()) { TArray<FString> A; Demo.ParseIntoArray(A, TEXT(";")); for (const FString& X : A) { FString L, R; if (X.Split(TEXT(":"), &L, &R)) ShotList.Add({ FCString::Atof(*L), FCString::Atoi(*R) }); } }
}
void ADriftPC::EndPlay(const EEndPlayReason::Type R) { if (UI.IsValid() && GetWorld() && GetWorld()->GetGameViewport()) GetWorld()->GetGameViewport()->RemoveViewportWidgetContent(UI.ToSharedRef()); UI.Reset(); Super::EndPlay(R); }
void ADriftPC::Attach(ADriftWorld* W, ADriftCar* C)
{
	World = W; Car = C; Possess(C); ApplySettings(); ApplyCar(true); Car->Place(World->Start, World->StartYaw); UDriftGameInstance* G = GI(); PlayMusic();
	int32 Sc = -1; FParse::Value(FCommandLine::Get(), TEXT("dscreen="), Sc); if (Sc >= 0 && !World->Net) { Go(EScreen(Sc)); if (Sc == int32(EScreen::Playing)) StartRun(); } else if (G->bGoPlay) { G->bGoPlay = false; Go(EScreen::Playing); StartRun(); } else Go(G->Open);
}
void ADriftPC::PlayMusic() { const bool Pl = Screen == EScreen::Playing || GI()->bGoPlay; USoundWave* W = LoadObject<USoundWave>(nullptr, Pl ? TEXT("/Game/Gen/S_NightRun.S_NightRun") : TEXT("/Game/Gen/S_InkGarage.S_InkGarage")); if (Music && Music->GetSound() == W) { Music->SetVolumeMultiplier(FMath::Max(.0001f, GI()->S->VolMusic)); return; } if (Music) Music->Stop(); Music = W ? UGameplayStatics::SpawnSound2D(this, W, FMath::Max(.0001f, GI()->S->VolMusic)) : nullptr; }
void ADriftPC::ApplyCar(bool bMesh) { UDriftGameInstance* G = GI(); const int32 c = G->S->Car; Car->Configure(drift::Catalogue()[c], G->Tunes[c], G->Looks[c], bMesh); }
void ADriftPC::ApplySettings()
{
	UDriftSave* S = GI()->S; drift::Assists& A = Car->Sim.assists; drift::SetAssistLevel(A, Car->bAI ? 2 : S->Assist); A.autoGears = Car->bAI || S->bAuto; A.direct = false; ApplyGraphics(S->Gfx); Car->SetQuality(S->Gfx); FpsNow = -1;
	Car->Audio->Gain = (Screen == EScreen::Playing ? 1.f : .35f) * S->VolCar; if (Music) Music->SetVolumeMultiplier(FMath::Max(.0001f, S->VolMusic));
}
void ADriftPC::Go(EScreen S)
{
	const EScreen Was = Screen; const bool Sub = S == EScreen::Wheel || Was == EScreen::Wheel, Mid = Sub ? GI()->Open == EScreen::Paused || GI()->Open == EScreen::Room : Was == EScreen::Paused || Was == EScreen::Room; Screen = S; BindSlot = -1; Sel = Scroll = 0; ScreenT = 0; const bool Gar = S == EScreen::Garage || S == EScreen::Tune, Att = S == EScreen::Title || S == EScreen::Main || S == EScreen::Drive || NetMenu(S) || ((S == EScreen::Settings || S == EScreen::Wheel) && !Mid); StopEdit(); KickAsk = -1; if (S == EScreen::Room && MapGo <= 0) { RoomPlace = GI()->Net.place; RoomMood = GI()->Net.mood; } if (S == EScreen::Direct) GI()->Find.Start(); else GI()->Find.Stop(); if (S == EScreen::Online) GI()->ToHall(); else GI()->Hall.Stop();
	if (Gar) { if (!Car->bFrozen || Car->bAI) Car->Place(World->Start, World->StartYaw); Car->bAI = false; Car->bFrozen = true; Car->Cam = ECam::Orbit; Car->OrbitYaw = FMath::RadiansToDegrees(World->StartYaw) + 38; Car->OrbitSide = -165; Car->OrbitDist = 720; { FString Q; if (FParse::Value(FCommandLine::Get(), TEXT("dorbit="), Q, false)) { TArray<FString> F; Q.ParseIntoArray(F, TEXT(",")); if (F.Num() > 2) { Car->OrbitYaw = FMath::RadiansToDegrees(World->StartYaw) + FCString::Atod(*F[0]); Car->OrbitPitch = FCString::Atod(*F[1]); Car->OrbitDist = FCString::Atod(*F[2]); Car->OrbitSide = 0; } } } Car->In = drift::Input(); }
	else if (Att) { if (Car->bFrozen || !Car->bAI) Car->Place(World->Start, World->StartYaw); Car->bFrozen = false; Car->bAI = true; Car->Cam = ECam::Director; Car->AI.aggression = World->AiPace(); Car->OrbitSide = 0; }
	else if (S == EScreen::Playing) { Car->bFrozen = false; Car->bAI = false; Car->Cam = ECam(GI()->S->Cam); Car->OrbitSide = 0; }
	else Car->bFrozen = !World->Net;
	if (Sub) {} else if (S == EScreen::Settings && (Was == EScreen::Paused || Was == EScreen::Room)) GI()->Open = Was; else GI()->Open = EScreen::Main;
	bShowMouseCursor = S != EScreen::Playing; LookIdle = 9; if (S == EScreen::Playing) SetInputMode(FInputModeGameOnly().SetConsumeCaptureMouseDown(false)); else SetInputMode(FInputModeGameAndUI().SetHideCursorDuringCapture(false).SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock));
	if (S == EScreen::Drive && !MapTex.Num()) for (int32 i = 0; i < NumPlaces * NumMoods; ++i) MapTex.Add(LoadObject<UTexture2D>(nullptr, *FString::Printf(TEXT("/Game/Gen/T_Map_%d_%d.T_Map_%d_%d"), i / NumMoods, i % NumMoods, i / NumMoods, i % NumMoods), nullptr, LOAD_Quiet | LOAD_NoWarn));
	ApplySettings(); PlayMusic(); BuildRows();
}
void ADriftPC::TravelAll()
{
	MapGo = 0; UDriftGameInstance* G = GI(); if (!G->Net.Lead()) { G->Tell(TEXT("Only the leader can change the map"), FLinearColor(1, .56f, .16f)); return; }
	G->Net.SetMap(RoomPlace, RoomMood); MapWait = 5; G->Tell(FString::Printf(TEXT("Everybody goes to %s"), PlaceNames[RoomPlace]), FLinearColor(1, .56f, .16f));
}
void ADriftPC::Load(bool bPlay) { UDriftGameInstance* G = GI(); G->Save(); G->bGoPlay = bPlay; G->Open = EScreen::Main; UGameplayStatics::OpenLevel(this, TEXT("/Game/Maps/Main")); }
void ADriftPC::StartRun() { if (World->Net) Car->PlaceGrid(GI()->Net.me); else Car->Place(World->Start, World->StartYaw); RaceDist = 0; RaceAt = -1; Car->Score.Reset(); Popups.Reset(); RunTime = 0; Timer = GI()->Mode() == 1 ? 90 : 0; Countdown = GI()->Mode() ? 3.2 : 0; StartS = World->Course.n[World->Course.Nearest(Car->Sim.pos, -1, 0)].s; Car->bFrozen = false; }
void ADriftPC::Finish() { Car->Score.BankNow(); Events(); UDriftGameInstance* G = GI(); FinalScore = Car->Score.total; double& B = G->S->Best.FindOrAdd(G->BestKey()); bNewBest = FinalScore > B && FinalScore > 0; B = FMath::Max(B, FinalScore); G->S->Rep += FinalScore; G->S->LongestDrift = FMath::Max(G->S->LongestDrift, Car->Score.longest); G->Save(); Go(EScreen::Results); }

void ADriftPC::BuildRows()
{
	Rows.Reset(); UDriftGameInstance* G = GI(); UDriftSave* S = G->S; ADriftPC* T = this;
	auto Btn = [&](const TCHAR* L, const TCHAR* H, TFunction<void()> A) { FRow R; R.Label = L; R.Hint = H; R.Act = A; Rows.Add(R); };
	auto Pick = [&](const TCHAR* L, const TCHAR* H, int32* V, int32 N, TFunction<FString(int32)> Nm, TFunction<void()> Ch) { FRow R; R.Label = L; R.Hint = H; R.Val = [V, Nm] { return Nm(*V); }; R.Adj = [V, N, Ch](int32 d) { *V = (*V + d + N) % N; Ch(); }; Rows.Add(R); };
	auto Head = [&](const TCHAR* L) { FRow R; R.Label = L; R.bHead = true; Rows.Add(R); };
	switch (Screen)
	{
	case EScreen::Main:
		Btn(TEXT("DRIVE"), TEXT("走る"), [T] { T->Go(EScreen::Drive); }); Btn(TEXT("ONLINE"), TEXT(""), [T] { T->Go(EScreen::Online); }); Btn(TEXT("GARAGE"), TEXT("車庫"), [T] { T->Go(EScreen::Garage); }); Btn(TEXT("TUNING"), TEXT("調整"), [T] { T->Go(EScreen::Tune); }); Btn(TEXT("SETTINGS"), TEXT("設定"), [T] { T->Go(EScreen::Settings); }); if (!bWeb) Btn(TEXT("QUIT"), TEXT("終了"), [T] { T->GI()->Save(); T->ConsoleCommand(TEXT("quit")); }); break;
	case EScreen::Drive:
		Pick(TEXT("PLACE"), TEXT("Where to drive"), &S->Place, NumPlaces, [](int32 i) { return FString(PlaceNames[i]); }, [] {}); Pick(TEXT("MOOD"), TEXT("Light, weather and grip"), &S->Mood, NumMoods, [S](int32 i) { return FString(MoodName(S->Place, i)); }, [] {}); Pick(TEXT("MODE"), TEXT("Free: no limits.  Attack: 90 seconds.  Run: one pass of the course"), &S->Mode, 3, [](int32 i) { return ModeNames[i]; }, [] {});
		Pick(TEXT("CAR"), TEXT("Every car is yours from the start"), &S->Car, int32(drift::Catalogue().size()), [](int32 i) { return FString(UTF8_TO_TCHAR(drift::Catalogue()[i].name.c_str())); }, [T] { T->ApplyCar(true); }); Btn(TEXT("START ENGINE"), TEXT("発進"), [T] { T->Load(true); }); Btn(TEXT("BACK"), TEXT("戻る"), [T] { T->Go(EScreen::Main); }); break;
	case EScreen::Online: case EScreen::Lobby: case EScreen::Direct:
	{
		auto Text = [&](const TCHAR* L, const TCHAR* H, FString* V, int32 Most, const TCHAR* Empty) { FRow R; R.Label = L; R.Hint = H; R.Edit = V; R.Most = Most; const FString E = Empty; R.Val = [T, V, E] { return T->Edit == V ? *V + (FMath::Fmod(FPlatformTime::Seconds(), 1.) < .5 ? TEXT("|") : TEXT(" ")) : V->IsEmpty() ? E : *V; }; Rows.Add(R); }; auto Flag = [&](const TCHAR* L, const TCHAR* H, bool* V) { FRow R; R.Label = L; R.Hint = H; R.Val = [V] { return FString(*V ? TEXT("ON") : TEXT("OFF")); }; R.Adj = [V](int32) { *V = !*V; }; Rows.Add(R); };
		auto Nm = [G, S] { if (S->NetName.TrimStartAndEnd().IsEmpty()) S->NetName = TEXT("DRIVER"); G->Save(); }; auto Free = [G] { return !G->Net.Busy() && !G->Net.Online(); };
		auto Rules = [&](const TCHAR* Code) // what both a lobby and a game of your own need to know
		{
			Pick(TEXT("PLACE"), TEXT("You can change the map later without anybody leaving"), &S->Place, NumPlaces, [](int32 i) { return FString(PlaceNames[i]); }, [] {}); Pick(TEXT("MOOD"), TEXT("Light, weather and grip"), &S->Mood, NumMoods, [S](int32 i) { return FString(MoodName(S->Place, i)); }, [] {}); Pick(TEXT("PLAYERS"), TEXT("The most that can join, you included"), &S->HostMax, 12, [](int32 i) { return FString::FromInt(i + 1); }, [S] { if (S->HostMax == 0) S->HostMax = 1; });
			Flag(TEXT("COLLISIONS"), TEXT("OFF lets players drive through each other"), &S->bHostHit); Flag(TEXT("TRAFFIC"), TEXT("On the expressway, the same cars for everybody"), &S->bHostTraffic); Text(TEXT("JOIN CODE"), Code, &S->HostCode, 12, TEXT("NONE"));
		};
		if (Screen == EScreen::Lobby)
		{
			Text(TEXT("LOBBY NAME"), TEXT("What the others see in the list"), &S->LobbyName, 24, TEXT("YOUR NAME'S LOBBY")); Rules(TEXT("Leave it empty to let anybody in.  Friends need it to join.  Do not use a real password"));
			Btn(TEXT("OPEN THE LOBBY"), TEXT("GO"), [G, Nm, Free] { if (Free()) { Nm(); G->Create(); } }); Btn(TEXT("BACK"), TEXT("戻る"), [T, G] { G->Quit(); G->NetError.Reset(); G->Save(); T->Go(EScreen::Online); }); break;
		}
		if (Screen == EScreen::Direct)
		{
			Head(TEXT("HOST ON THIS COMPUTER")); Rules(TEXT("Leave it empty to let anybody in.  Do not use a real password")); Btn(TEXT("START SERVER"), TEXT("HOST"), [G, Nm, Free] { if (Free()) { Nm(); G->Host(); } });
			Head(TEXT("JOIN A GAME")); Text(TEXT("ADDRESS"), TEXT("Ask the host.  Ctrl+V pastes.  Example: 192.168.1.20 or 83.10.20.30:7777"), &S->NetAddr, 60, TEXT("ENTER TO WRITE")); Text(TEXT("CODE"), TEXT("Only if the host has set one"), &S->NetCode, 12, TEXT("NONE")); Btn(TEXT("CONNECT"), TEXT("JOIN"), [G, S, Nm, Free] { if (!Free()) return; Nm(); if (S->NetAddr.TrimStartAndEnd().IsEmpty()) { G->NetError = TEXT("Write the host's address first"); return; } G->Join(S->NetAddr, S->NetCode); });
			Head(TEXT("ON YOUR NETWORK")); for (const auto& F : G->Find.found) { const FString Ad = Str(F.at.Str()); FRow R; R.Label = Str(F.name); R.Hint = F.sameVersion ? FString::Printf(TEXT("%s  %d/%d%s"), PlaceNames[F.place], F.players, F.max, F.code ? TEXT("  CODE") : TEXT("")) : FString(TEXT("OTHER VERSION")); R.Act = [G, S, Ad, Nm, Free] { if (Free()) { Nm(); G->Join(Ad, S->NetCode); } }; Rows.Add(R); } if (G->Find.found.empty()) Btn(TEXT("SEARCHING"), TEXT("NOTHING YET"), [] {});
			Head(TEXT("LOBBY SERVER")); Text(TEXT("LOBBIES ARE AT"), TEXT("Where the list of lobbies comes from.  Only change this if the server has moved"), &S->LobbyServer, 60, TEXT("NONE"));
			Btn(TEXT("BACK"), TEXT("戻る"), [T, G] { G->Quit(); G->NetError.Reset(); G->Save(); T->Go(EScreen::Online); }); break;
		}
		Text(TEXT("YOUR NAME"), TEXT("Enter to write.  The others see this over your car"), &S->NetName, 16, TEXT("DRIVER")); Text(TEXT("JOIN CODE"), TEXT("Only for lobbies marked CODE.  Ask whoever opened the lobby"), &S->NetCode, 12, TEXT("NONE")); Btn(TEXT("CREATE A LOBBY"), TEXT("YOU LEAD"), [T] { T->GI()->NetError.Reset(); T->Go(EScreen::Lobby); }); if (!bWeb) Btn(TEXT("HOST OR JOIN BY ADDRESS"), TEXT("WITHOUT LOBBIES"), [T] { T->GI()->NetError.Reset(); T->Go(EScreen::Direct); }); Btn(TEXT("BACK"), TEXT("戻る"), [T, G] { G->Quit(); G->NetError.Reset(); G->Save(); T->Go(EScreen::Main); });
		using Hs = drift::net::Hall::State; const auto& Hl = G->Hall; Head(TEXT("OPEN LOBBIES")); for (const auto& L : Hl.lobbies) { FRow R; R.Id = L.id; R.Label = Str(L.name); R.Hint = FString::Printf(TEXT("%s%s%s  %d/%d"), L.code ? TEXT("CODE  ") : TEXT(""), L.racing ? TEXT("RACING  ") : TEXT(""), PlaceNames[L.place], L.players, L.max); R.Act = [G, S, L, Nm, Free] { if (!Free()) return; Nm(); if (L.code && S->NetCode.IsEmpty()) { G->NetError = TEXT("This lobby has a join code. Write it under JOIN CODE first"); return; } G->Enter(L); }; Rows.Add(R); }
		if (Hl.lobbies.empty()) Btn(Hl.st == Hs::Here ? TEXT("NONE RIGHT NOW") : Hl.st == Hs::Silent ? TEXT("THE SERVER DOES NOT ANSWER") : Hl.st == Hs::OtherVersion ? TEXT("THE SERVER HAS ANOTHER VERSION") : TEXT("ASKING THE SERVER"), Hl.st == Hs::Here ? TEXT("CREATE THE FIRST") : Hl.st == Hs::Silent ? TEXT("STILL TRYING") : TEXT(""), [] {}); break;
	}
	case EScreen::Room:
	{
		auto& N = G->Net; Btn(TEXT("BACK TO THE ROAD"), TEXT("ESC"), [T] { T->Go(EScreen::Playing); }); Pick(TEXT("CAR"), TEXT("Swap cars on the spot"), &S->Car, int32(drift::Catalogue().size()), [](int32 i) { return FString(UTF8_TO_TCHAR(drift::Catalogue()[i].name.c_str())); }, [T, G] { T->ApplyCar(true); G->Net.SetWho(G->Me()); });
		if (N.Lead())
		{
			Head(TEXT("YOU LEAD")); if (N.race.on) Btn(TEXT("CALL OFF THE RACE"), TEXT("STOP"), [G] { G->Net.StopRace(); }); else Btn(TEXT("START A RACE"), TEXT("ONE LAP OR PASS"), [G] { G->Net.StartRace(); });
			auto Soon = [T] { T->MapGo = 1.5f; }; Pick(TEXT("PLACE"), TEXT("Takes everybody there after a moment.  Enter goes at once"), &RoomPlace, NumPlaces, [](int32 i) { return FString(PlaceNames[i]); }, Soon); Rows.Last().Act = [T] { if (T->MapGo > 0) T->TravelAll(); }; Pick(TEXT("MOOD"), TEXT("Light, weather and grip, for everybody"), &RoomMood, NumMoods, [T](int32 i) { return FString(MoodName(T->RoomPlace, i)); }, Soon); Rows.Last().Act = [T] { if (T->MapGo > 0) T->TravelAll(); }; Btn(TEXT("GO THERE"), TEXT("EVERYBODY"), [T] { T->TravelAll(); });
			for (int32 k = 0; k < 2; ++k) { FRow R; R.Label = k ? TEXT("TRAFFIC") : TEXT("COLLISIONS"); R.Hint = k ? TEXT("On the expressway, the same cars for everybody") : TEXT("OFF lets players drive through each other"); R.Val = [G, k] { return FString((k ? G->Net.traffic : G->Net.collide) ? TEXT("ON") : TEXT("OFF")); }; R.Adj = [G, k](int32) { auto& M = G->Net; M.SetRules(k ? M.collide : !M.collide, k ? !M.traffic : M.traffic); }; Rows.Add(R); }
		}
		else { const bool Kn = N.leader >= 0 && N.peer[N.leader].used; FRow R; R.Label = TEXT("PLACE"); R.Hint = Kn ? Str(N.peer[N.leader].who.name) + TEXT(" leads and picks the map") : FString(TEXT("The leader picks the map")); R.Val = [G] { return FString(PlaceNames[G->Net.place]); }; Rows.Add(R); }
		Head(TEXT("PLAYERS")); for (int32 i = 0; i < 12; ++i) if (N.peer[i].used) { const FString W = Str(N.peer[i].who.name); const bool Can = N.Lead() && i != N.me; Btn(*W, i == N.me ? TEXT("YOU") : (Can ? (KickAsk == i ? TEXT("AGAIN TO REMOVE") : TEXT("REMOVE")) : (i == N.leader ? TEXT("LEADER") : TEXT(""))), [T, G, i, Can] { if (!Can) return; if (T->KickAsk == i) { G->Net.Kick(i); T->KickAsk = -1; } else { T->KickAsk = i; T->NetSig.Reset(); } }); }
		Btn(TEXT("SETTINGS"), TEXT("設定"), [T] { T->Go(EScreen::Settings); }); Btn(G->Hosting() ? TEXT("CLOSE THE SERVER") : TEXT("LEAVE THE GAME"), TEXT("戻る"), [T, G] { G->Quit(); T->Load(false); }); break;
	}
	case EScreen::Garage:
	{
		FCarLook& L = G->Looks[S->Car]; auto Up = [T] { T->ApplyCar(true); }; auto Nm = [](const TArray<FString>& A) { return [&A](int32 i) { return A[i]; }; }; auto Cn = [](const TArray<FNamedColor>& A) { return [&A](int32 i) { return FString(A[i].Name); }; };
		Pick(TEXT("CAR"), TEXT("Choose a machine"), &S->Car, int32(drift::Catalogue().size()), [](int32 i) { return FString(UTF8_TO_TCHAR(drift::Catalogue()[i].name.c_str())); }, [T] { T->ApplyCar(true); T->Car->Place(T->World->Start, T->World->StartYaw); const int32 Se = T->Sel; T->BuildRows(); T->Sel = Se; });
		Pick(TEXT("PAINT"), TEXT("Main colour"), &L.Paint, PaintColors().Num(), Cn(PaintColors()), Up); Pick(TEXT("SECOND COLOUR"), TEXT("Used by the livery"), &L.Paint2, PaintColors().Num(), Cn(PaintColors()), Up); Pick(TEXT("LIVERY"), TEXT("Painted patterns"), &L.Livery, LiveryNames.Num(), Nm(LiveryNames), Up); Pick(TEXT("FINISH"), TEXT("How light meets the paint"), &L.Finish, FinishNames.Num(), Nm(FinishNames), Up); Pick(TEXT("BODY KIT"), TEXT("Lips, skirts and bolt-on arches"), &L.Kit, KitNames.Num(), Nm(KitNames), Up); Pick(TEXT("WING"), TEXT("Looks only. Downforce lives in Tuning"), &L.Wing, WingNames.Num(), Nm(WingNames), Up); Pick(TEXT("BONNET"), TEXT("Let the engine breathe"), &L.Hood, HoodNames.Num(), Nm(HoodNames), Up); Pick(TEXT("WHEELS"), TEXT("Six forged styles"), &L.Wheel, WheelNames.Num(), Nm(WheelNames), Up);
		Pick(TEXT("RIM COLOUR"), TEXT("Silver, or match the paint"), &L.Rim, PaintColors().Num() + 1, [](int32 i) { return i ? FString(PaintColors()[i - 1].Name) : FString(TEXT("SILVER")); }, Up); Pick(TEXT("TYRE SMOKE"), TEXT("Colour of the smoke off your tyres"), &L.Smoke, SmokeColors().Num(), Cn(SmokeColors()), Up); Pick(TEXT("UNDERGLOW"), TEXT("Best after dark"), &L.Under, UnderColors().Num(), Cn(UnderColors()), Up); Pick(TEXT("BANNER"), TEXT("Windscreen strip"), &L.Banner, BannerNames.Num(), Nm(BannerNames), Up); Pick(TEXT("STICKER"), TEXT("The red wolf, where you want it"), &L.Sticker, StickerNames.Num(), Nm(StickerNames), Up);
		Btn(TEXT("TUNE THIS CAR"), TEXT("調整"), [T] { T->Go(EScreen::Tune); }); Btn(TEXT("BACK"), TEXT("戻る"), [T] { T->GI()->Save(); T->Go(EScreen::Main); }); break;
	}
	case EScreen::Tune:
	{
		drift::Tune& U = G->Tunes[S->Car]; auto Up = [T] { T->ApplyCar(false); };
		auto Num = [&](const TCHAR* L, const TCHAR* H, double* V, double Lo, double Hi, double St, const TCHAR* Unit, double Mul = 1, int32 Dp = 0) { FRow R; R.Label = L; R.Hint = H; const FString Un = Unit; R.Val = [V, Mul, Dp, Un] { return FString::Printf(TEXT("%.*f%s"), Dp, *V * Mul, *Un); }; R.Adj = [V, Lo, Hi, St, Up](int32 d) { *V = FMath::Clamp(FMath::RoundToDouble((*V + d * St) / St) * St, Lo, Hi); Up(); }; R.Bar = [V, Lo, Hi] { return (*V - Lo) / (Hi - Lo); }; Rows.Add(R); };
		static const TArray<FString> Pn = { TEXT("STREET"), TEXT("DRIFT"), TEXT("TOUGE GRIP"), TEXT("BIG ANGLE"), TEXT("AS DELIVERED") }; static int32 Pi = 0; { FRow R; R.Label = TEXT("PRESET"); R.Hint = TEXT("Left / right to browse, confirm to apply.  Street is the balanced everyday setup"); R.Val = [] { return Pn[Pi]; }; R.Adj = [](int32 d) { Pi = (Pi + d + 5) % 5; }; R.Act = [T, G, S] { G->Tunes[S->Car] = Pi == 4 ? DefaultTune(drift::Catalogue()[S->Car]) : drift::PresetTune(drift::Catalogue()[S->Car], Pi); T->ApplyCar(false); }; Rows.Add(R); }
		Head(TEXT("POWER  動力")); Pick(TEXT("ENGINE STAGE"), TEXT("More of everything, less mercy"), &U.engineStage, 4, [](int32 i) { return FString::Printf(TEXT("STAGE %d"), i); }, Up); if (drift::Catalogue()[S->Car].boostBar > 0) Num(TEXT("BOOST"), TEXT("Turbo pressure. More peak torque, more lag to manage"), &U.boost, .5, 1.6, .05, TEXT("%"), 100); Num(TEXT("FINAL DRIVE"), TEXT("Higher is shorter gearing: easier wheelspin, lower top speed"), &U.finalDrive, .75, 1.35, .01, TEXT("x"), 1, 2); Num(TEXT("WEIGHT"), TEXT("Strip it out or leave the seats in"), &U.weight, .80, 1.10, .01, TEXT("%"), 100);
		Head(TEXT("DRIVELINE  駆動")); { FRow R; R.Label = TEXT("LAYOUT"); R.Hint = TEXT("Drivetrain swap. RWD drifts, AWD claws, FWD needs the handbrake"); int32* V = &U.layout; const int32 Sl = int32(drift::Catalogue()[S->Car].layout); static const TCHAR* Ln[3] = { TEXT("RWD"), TEXT("AWD"), TEXT("FWD") }; R.Val = [V, Sl] { const int32 a = *V < 0 ? Sl : *V; return FString(Ln[a]) + (a == Sl ? TEXT(" (STOCK)") : TEXT(" SWAP")); }; R.Adj = [V, Sl, Up](int32 d) { int32 a = *V < 0 ? Sl : *V; a = (a + d + 3) % 3; *V = a == Sl ? -1 : a; Up(); }; Rows.Add(R); } Num(TEXT("AWD FRONT SHARE"), TEXT("Torque sent forward on AWD. Lower slides more"), &U.frontSplit, .05, .60, .01, TEXT("%"), 100);
		{ FRow R; R.Label = TEXT("DIFFERENTIAL"); R.Hint = TEXT("How the driven wheels share torque. Two-way or welded for drifting"); drift::DiffType* V = &U.diff; static const TCHAR* Dn[5] = { TEXT("OPEN"), TEXT("ONE-WAY"), TEXT("1.5-WAY"), TEXT("TWO-WAY"), TEXT("WELDED") }; R.Val = [V] { return FString(Dn[int32(*V)]); }; R.Adj = [V, Up](int32 d) { *V = drift::DiffType((int32(*V) + d + 5) % 5); Up(); }; Rows.Add(R); } Num(TEXT("DIFF LOCK"), TEXT("Clamp under load. More keeps both rears spinning"), &U.diffLock, .1, 1, .05, TEXT("%"), 100); Num(TEXT("DIFF PRELOAD"), TEXT("Lock that is always there"), &U.diffPreload, 0, 250, 10, TEXT(" Nm"));
		Head(TEXT("SUSPENSION  足回り")); Num(TEXT("SPRINGS FRONT"), TEXT("Stiffer reacts faster and rolls less"), &U.springF, .5, 2, .05, TEXT("%"), 100); Num(TEXT("SPRINGS REAR"), TEXT("Softer rear squats and finds grip"), &U.springR, .5, 2, .05, TEXT("%"), 100); Num(TEXT("DAMPING"), TEXT("Fraction of critical"), &U.damping, .3, 1.1, .02, TEXT("%"), 100); Num(TEXT("REBOUND BIAS"), TEXT("Rebound against bump. Shapes weight transfer"), &U.reboundBias, .8, 2, .05, TEXT("x"), 1, 2); Num(TEXT("ANTI-ROLL FRONT"), TEXT("More adds understeer"), &U.arbF, 0, 2, .1, TEXT("%"), 100); Num(TEXT("ANTI-ROLL REAR"), TEXT("More adds oversteer"), &U.arbR, 0, 2, .1, TEXT("%"), 100); Num(TEXT("RIDE HEIGHT FRONT"), TEXT("Lower centre of gravity, less travel"), &U.rideF, -60, 30, 5, TEXT(" mm")); Num(TEXT("RIDE HEIGHT REAR"), TEXT("Lower centre of gravity, less travel"), &U.rideR, -60, 30, 5, TEXT(" mm"));
		Head(TEXT("GEOMETRY  角度")); Num(TEXT("STEERING LOCK"), TEXT("Angle kit. More lock saves bigger slides"), &U.steerLock, 30, 65, 1, TEXT("°")); Num(TEXT("CAMBER FRONT"), TEXT("Negative keeps the outside tyre flat at angle"), &U.camberF, -9, 1, .5, TEXT("°"), 1, 1); Num(TEXT("CAMBER REAR"), TEXT("Near zero for drive, negative for style"), &U.camberR, -9, 1, .5, TEXT("°"), 1, 1); Num(TEXT("TOE FRONT"), TEXT("Out sharpens turn-in"), &U.toeF, -.6, .6, .05, TEXT("°"), 1, 2); Num(TEXT("TOE REAR"), TEXT("In adds stability"), &U.toeR, -.6, .6, .05, TEXT("°"), 1, 2); Num(TEXT("CASTER"), TEXT("More self-steer into the slide"), &U.caster, 2, 11, .5, TEXT("°"), 1, 1);
		Head(TEXT("TYRES & BRAKES  制動")); auto Cm = [](int32 i) { return FString(UTF8_TO_TCHAR(drift::Compounds()[i].name)); }; Pick(TEXT("COMPOUND FRONT"), TEXT("Grippy fronts pull the car through the drift"), &U.compoundF, 4, Cm, Up); Pick(TEXT("COMPOUND REAR"), TEXT("Harder rears slide and smoke more"), &U.compoundR, 4, Cm, Up); Num(TEXT("PRESSURE FRONT"), TEXT("Affects stiffness and grip"), &U.psiF, 18, 50, 1, TEXT(" psi")); Num(TEXT("PRESSURE REAR"), TEXT("High pressure slides sooner"), &U.psiR, 18, 50, 1, TEXT(" psi")); Num(TEXT("BRAKE BIAS"), TEXT("Share to the front axle"), &U.brakeBias, .4, .8, .01, TEXT("%"), 100); Num(TEXT("HANDBRAKE"), TEXT("Rear lock strength"), &U.handbrake, .5, 1.6, .05, TEXT("%"), 100); Num(TEXT("REAR DOWNFORCE"), TEXT("Wing angle. Stability at speed, less slide"), &U.wing, 0, 1, .05, TEXT("%"), 100);
		Btn(TEXT("BACK"), TEXT("戻る"), [T] { T->GI()->Save(); T->Go(EScreen::Main); }); break;
	}
	case EScreen::Settings:
	{
		auto Ap = [T] { T->ApplySettings(); }; auto Flag = [&](const TCHAR* L, const TCHAR* H, bool* V, const TCHAR* A, const TCHAR* B) { FRow R; R.Label = L; R.Hint = H; const FString a = A, b = B; R.Val = [V, a, b] { return *V ? a : b; }; R.Adj = [V, Ap](int32) { *V = !*V; Ap(); }; Rows.Add(R); }; auto Vol = [&](const TCHAR* L, float* V) { FRow R; R.Label = L; R.Hint = TEXT("音量"); R.Val = [V] { return FString::Printf(TEXT("%.0f"), *V * 100); }; R.Adj = [V, Ap](int32 d) { *V = FMath::Clamp(FMath::RoundToFloat(*V * 20 + d) / 20, 0.f, 1.f); Ap(); }; R.Bar = [V] { return double(*V); }; Rows.Add(R); };
		Pick(TEXT("DRIVING ASSIST"), TEXT("Street: planted, drifts only on handbrake, clutch kick or brake flick.  Sport: power-over works.  Simulation: no aids"), &S->Assist, 3, [](int32 i) { return AssistNames[i]; }, Ap); Flag(TEXT("GEARBOX"), TEXT("Manual uses Q / E or X / B"), &S->bAuto, TEXT("AUTOMATIC"), TEXT("MANUAL")); Pick(TEXT("CAMERA"), TEXT("C or Y switches while driving.  V jumps to first person and back"), &S->Cam, 5, [](int32 i) { return CamNames[i]; }, Ap); { FRow R; R.Label = TEXT("MOUSE CAMERA"); R.Hint = TEXT("How far the view turns when you move the mouse while driving.  0 switches it off"); float* V = &S->MouseLook; R.Val = [V] { return *V < .01f ? FString(TEXT("OFF")) : FString::Printf(TEXT("%.0f"), *V * 100); }; R.Adj = [V](int32 d) { *V = FMath::Clamp(FMath::RoundToFloat(*V * 10 + d) / 10, 0.f, 2.f); }; R.Bar = [V] { return double(*V) / 2; }; Rows.Add(R); } Flag(TEXT("MOUSE UP / DOWN"), TEXT("Which way the view tilts"), &S->bMouseInv, TEXT("INVERTED"), TEXT("NORMAL")); Pick(TEXT("GRAPHICS"), TEXT("Low is the lightest on the graphics card.  High has the sharpest picture and shadows"), &S->Gfx, 3, [](int32 i) { return GfxNames[i]; }, Ap); Pick(TEXT("FPS LIMIT"), TEXT("Lower means less load, heat and noise.  OFF always uses the whole graphics card"), &S->FpsCap, 10, [](int32 i) { return i ? FString::Printf(TEXT("%d FPS"), FpsCaps[i]) : FString(TEXT("OFF")); }, Ap); Flag(TEXT("FPS COUNTER"), TEXT("Shows the current frame rate in the top right corner.  Menus run at 60 at most"), &S->bFps, TEXT("ON"), TEXT("OFF")); Vol(TEXT("CAR VOLUME"), &S->VolCar); Vol(TEXT("MUSIC VOLUME"), &S->VolMusic); Flag(TEXT("SPEED UNITS"), TEXT("Speedometer"), &S->bMph, TEXT("MPH"), TEXT("KM/H"));
		{ FRow R; R.Label = TEXT("HUD SIZE"); R.Hint = TEXT("How big the speedometer, score and map are while driving"); float* V = &S->HudSize; R.Val = [V] { return FString::Printf(TEXT("%.0f%%"), *V * 100); }; R.Adj = [V](int32 d) { *V = FMath::Clamp(FMath::RoundToFloat(*V * 20 + d) / 20, .4f, 1.2f); }; R.Bar = [V] { return (double(*V) - .4) / .8; }; Rows.Add(R); } if (!bWeb) Btn(TEXT("STEERING WHEEL"), Wh.devs ? TEXT("CONNECTED") : TEXT("G29, PEDALS, SHIFTER"), [T] { T->Go(EScreen::Wheel); });
		const EScreen Ps = G->Open == EScreen::Paused || G->Open == EScreen::Room ? G->Open : EScreen::Main; Btn(TEXT("BACK"), TEXT("戻る"), [T, Ps] { T->GI()->Save(); T->Go(Ps); }); break;
	}
	case EScreen::Wheel: WheelRows(); break;
	case EScreen::Paused: Btn(TEXT("RESUME"), TEXT("続行"), [T] { T->Go(EScreen::Playing); }); Btn(TEXT("RESTART"), TEXT("最初から"), [T] { T->Go(EScreen::Playing); T->StartRun(); }); if (S->Mode == 0) Btn(TEXT("BANK SCORE"), TEXT("記録する"), [T] { T->Finish(); }); Btn(TEXT("SETTINGS"), TEXT("設定"), [T] { T->Go(EScreen::Settings); }); Btn(TEXT("MAIN MENU"), TEXT("戻る"), [T] { T->Load(false); }); break;
	case EScreen::Results: Btn(TEXT("AGAIN"), TEXT("もう一度"), [T] { T->Go(EScreen::Playing); T->StartRun(); }); Btn(TEXT("GARAGE"), TEXT("車庫"), [T] { T->Go(EScreen::Garage); }); Btn(TEXT("MAIN MENU"), TEXT("戻る"), [T] { T->Go(EScreen::Main); }); break;
	default: break;
	}
	while (Rows.IsValidIndex(Sel) && Rows[Sel].bHead) ++Sel;
}

void ADriftPC::MenuInput(float Dt)
{
	auto P = [this](std::initializer_list<FKey> K) { for (const FKey& k : K) if (WasInputKeyJustPressed(k)) return true; return false; }; auto H = [this](std::initializer_list<FKey> K) { for (const FKey& k : K) if (IsInputKeyDown(k)) return true; return false; };
	if (Edit) { if (P({ EKeys::LeftMouseButton, EKeys::Up, EKeys::Down })) TypeChar('\r'); return; } if (GFrameCounter < EditEnd + 2) return; auto Write = [this](const FRow& R) { Edit = R.Edit; EditWas = *R.Edit; EditMost = R.Most; }; // letters are text now, not W A S D
	if (BindSlot >= 0)
	{
		if (P({ EKeys::Escape, EKeys::BackSpace, EKeys::LeftMouseButton })) { BindSlot = -1; return; } if (P({ EKeys::Delete })) { GI()->S->WheelBinds[BindSlot] = -1; BindSlot = -1; const int32 Se = Sel; BuildRows(); Sel = Se; return; }
		const int32 c = drift::FindBind(BindFrom, Wh, BindSlot, GI()->S->WheelBinds[drift::wbSteer]); if (c >= 0) { auto& B = GI()->S->WheelBinds; B[BindSlot] = c; BindSlot = -1; const int32 Se = Sel; BuildRows(); Sel = Se; } return;
	}
	const bool Ok = P({ EKeys::Enter, EKeys::SpaceBar, EKeys::Gamepad_FaceButton_Bottom }) || WhBtn(0), Bk = P({ EKeys::Escape, EKeys::BackSpace, EKeys::Gamepad_FaceButton_Right }) || WhBtn(2) || (Screen != EScreen::Wheel && WhHit(drift::wbPause)); auto Pov = [this](int32 a) { return Wh.pov >= 0 && FMath::Abs(FMath::FindDeltaAngleDegrees(Wh.pov * .01, double(a))) < 40; };
	if (Screen == EScreen::Title) { if (Ok || P({ EKeys::LeftMouseButton, EKeys::Gamepad_Special_Right })) Go(EScreen::Main); return; } if (!Rows.Num()) return;
	const bool U = H({ EKeys::Up, EKeys::W, EKeys::Gamepad_DPad_Up, EKeys::Gamepad_LeftStick_Up }) || Pov(0), D = H({ EKeys::Down, EKeys::S, EKeys::Gamepad_DPad_Down, EKeys::Gamepad_LeftStick_Down }) || Pov(180), L = H({ EKeys::Left, EKeys::A, EKeys::Gamepad_DPad_Left, EKeys::Gamepad_LeftStick_Left }) || Pov(270), R = H({ EKeys::Right, EKeys::D, EKeys::Gamepad_DPad_Right, EKeys::Gamepad_LeftStick_Right }) || Pov(90);
	auto Move = [this](int32 d) { int32 g = 0; do Sel = (Sel + d + Rows.Num()) % Rows.Num(); while (Rows[Sel].bHead && ++g < Rows.Num()); }; if (U || D || L || R) { if (Repeat <= 0) { const bool First = Repeat <= -1; Repeat = First ? .34 : .075; if (U) Move(-1); else if (D) Move(1); else if (Rows[Sel].Adj) Rows[Sel].Adj(R ? 1 : -1); } Repeat -= Dt; } else Repeat = -2;
	if (P({ EKeys::MouseScrollUp })) Move(-1); if (P({ EKeys::MouseScrollDown })) Move(1);
	static FVector2D Last(-1, -1); double Mx, My; const bool Click = P({ EKeys::LeftMouseButton }); if (Click && Screen == EScreen::Main && UI.IsValid() && GetMousePosition(Mx, My) && UI->LinkAt(FVector2D(Mx, My))) { FPlatformProcess::LaunchURL(TEXT("https://github.com/hdmain/driftr"), nullptr, nullptr); return; } if (Click && Screen == EScreen::Drive && UI.IsValid() && GetMousePosition(Mx, My)) { const int32 Mp = UI->MapAt(FVector2D(Mx, My)); if (Mp >= 0) { GI()->S->Place = Mp; Sel = 0; return; } } if (UI.IsValid() && GetMousePosition(Mx, My)) { const FVector2D M(Mx, My); double Side = 0; const int32 Hit = UI->RowAt(M, Side); if (Hit >= 0 && !Rows[Hit].bHead) { if (!M.Equals(Last, .5)) Sel = Hit; if (Click) { Sel = Hit; if (Rows[Hit].Edit) { Write(Rows[Hit]); return; } if (Rows[Hit].Adj && Side > 0) Rows[Hit].Adj(Side > .78 ? 1 : -1); else if (Rows[Hit].Act) { const auto A = Rows[Hit].Act; A(); return; } } } Last = M; }
	if (Screen == EScreen::Garage || Screen == EScreen::Tune) { double Dx, Dy; GetInputMouseDelta(Dx, Dy); if (IsInputKeyDown(EKeys::RightMouseButton)) { Car->OrbitYaw += Dx * 4; Car->OrbitPitch = FMath::Clamp(Car->OrbitPitch - Dy * 3, 1., 60.); } else if (!FParse::Param(FCommandLine::Get(), TEXT("dnohud"))) Car->OrbitYaw += Dt * 7; Car->OrbitYaw += GetInputAnalogKeyState(EKeys::Gamepad_RightX) * Dt * 110; Car->OrbitPitch = FMath::Clamp(Car->OrbitPitch + GetInputAnalogKeyState(EKeys::Gamepad_RightY) * Dt * 50, 1., 60.); }
	if (Ok && Rows[Sel].Edit) { Write(Rows[Sel]); return; } if (Ok && Rows[Sel].Act) { const auto A = Rows[Sel].Act; A(); return; } if (Bk) { if (Screen == EScreen::Paused || Screen == EScreen::Room) Go(EScreen::Playing); else if (Screen == EScreen::Main) Go(EScreen::Title); else if (NetMenu(Screen)) { GI()->Quit(); GI()->NetError.Reset(); GI()->Save(); Go(Screen == EScreen::Online ? EScreen::Main : EScreen::Online); } else { GI()->Save(); if (Screen == EScreen::Wheel) Go(EScreen::Settings); else if (Screen == EScreen::Settings && (GI()->Open == EScreen::Paused || GI()->Open == EScreen::Room)) Go(GI()->Open); else Go(EScreen::Main); } }
}
void ADriftPC::DriveInput(float Dt)
{
	auto P = [this](std::initializer_list<FKey> K) { for (const FKey& k : K) if (WasInputKeyJustPressed(k)) return true; return false; }; auto D = [this](FKey A, FKey B) { return IsInputKeyDown(A) || IsInputKeyDown(B); }; auto Ax = [this](FKey K, double Dz) { const double v = GetInputAnalogKeyState(K); return FMath::Abs(v) < Dz ? 0. : FMath::Sign(v) * (FMath::Abs(v) - Dz) / (1 - Dz); };
	if (Edit || GFrameCounter < EditEnd + 2) { Car->In = drift::Input(); return; } if (World->Net && P({ EKeys::T, EKeys::Enter })) { Edit = &ChatBuf; EditWas.Reset(); ChatBuf.Reset(); EditMost = 90; bChat = true; return; }
	const double Kt = D(EKeys::W, EKeys::Up), Kb = D(EKeys::S, EKeys::Down), Ks = double(D(EKeys::D, EKeys::Right)) - double(D(EKeys::A, EKeys::Left)); const double Gt = Ax(EKeys::Gamepad_RightTriggerAxis, .04), Gb = Ax(EKeys::Gamepad_LeftTriggerAxis, .04), Gs = Ax(EKeys::Gamepad_LeftX, .10); 
	if (Kt + Kb + FMath::Abs(Ks) > 0) { Dev = 0; WhRef = Wh; } else if (Gt + Gb + FMath::Abs(Gs) > .05) { Dev = 1; WhRef = Wh; }
	else if (Dev != 2 && Wh.devs && !Wh.asleep) { bool Mv = false; for (int32 k = 0; k < drift::wbCount; ++k) { const int32 c = GI()->S->WheelBinds[k]; Mv |= FMath::Abs(drift::ReadBind(Wh, c) - drift::ReadBind(WhRef, c)) > .03; } if (Mv) Dev = 2; } // whatever the player touched last drives
	if (Dev == 2 && !Wh.devs) Dev = 0; bPad = Dev == 1; const bool Wl = Dev == 2; UDriftSave& Sv = *GI()->S; Car->Sim.assists.direct = Wl; Car->Sim.assists.autoGears = Wl ? Sv.WheelBox == 2 : Sv.bAuto;
	drift::Input& I = Car->In; Car->Sim.assists.feather = bPad || Wl ? 0 : (GI()->S->Assist == 0 ? .5 : 1);
	if (Wl) { Steer = WhSteer; Thr = WhGas; Brk = WhBrake; Car->Hands = drift::ReadSteer(Wh, Sv.WheelBinds[drift::wbSteer]); Keys = drift::KeyShaper(); } else if (bPad) { Steer = Gs * (.55 + .45 * FMath::Abs(Gs)); Thr = Gt; Brk = Gb; Keys = drift::KeyShaper(); } else { Keys.Update(Dt, Ks, Kt, Kb, Car->Sim); Steer = Keys.steer; Thr = Keys.throttle; Brk = Keys.brake; }
	I.steer = Steer; I.throttle = Thr; I.brake = Brk; I.handbrake = D(EKeys::SpaceBar, EKeys::Gamepad_FaceButton_Bottom) || IsInputKeyDown(EKeys::Gamepad_RightShoulder); I.clutch = D(EKeys::LeftShift, EKeys::Gamepad_LeftShoulder); if (P({ EKeys::E, EKeys::Gamepad_FaceButton_Right })) I.shiftUp = true; if (P({ EKeys::Q, EKeys::Gamepad_FaceButton_Left })) I.shiftDown = true;
	if (Wl)
	{
		using drift::ShiftSays; I.handbrake = FMath::Max(I.handbrake, drift::ReadHand(Wh, Sv.WheelBinds.GetData())); const double Cl = FMath::Max(I.clutch, WhClutch); I.clutch = drift::Smooth(.12, .70, Cl); const bool Up = I.shiftUp || WhHit(drift::wbUp), Dw = I.shiftDown || WhHit(drift::wbDown); I.shiftUp = I.shiftDown = false;
		if (Sv.WheelBox < 2 && !Wh.asleep)
		{
			const ShiftSays Sy = Hand.Update(Car->Sim, Gate(), Up, Dw, Cl, Sv.WheelBox == 0); const TCHAR* W = Sy == ShiftSays::NeedClutch ? TEXT("PRESS THE CLUTCH") : Sy == ShiftSays::NoGear ? TEXT("THIS CAR HAS NO SUCH GEAR") : Sy == ShiftSays::TooFast ? TEXT("TOO FAST FOR THAT GEAR") : nullptr;
			if (W) { GrindT = .12; if (SayT <= 0) { SayT = 1.6; Popups.Add({ FString(), W, FLinearColor(1, .56f, .16f), 0, 1.3f, .7f }); } } SayT = FMath::Max(0., SayT - Dt); // the gears grind in the driver's hand
		}
	}
	if (Countdown > 0) { I.brake = 0; I.handbrake = 1; I.shiftUp = I.shiftDown = false; } Car->LookStick = FVector2D(Ax(EKeys::Gamepad_RightX, .15), Ax(EKeys::Gamepad_RightY, .15)); Car->bLookBack = D(EKeys::B, EKeys::Gamepad_RightThumbstick) || (Wl && WhRead(drift::wbBack) > .5);
	// Mouse look: free while the mouse moves, then the view swings back behind the wheel once the car is rolling
	{ double Mx = 0, My = 0; GetInputMouseDelta(Mx, My); const double Se = GI()->S->MouseLook * 1.7; FVector2D& Lk = Car->MouseLook; if (Se > 0 && FMath::Abs(Mx) + FMath::Abs(My) > .001) { Lk.X += Mx * Se; Lk.Y += My * Se * (GI()->S->bMouseInv ? -1 : 1); LookIdle = 0; const bool In = Car->Cam == ECam::Cockpit; if (In) Lk.X = FMath::Clamp(Lk.X, -140., 140.); else { while (Lk.X > 180) Lk.X -= 360; while (Lk.X < -180) Lk.X += 360; } Lk.Y = In || Car->Cam == ECam::Hood ? FMath::Clamp(Lk.Y, -40., 38.) : FMath::Clamp(Lk.Y, -60., 14.); } else { LookIdle += Dt; if (LookIdle > 1.4 && Car->Sim.Speed() > 3) Lk *= FMath::Exp(-Dt * 3.2); if (Lk.SizeSquared() < .01) Lk = FVector2D(0); } }
	if (P({ EKeys::V })) { int32& Cm = GI()->S->Cam; if (Cm == 4) Cm = LastCam; else { LastCam = Cm; Cm = 4; } Car->Cam = ECam(Cm); Car->MouseLook = FVector2D(0); Popups.Add({ FString(), CamNames[Cm], FLinearColor::White, 0, .9f, .6f }); }
	if (P({ EKeys::C, EKeys::Gamepad_FaceButton_Top }) || WhHit(drift::wbCamera)) { GI()->S->Cam = NextCam[GI()->S->Cam]; Car->MouseLook = FVector2D(0); Car->Cam = ECam(GI()->S->Cam); Popups.Add({ TEXT("視点"), CamNames[GI()->S->Cam], FLinearColor::White, 0, .9f, .6f }); } if ((P({ EKeys::R, EKeys::Gamepad_DPad_Up }) || WhHit(drift::wbReset)) && Countdown <= 0) Car->ResetToCourse(); if (P({ EKeys::Escape, EKeys::P, EKeys::Gamepad_Special_Right }) || WhHit(drift::wbPause)) Go(PauseScreen());
}
// ---------------------------------------------------------------- Steering wheel
int32 ADriftPC::Gate() const { for (int32 i = 0; i < 6; ++i) if (WhRead(drift::wbGear1 + i) > .5) return i + 1; return WhRead(drift::wbReverse) > .5 ? -1 : 0; }
void ADriftPC::WheelTick(float Dt)
{
	FWheelDevice& W = FWheelDevice::Get(); static const bool bFk = FParse::Param(FCommandLine::Get(), TEXT("dwheel")); if (bFk) W.Fake([](drift::WheelRaw&) {});
	if (UGameViewportClient* V = GetWorld()->GetGameViewport()) if (const TSharedPtr<SWindow> Sw = V->GetWindow()) if (const TSharedPtr<FGenericWindow> Nw = Sw->GetNativeWindow()) W.SetWindow(Nw->GetOSWindowHandle());
	const int32 Had = Wh.devs; WhWas = Wh; Wh = W.Read(&WhName, &bWhForce); if (!Had && Wh.devs) { Dev = 2; WhRef = Wh; Hand = drift::GearHand(); } if (Had != Wh.devs && Screen == EScreen::Settings) { const int32 Se = Sel; BuildRows(); Sel = Se; } const UDriftSave& S = *GI()->S; const auto& B = S.WheelBinds;
	WhSteer = drift::SteerMap(drift::ReadSteer(Wh, B[drift::wbSteer]), S.WheelSens, S.WheelCurve, S.WheelDead); WhGas = drift::ReadPedal(Wh, B[drift::wbGas]); WhBrake = drift::ReadPedal(Wh, B[drift::wbBrake], S.WheelBrake); WhClutch = drift::ReadPedal(Wh, B[drift::wbClutch]);
	// In menus the wheel only rests in the middle. On the road it feels the front tyres
	drift::WheelForce F; F.spring = .25; F.damper = .2; GrindT = FMath::Max(0., GrindT - Dt); if (Screen == EScreen::Playing && Dev == 2) { F = drift::FeelRoad(Car->Sim, S.WheelSens, S.WheelCurve, S.WheelDead); double Rough = 0; for (const auto& Q : Car->Sim.w) Rough = FMath::Max(Rough, Q.g.hit && Q.g.surface ? .25 * drift::Smooth(3, 20, Car->Sim.Speed()) : 0.); F.rumble = FMath::Clamp(FMath::Max3(double(Car->Shake) * .7, Rough, GrindT > 0 ? .45 : 0.), 0., 1.); }
	F.spring *= S.WheelForce; F.damper *= S.WheelForce; F.rumble *= S.WheelForce; W.Force(F);
}
void ADriftPC::WheelRows()
{
	UDriftSave* S = GI()->S; ADriftPC* T = this; auto Head = [&](const TCHAR* L) { FRow R; R.Label = L; R.bHead = true; Rows.Add(R); };
	auto Num = [&](const TCHAR* L, const TCHAR* H, float* V, float Lo, float Hi, float St, TFunction<FString(float)> Nm) { FRow R; R.Label = L; R.Hint = H; R.Val = [V, Nm] { return Nm(*V); }; R.Adj = [V, Lo, Hi, St](int32 d) { *V = FMath::Clamp(FMath::RoundToFloat(*V / St + d) * St, Lo, Hi); }; R.Bar = [V, Lo, Hi] { return double((*V - Lo) / (Hi - Lo)); }; Rows.Add(R); }; auto Pc = [](float v) { return FString::Printf(TEXT("%.0f%%"), v * 100); };
	Num(TEXT("SENSITIVITY"), TEXT("Higher turns the car more for the same movement.  Degrees: from full left to full right, on a 900 degree wheel"), &S->WheelSens, .5f, 5, .05f, [](float v) { return v < 1 ? FString::Printf(TEXT("%.0f%%"), v * 100) : FString::Printf(TEXT("%.0f%%   %.0f\u00b0"), v * 100, 900 / v); });
	Num(TEXT("CALM CENTRE"), TEXT("Makes small movements round the middle gentler.  0 is even all the way"), &S->WheelCurve, 1, 2, .05f, [](float v) { return FString::Printf(TEXT("%.0f"), (v - 1) * 100); }); Num(TEXT("DEAD ZONE"), TEXT("Free play in the middle, for a worn wheel"), &S->WheelDead, 0, .1f, .005f, [](float v) { return FString::Printf(TEXT("%.1f%%"), v * 100); });
	Num(TEXT("BRAKE PEDAL"), TEXT("Higher brakes fully with less force on the pedal.  The G29 pedal is stiff"), &S->WheelBrake, .5f, 3, .1f, Pc); Num(TEXT("FORCE FEEDBACK"), TEXT("How strongly the wheel pulls and shakes.  0 switches it off"), &S->WheelForce, 0, 1, .05f, Pc);
	{ FRow R; R.Label = TEXT("GEARBOX"); R.Hint = TEXT("With the wheel only.  The shifter and the paddles both work.  CLUTCH: no gear goes in until the pedal is down"); static const TCHAR* Bx[3] = { TEXT("MANUAL + CLUTCH"), TEXT("MANUAL"), TEXT("AUTOMATIC") }; R.Val = [S] { return FString(Bx[S->WheelBox]); }; R.Adj = [S](int32 d) { S->WheelBox = (S->WheelBox + d + 3) % 3; }; Rows.Add(R); }
	static const TCHAR* Nm[drift::wbCount] = { TEXT("STEERING"), TEXT("GAS PEDAL"), TEXT("BRAKE PEDAL"), TEXT("CLUTCH PEDAL"), TEXT("PADDLE UP"), TEXT("PADDLE DOWN"), TEXT("HANDBRAKE"), TEXT("CAMERA"), TEXT("RESET CAR"), TEXT("LOOK BACK"), TEXT("PAUSE"), TEXT("SHIFTER 1"), TEXT("SHIFTER 2"), TEXT("SHIFTER 3"), TEXT("SHIFTER 4"), TEXT("SHIFTER 5"), TEXT("SHIFTER 6"), TEXT("SHIFTER REVERSE"), TEXT("HANDBRAKE 2") };
	Head(TEXT("CONTROLS")); for (int32 o = 0; o < drift::wbCount; ++o) { const int32 i = o <= drift::wbHand ? o : o == drift::wbHand + 1 ? int32(drift::wbHand2) : o - 1; FRow R; R.Label = Nm[i]; FString Al; if (S->WheelBinds[i] >= 0) for (int32 j = 0; j < drift::wbCount; ++j) if (j != i && S->WheelBinds[j] == S->WheelBinds[i]) Al += (Al.IsEmpty() ? TEXT("") : TEXT(", ")) + FString(Nm[j]);
		const bool Hb = i == drift::wbHand || i == drift::wbHand2; R.Hint = !Al.IsEmpty() ? TEXT("Shared with ") + Al + (Hb && S->WheelBinds[i] >= 1000 ? TEXT(".  The handbrake comes on in the lower part of the pedal") : TEXT(".  Both work at once")) : FString(Hb ? TEXT("Enter, then press it.  One control can do two jobs: try the clutch pedal here") : TEXT("Enter, then turn, press or shift the real thing.  Esc cancels, Delete clears")); R.Val = [T, S, i] { if (T->BindSlot == i) return FString(i ? TEXT("PRESS IT NOW...") : TEXT("TURN RIGHT NOW...")); const int32 c = S->WheelBinds[i]; if (c < 0) return FString(TEXT("NONE")); static const TCHAR* Ax[8] = { TEXT("X"), TEXT("Y"), TEXT("Z"), TEXT("RX"), TEXT("RY"), TEXT("RZ"), TEXT("SLIDER 1"), TEXT("SLIDER 2") }; const int32 Per = c < 1000 ? 128 : 8, k = c % 1000, d = k / Per; FString Q = c < 1000 ? FString::Printf(TEXT("BUTTON %d"), k % Per + 1) : FString::Printf(TEXT("AXIS %s"), Ax[k % Per]); if (d) Q += FString::Printf(TEXT("  (DEVICE %d)"), d + 1); for (int32 j = 0; j < drift::wbCount; ++j) if (j != i && S->WheelBinds[j] == c) { Q += TEXT("  +"); break; } return Q; }; R.Act = [T, i] { if (T->Wh.devs) { T->BindSlot = i; T->BindFrom = T->Wh; } }; Rows.Add(R); }
	{ FRow R; R.Label = TEXT("RESET TO G29"); R.Hint = TEXT("STANDARD"); R.Act = [S, T] { S->WheelBinds = TArray<int32>(drift::G29Binds(), drift::wbCount); S->WheelSens = 1.25f; S->WheelCurve = 1; S->WheelDead = 0; S->WheelBrake = 1.2f; S->WheelForce = .7f; S->WheelBox = 0; T->BuildRows(); T->Sel = T->Rows.Num() - 2; }; Rows.Add(R); } { FRow R; R.Label = TEXT("BACK"); R.Act = [T] { T->GI()->Save(); T->Go(EScreen::Settings); }; Rows.Add(R); }
}
void ADriftPC::Events()
{
	using E = drift::ScoreEvent; const FLinearColor White(.95f, .96f, .98f), Gd(1, .56f, .16f);
	for (const E& e : Car->Score.events) switch (e.type)
	{
	case E::Bank: if (e.value > 300) { const int32 t = drift::DriftScore::TierOf(e.value); Popups.Add({ FString(), FString::Printf(TEXT("+%s"), *FText::AsNumber(int64(e.value)).ToString()), t > 1 ? Gd : White, 0, 1.7f, 1 + t * .12f }); } break;
	case E::Lost: Popups.Add({ FString(), TEXT("CHAIN LOST"), FLinearColor(1, .32f, .26f), 0, 1.5f, .8f }); break; case E::Transition: Popups.Add({ FString(), TEXT("SWITCHBACK"), White, 0, 1.1f, .7f }); break; case E::Clip: Popups.Add({ FString(), TEXT("CLIPPING POINT"), Gd, 0, 1.1f, .7f }); break; case E::Near: Popups.Add({ FString(), FString::Printf(TEXT("NEAR MISS +%.0f"), e.value), e.value > 480 ? Gd : White, 0, 1.0f, .7f }); break; case E::Wall: Popups.Add({ FString(), TEXT("CLOSE WALL"), Gd, 0, 1.2f, .7f }); break;
	case E::Tier: { static const TCHAR* N[5] = { TEXT(""), TEXT("NICE"), TEXT("GREAT"), TEXT("SUPERB"), TEXT("OUTSTANDING") }; const int32 t = FMath::Clamp(int32(e.value), 0, 4); Popups.Add({ FString(), N[t], t > 1 ? Gd : White, 0, 1.4f, .8f + t * .12f }); break; } default: break;
	}
	Car->Score.events.clear(); while (Popups.Num() > 6) Popups.RemoveAt(0);
}
void ADriftPC::Tick(float Dt)
{
	Super::Tick(Dt); if (!Car || !World) return; WheelTick(Dt); NetTick(Dt); ScreenT += Dt; Fade = FMath::Max(0.f, Fade - Dt * 1.6f); for (FPopup& P : Popups) P.T += Dt; Popups.RemoveAll([](const FPopup& P) { return P.T > P.Life; });
	if (Screen == EScreen::Playing)
	{
		if (!Car->bAI) DriveInput(Dt); if (Screen != EScreen::Playing) return; if (GI()->bRace) { const double T = GI()->Net.ServerNow(drift::net::Now()) - GI()->Net.race.startMs * .001; Countdown = -T; RunTime = FMath::Max(0., T); } else if (Countdown > 0) Countdown -= Dt; if (Countdown <= 0) { if (!GI()->bRace) RunTime += Dt; const int32 Md = GI()->Mode(); if (Md == 1) { Timer -= Dt; if (Timer <= 0 && (!Car->Score.active || Timer < -6)) { Finish(); return; } } if (Md == 2 && Car->CourseHint >= 0) { const double s = World->Course.n[Car->CourseHint].s, L = World->Course.length; double &Dist = RaceDist, &Lp = RaceAt; if (Lp < 0) Lp = s; double d = s - Lp; if (World->Course.loop) { if (d < -L / 2) d += L; if (d > L / 2) d -= L; } Dist += d; Lp = s; if (World->Course.loop ? Dist > L : s > L - 14) { if (GI()->bRace) { GI()->Net.Finish(GI()->Net.race.no, uint32(RunTime * 1000)); GI()->bRace = false; Popups.Add({ FString(), FString::Printf(TEXT("FINISHED %d"), int32(GI()->Net.race.done.size()) + 1), FLinearColor(1, .56f, .16f), 0, 3.5f, 1.4f }); UE_LOG(LogTemp, Display, TEXT("DRIFTR net finished %.2f"), RunTime); } else { Finish(); return; } } } } Events();
	}
	else { if (Car->bAI) Car->Score.events.clear(); MenuInput(Dt); }
	{ static float Pf = -1; static bool bInit = false; if (!bInit) { bInit = true; FParse::Value(FCommandLine::Get(), TEXT("dprof="), Pf); } if (Pf > 0 && (Pf -= Dt) <= 0) ConsoleCommand(TEXT("ProfileGPU")); } // -dprof=8 writes the cost of every render pass to the log after 8 s
	{ int32 F = FpsCaps[FMath::Clamp(GI()->S->FpsCap, 0, 9)]; if (Screen != EScreen::Playing) F = F ? FMath::Min(F, 60) : 60; if (F != FpsNow && GEngine) { FpsNow = F; GEngine->SetMaxFPS(float(F)); } } // menus never need more than 60
	if (ShotList.Num()) Shots(Dt); Script(); Tour(); static const bool bHit = FParse::Param(FCommandLine::Get(), TEXT("dhit")); if (bHit && ScreenT > 1) { Car->HitTest(); ConsoleCommand(TEXT("quit")); }
}
bool ADriftPC::Touring() const { static const bool bNo = FParse::Param(FCommandLine::Get(), TEXT("dnohud")); return bNo || TourAt >= 0; }
void ADriftPC::Tour()
{
	if (TourAt < 0) return; static float Wait = 0; static int32 St = 0; Car->SetActorHiddenInGame(true); Car->SetActorTickEnabled(false); if (World->Place == EPlace::Highway) { drift::Player Pl; const auto N = World->Course.At(World->Course.n[World->Course.n.size() * 25 / 100].s - 130); Pl.s = N.s; Pl.pos = N.p; Pl.solid = false; Pl.v = 30; if (St == 0) { World->StartTraffic(Pl); St = 1; } World->StepTraffic(.016f, Pl); World->Traffic.nearMiss.clear(); }
	// Viewpoints in metres: from, to, field of view
	static const double Vw[NumPlaces][7] = { { .605, 8, 26, 70, -20, 0, 85 }, { .40, 2, 3, 60, 0, 4, 85 }, { 0, -25, 22, 90, 0, 0, 80 }, { .25, 3, 9, 110, -6, 1, 75 }, { .02, -5, 11, 80, 3, 0, 80 }, { .10, -2, 9, 60, 0, 0, 80 }, { .51, 60, 28, 230, -90, 0, 80 }, { .03, -36, 9, 32, 45, 3, 76 } }; const double* v = Vw[int32(World->Place)]; double o[7]; for (int32 i = 0; i < 7; ++i) o[i] = v[i]; FString Q; if (FParse::Value(FCommandLine::Get(), TEXT("dview="), Q, false)) { TArray<FString> F; Q.ParseIntoArray(F, TEXT(",")); for (int32 i = 0; i < 7 && i < F.Num(); ++i) o[i] = FCString::Atod(*F[i]); }
	// o[0] = course position 0..1, o[1] = metres to the right, o[2] = metres up, o[3] = look-ahead metres, o[4] = its offset, o[5] = its height
	const auto &C = World->Course; const auto A = C.At(o[0] * C.length), B = C.At(o[0] * C.length + o[3]); const drift::V3 a = A.p + A.right * o[1], b = B.p + B.right * o[4]; const FVector Pa(a.x * 100, a.y * 100, (a.z + o[2]) * 100), Pb(b.x * 100, b.y * 100, (b.z + o[5]) * 100); Car->Camera->SetWorldLocationAndRotation(Pa, (Pb - Pa).Rotation()); Car->Camera->SetFieldOfView(o[6] > 0 ? o[6] : 70); static const bool bWolf = FParse::Param(FCommandLine::Get(), TEXT("dwolf")); FVector Wp, Wn; if (bWolf && World->WolfView(Wp, Wn)) { const FVector E = Wp + Wn * 650 + FVector::CrossProduct(Wn, FVector::UpVector) * 250 + FVector(0, 0, 60); Car->Camera->SetWorldLocationAndRotation(E, (Wp - E).Rotation()); }
	Wait += FMath::Min(.1f, float(FApp::GetDeltaTime())); if (Wait > 4 && St < 2) { St = 2; FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Shots") / FString::Printf(TEXT("%s.png"), *[&] { FString Q = FString::Printf(TEXT("T_Map_%d_%d"), TourAt / NumMoods, TourAt % NumMoods); FParse::Value(FCommandLine::Get(), TEXT("dfile="), Q); return Q; }()), false, false); UE_LOG(LogTemp, Display, TEXT("DRIFTR capture map %d fps %.0f"), TourAt, 1 / FMath::Max(.001, FApp::GetDeltaTime())); }
	if (Wait > 4.6) { Wait = 0; St = 0; if (++TourAt > TourEnd) { TourAt = -1; ConsoleCommand(TEXT("quit")); } else UGameplayStatics::OpenLevel(this, TEXT("/Game/Maps/Main")); }
}
// Automated play-through with real key events: -dscript="2,Enter,.1;5,W,3;6,SHOT,0;20,QUIT,0" (start, key, seconds held)
void ADriftPC::Script()
{
	struct FStep { float At, For; FString Key; int32 St = 0; }; static TArray<FStep> Steps; static float Clk = 0; static bool bRead = false; static int32 Shot = 0;
	if (!bRead) { bRead = true; FString Q; FParse::Value(FCommandLine::Get(), TEXT("dscript="), Q, false); TArray<FString> L; Q.ParseIntoArray(L, TEXT(";")); for (const FString& X : L) { TArray<FString> F; X.ParseIntoArray(F, TEXT(",")); if (F.Num() == 3) Steps.Add({ FCString::Atof(*F[0]), FCString::Atof(*F[2]), F[1] }); } if (FParse::Param(FCommandLine::Get(), TEXT("daudio"))) { TArray<float> A; Car->Audio->RenderTest(A); FFileHelper::SaveArrayToFile(TArrayView<const uint8>(reinterpret_cast<const uint8*>(A.GetData()), A.Num() * 4), *(FPaths::ProjectSavedDir() / TEXT("audio.f32"))); } }
	if (!Steps.Num() || FApp::GetDeltaTime() > .2) return; Clk += FApp::GetDeltaTime();
	static const bool bTele = FParse::Param(FCommandLine::Get(), TEXT("dtele")); static float NextT = 0; if (bTele && Screen == EScreen::Playing && Clk >= NextT) { NextT = Clk + .25f; const auto& V = Car->Sim; UE_LOG(LogTemp, Display, TEXT("DRIFTR tele t=%.2f kmh=%.1f slip=%.1f steer=%.2f road=%.1f thr=%.2f g=%.2f mode=%.2f tcs=%.2f esc=%.2f gear=%d wall=%.1f look=%.0f/%.0f cam=%d rpm=%.0f clutch=%.2f dev=%d s=%.0f lat=%.1f near=%d"), Clk, V.Speed() * 3.6, drift::Deg(V.RearSlip()), Steer, drift::Deg(V.steerAngle), V.throttleEff, V.accelBody.y / 9.81, V.driftMode, V.tractionCut, V.stabilityWork, V.gear, Car->WallDist, Car->MouseLook.X, Car->MouseLook.Y, int32(Car->Cam), V.Rpm(), V.clutchEng, Dev, Car->AsPlayer().s, Car->AsPlayer().lat, Car->Score.nearMisses); }
	for (FStep& S : Steps)
	{
		if (S.St == 0 && Clk >= S.At) { S.St = 1; if (S.Key.StartsWith(TEXT("M")) && S.Key.Contains(TEXT("="))) S.St = 3; else if (S.Key.StartsWith(TEXT("W:"))) // W:X=.3 steering, W:G W:B W:C pedals, W:L=2 lever (-1 reverse), W:N4=1 button
			{
				FString K, V; S.Key.Mid(2).Split(TEXT("="), &K, &V); const double v = FCString::Atod(*V); FWheelDevice::Get().Fake([&](drift::WheelRaw& R) { if (K == TEXT("X")) { R.ax[0] = int32(32767.5 + 32767.5 * v); R.still[0] = false; } else if (K == TEXT("G")) R.ax[1] = int32(65535 * (1 - v)); else if (K == TEXT("B")) R.ax[5] = int32(65535 * (1 - v)); else if (K == TEXT("C")) R.ax[6] = int32(65535 * (1 - v)); else if (K == TEXT("L")) { for (int32 i = 12; i < 19; ++i) R.btn[i] = 0; const int32 g = int32(v); if (g) R.btn[g < 0 ? 18 : 11 + g] = 1; } else if (K == TEXT("P")) R.pov = int32(v); else R.btn[FMath::Clamp(FCString::Atoi(*K.Mid(1)), 0, 127)] = v > 0; }); S.St = 2;
			}
			else if (S.Key == TEXT("SHOT")) { FString N = TEXT("play"); FParse::Value(FCommandLine::Get(), TEXT("dname="), N); FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Shots") / FString::Printf(TEXT("%s_%d.png"), *N, Shot++), true, false); UE_LOG(LogTemp, Display, TEXT("DRIFTR capture script t=%.1f screen=%d mode=%d speed=%.1f km/h angle=%.0f score=%.0f chain=%.0f gear=%d turn=%.2fg yaw=%.1fdeg/s"), Clk, int32(Screen), GI()->S->Mode, Car->Sim.Speed() * 3.6, drift::Deg(Car->Sim.DriftAngle()), Car->Score.total, Car->Score.chain, Car->Sim.gear, Car->Sim.Speed() * Car->Sim.om.z / 9.81, drift::Deg(Car->Sim.om.z)); S.St = 2; } else if (S.Key.StartsWith(TEXT("TYPE="))) { for (TCHAR c : S.Key.Mid(5)) if (UGameViewportClient* V = GetWorld()->GetGameViewport()) V->InputChar(V->Viewport, 0, c == '~' ? '\r' : c); S.St = 2; } else if (S.Key == TEXT("AI")) { Car->bAI = !Car->bAI; S.St = 2; } else if (S.Key == TEXT("RACE")) { GI()->Net.StartRace(); S.St = 2; } else if (S.Key == TEXT("QUIT")) ConsoleCommand(TEXT("quit")); else InputKey(FInputKeyEventArgs::CreateSimulated(FKey(*S.Key), IE_Pressed, 1.f)); }
		else if (S.St == 3) { const bool Ym = S.Key[1] == TEXT('Y'); const float Am = FCString::Atof(*S.Key.Mid(3)) * FMath::Min(1.f, float(FApp::GetDeltaTime()) / FMath::Max(.02f, S.For)); InputKey(FInputKeyEventArgs::CreateSimulated(Ym ? EKeys::MouseY : EKeys::MouseX, IE_Axis, Am, 1)); if (Clk >= S.At + S.For) S.St = 2; } // MX=300 moves the mouse 300 counts
		else if (S.St == 1 && Clk >= S.At + S.For) { S.St = 2; InputKey(FInputKeyEventArgs::CreateSimulated(FKey(*S.Key), IE_Released, 0.f)); }
	}
}
// Automated capture: -dshots="6:3;9:0" saves a picture at 6 s with camera 3 and so on, then exits.
void ADriftPC::Shots(float Dt)
{
	if (!bWarm) { if (FApp::GetDeltaTime() < .1 && ScreenT > 1.5f) bWarm = true; else { if (Screen == EScreen::Playing && FParse::Param(FCommandLine::Get(), TEXT("dai"))) Car->bAI = true; return; } } DemoT += Dt; if (Screen == EScreen::Playing && FParse::Param(FCommandLine::Get(), TEXT("dai"))) { Car->bAI = true; Car->AI.aggression = World->AiPace(); }
	if (DemoT > 2) { FpsAcc += FApp::GetDeltaTime(); ++FpsN; FpsWorst = FMath::Max(FpsWorst, float(FApp::GetDeltaTime())); } if (ShotI >= ShotList.Num()) { if (DemoT > ShotList.Last().Key + 1) { UE_LOG(LogTemp, Display, TEXT("DRIFTR capture done: avg %.1f fps, worst frame %.1f ms, score %.0f, speed %.1f"), FpsN / FMath::Max(.001, FpsAcc), FpsWorst * 1000, Car->Score.total, Car->Sim.Speed()); ConsoleCommand(TEXT("quit")); } return; }
	if (ShotList[ShotI].Value >= 10) { if (DemoT > ShotList[ShotI].Key - .8f && GI()->S->Car != ShotList[ShotI].Value - 10) { GI()->S->Car = ShotList[ShotI].Value - 10; ApplyCar(true); Car->Place(World->Start, World->StartYaw); } } else if (DemoT > ShotList[ShotI].Key - .8f && ShotList[ShotI].Value >= 0) Car->Cam = ECam(ShotList[ShotI].Value); if (DemoT > ShotList[ShotI].Key) { FString N = TEXT("shot"); FParse::Value(FCommandLine::Get(), TEXT("dname="), N); FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Shots") / FString::Printf(TEXT("%s_%d.png"), *N, ShotI), true, false); ++ShotI; }
}
