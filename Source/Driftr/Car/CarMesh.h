#pragma once
#include "Core/MeshKit.h"
#include "Sim/DriftSim.h"
#include "CarMesh.generated.h"

/** Everything cosmetic about a car. Saved with the player's garage. */
USTRUCT()
struct FCarLook
{
	GENERATED_BODY()
	UPROPERTY() int32 Paint = 0;
	UPROPERTY() int32 Paint2 = 1;
	UPROPERTY() int32 Livery = 0;
	UPROPERTY() int32 Finish = 0;
	UPROPERTY() int32 Kit = 1;
	UPROPERTY() int32 Wing = 1;
	UPROPERTY() int32 Hood = 0;
	UPROPERTY() int32 Wheel = 0;
	UPROPERTY() int32 Rim = 0;
	UPROPERTY() int32 Smoke = 0;
	UPROPERTY() int32 Under = 0;
	UPROPERTY() int32 Banner = 0;
	UPROPERTY() int32 Sticker = -1; // -1 in saves from before there were any: whatever the car comes with
};
struct FNamedColor { const TCHAR* Name; FLinearColor C; };
const TArray<FNamedColor>& PaintColors(); const TArray<FNamedColor>& SmokeColors(); const TArray<FNamedColor>& UnderColors();
extern const TArray<FString> LiveryNames, FinishNames, KitNames, WingNames, HoodNames, WheelNames, BannerNames, StickerNames;

enum ECarPart { CP_Paint, CP_Dark, CP_Glass, CP_Head, CP_Tail, CP_Metal, CP_Sign, CP_Num };
struct FCabin { double Xc = 1, Xrf = .3, Xrr = -.5, Xrb = -1, Cowl = .9, Rear = .95, Roof = 1.3, W = .85, Wr = .6; }; // greenhouse corners, X from the centre of gravity
struct FCarKits { FKit MirrorFace, Lining, Amber; /* indicators, front and back, for cars whose own ones have to blink */ int32 BodyIndices = 0; /* paint indices before the cabin shell starts */ FCabin Cabin; FLinearColor PaintCol = FLinearColor(.2f, .2f, .2f, 0); FKit P[CP_Num]; FVector Exhaust[2]; int32 NumExhaust = 1; double HalfW = 0.85, NoseX = 2, TailX = -2, RoofZ = 1.3; };
/** Body in metres. Origin is on the ground under the centre of gravity, X forward. */
void BuildCarBody(const drift::CarSpec& S, const FCarLook& L, FCarKits& Out, bool bFine = true); // bFine off: the lighter version used by traffic
void BuildCaliper(double Radius, double WidthMm, bool bRear, FKit& Out);
struct FInterior { FKit Dark, Glow, Steer, Needle, Door, Driver, Shell, Mirror[3], Visor, Lap, Upper, Fore, Hand[2]; FVector Eye, WheelP, Dial[2], MirrorP[3]; // Mirror 0 centre, 1 left, 2 right
	 double WheelTilt = 20, ArmL = .3; FVector Shoulder[2], Wrist[2]; /* the wrist in the frame of the steering wheel, 0 left, 1 right */ };
constexpr double HandTurn = 1.0; // radians the hands follow the wheel before it runs through them
void BuildInterior(const FCarKits& Body, FInterior& Out); void BuildDriver(const FCarKits& Body, FInterior& Out);
void BuildSticker(const FCarKits& Body, int32 Where, FKit& Out); // 1 doors, 2 bonnet, 3 rear window
/** Wheel in metres, spinning about Y with the outer face towards +Y. */
void BuildWheel(double Radius, double WidthMm, int32 Style, FKit& Rubber, FKit& Letters, FKit& Rim);
/** The same rim as the eye sees it at speed: every ring takes the average colour of what passes there. */
void BuildRimBlur(const FKit& Rim, FKit& Out);
