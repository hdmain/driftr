#pragma once
#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SaveGame.h"
#include "Car/CarMesh.h"
#include "Net/DriftNet.h"
#include "Sim/WheelMap.h"
#include "World/DriftWorld.h"
#include "DriftGame.generated.h"
class ADriftCar; class ADriftFX; class SDriftUI; class UAudioComponent;

enum class EScreen : uint8 { Title, Main, Drive, Garage, Tune, Settings, Playing, Paused, Results, Online, Room, Wheel, Lobby, Direct };
inline bool NetMenu(EScreen S) { return S == EScreen::Online || S == EScreen::Lobby || S == EScreen::Direct; } // the menus where nobody is connected yet
extern const TArray<FString> ModeNames, AssistNames, CamNames;

USTRUCT() struct FCarSave { GENERATED_BODY() UPROPERTY() FCarLook Look; UPROPERTY() TArray<double> Tune; };
UCLASS() class UDriftSave : public USaveGame
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Version = 1; // set to 2 on first load, see Init
	 UPROPERTY() TMap<FString, FCarSave> Cars; UPROPERTY() TMap<FString, double> Best; UPROPERTY() double Rep = 0; UPROPERTY() double LongestDrift = 0;
	UPROPERTY() int32 Car = 1; UPROPERTY() int32 Place = 0; UPROPERTY() int32 Mood = 0; UPROPERTY() int32 Mode = 0; UPROPERTY() int32 Assist = 2; UPROPERTY() bool bAuto = true; UPROPERTY() float VolCar = .7f; UPROPERTY() float VolMusic = .5f; UPROPERTY() int32 Cam = 0; UPROPERTY() bool bInk = true; UPROPERTY() bool bMph = false; UPROPERTY() float MouseLook = 1; UPROPERTY() int32 FpsCap = 5; UPROPERTY() int32 Gfx = 1; UPROPERTY() bool bFps = false; UPROPERTY() bool bMouseInv = false; UPROPERTY() float HudSize = .7f;
	UPROPERTY() float WheelSens = 1.25f; UPROPERTY() float WheelCurve = 1; UPROPERTY() float WheelDead = 0; UPROPERTY() float WheelBrake = 1.2f; UPROPERTY() float WheelForce = .7f; UPROPERTY() int32 WheelBox = 0; UPROPERTY() TArray<int32> WheelBinds;
	UPROPERTY() FString NetName = TEXT("DRIVER"); UPROPERTY() FString NetAddr; UPROPERTY() FString NetCode; UPROPERTY() FString HostCode; UPROPERTY() int32 HostMax = 7; UPROPERTY() FString LobbyName; UPROPERTY() FString LobbyServer = TEXT("89.144.32.219"); UPROPERTY() bool bHostHit = true; UPROPERTY() bool bHostTraffic = true;
};
drift::Tune DefaultTune(const drift::CarSpec& S); FCarLook DefaultLook(int32 Car);

UCLASS() class UDriftGameInstance : public UGameInstance
{
	GENERATED_BODY()
public:
	virtual void Init() override; void Save(); UPROPERTY() TObjectPtr<UDriftSave> S; TArray<drift::Tune> Tunes; TArray<FCarLook> Looks; bool bGoPlay = false; EScreen Open = EScreen::Title;
	FString BestKey() const { return FString::Printf(TEXT("%d_%d"), S->Place, S->Mode) + (S->Place ? TEXT("") : TEXT("_wide")); }
	// Online. The connection lives here because it has to outlast a change of map
	drift::net::Client Net; drift::net::Finder Find; drift::net::Hall Hall; FString LobbyCode; void ToHall(); void Enter(const drift::net::Lobby& L); void Create(); bool bRace = false; int32 RaceSeen = 0, MapSeen = 0; FString NetError; int32 HostPort = 0; struct FLine { FString T; FLinearColor C; double At; }; TArray<FLine> Chat;
	bool Online() const { return Net.Online() && MapSeen; } int32 Mode() const { return Net.Online() ? (bRace ? 2 : 0) : S->Mode; } bool Hosting() const { return HostPort > 0; } drift::net::Identity Me() const; void Tell(const FString& T, const FLinearColor& C = FLinearColor(.86f, .90f, .95f));
	void Host(); void Join(const FString& Addr, const FString& Code); void Quit(); virtual void Shutdown() override;
private:
	void StopServer(); FProcHandle Server; void* ToServer = nullptr; FTSTicker::FDelegateHandle Pump;
};
/** Passes typed letters on to the menus. */
UCLASS() class UDriftViewport : public UGameViewportClient { GENERATED_BODY() public: virtual bool InputChar(FViewport* V, int32 Id, TCHAR C) override; };
UCLASS() class ADriftGameMode : public AGameModeBase { GENERATED_BODY() public: ADriftGameMode(); virtual void StartPlay() override; UPROPERTY() TObjectPtr<ADriftWorld> World; UPROPERTY() TObjectPtr<ADriftFX> FX; UPROPERTY() TObjectPtr<ADriftCar> Car; };

struct FRow { FString Label, Hint; TFunction<FString()> Val; TFunction<void(int32)> Adj; TFunction<void()> Act; TFunction<double()> Bar; bool bHead = false; FString* Edit = nullptr; int32 Most = 16; uint32 Id = 0; };
struct FPopup { FString Jp, En; FLinearColor C; float T = 0, Life = 1.5f, Big = 1; };

UCLASS() class ADriftPC : public APlayerController
{
	GENERATED_BODY()
public:
	ADriftPC(); virtual void BeginPlay() override; virtual void EndPlay(const EEndPlayReason::Type R) override; virtual void Tick(float Dt) override; void Attach(ADriftWorld* W, ADriftCar* C);
	void Go(EScreen S); UDriftGameInstance* GI() const; int32 Sel = 0, Scroll = 0; TArray<FRow> Rows; EScreen Screen = EScreen::Title; TArray<FPopup> Popups; double Timer = 0, RunTime = 0, Countdown = 0, FinalScore = 0; bool bNewBest = false, bPad = false; float Fade = 1, ScreenT = 0;
	UPROPERTY() TObjectPtr<ADriftCar> Car; UPROPERTY() TObjectPtr<ADriftWorld> World; UPROPERTY() TArray<TObjectPtr<UTexture2D>> MapTex; bool Touring() const;
	FString* Edit = nullptr; int32 EditMost = 0; bool bChat = false; void TypeChar(TCHAR C); // a line of text being written
	UPROPERTY() TObjectPtr<ADriftCar> Others[12]; int32 KickAsk = -1; int32 RoomPlace = 0, RoomMood = 0; float MapGo = 0, MapWait = 0; void TravelAll();
	// The steering wheel. Dev: what the player steers with, 0 keys, 1 pad, 2 wheel
	int32 Dev = 0, BindSlot = -1; drift::WheelRaw Wh, WhWas; FString WhName; bool bWhForce = false; double WhGas = 0, WhBrake = 0, WhClutch = 0, WhSteer = 0; int32 Gate() const; double WhRead(int32 Slot) const { return drift::ReadBind(Wh, GI()->S->WheelBinds[Slot]); }
private:
	void WheelTick(float Dt); void WheelRows(); bool WhHit(int32 Slot) const { const int32 c = GI()->S->WheelBinds[Slot]; return !Wh.asleep && WhWas.devs && !WhWas.asleep && drift::ReadBind(Wh, c) > .5 && drift::ReadBind(WhWas, c) <= .5; } bool WhBtn(int32 c) const { return Wh.btn[c] && !WhWas.btn[c] && WhWas.devs; } drift::WheelRaw WhRef, BindFrom; drift::GearHand Hand; double GrindT = 0, SayT = 0;
	void NetTick(float Dt); void SyncCars(); void StopEdit() { Edit = nullptr; bChat = false; EditEnd = GFrameCounter; } EScreen PauseScreen() const { return GI()->Online() ? EScreen::Room : EScreen::Paused; } uint32 OthersRev[12] = {}; uint64 EditEnd = 0; FString EditWas, ChatBuf, NetSig; double RaceDist = 0, RaceAt = 0;
	void BuildRows(); void MenuInput(float Dt); void DriveInput(float Dt); void Events(); void Load(bool bPlay); void ApplyCar(bool bMesh); int32 FpsNow = -1; void ApplySettings(); void Finish(); void StartRun(); void Shots(float Dt); void Script(); void Tour(); double LookIdle = 9; int32 LastCam = 0; void PlayMusic();
	TSharedPtr<SDriftUI> UI; UPROPERTY() TObjectPtr<UAudioComponent> Music; drift::KeyShaper Keys; double Repeat = 0, Steer = 0, Thr = 0, Brk = 0, StartS = 0; FString Demo; TArray<TPair<float, int32>> ShotList; float DemoT = 0; int32 ShotI = 0; bool bWarm = false; double FpsAcc = 0; int32 FpsN = 0; float FpsWorst = 0;
};
