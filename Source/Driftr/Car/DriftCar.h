#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "Car/CarMesh.h"
#include "Net/DriftNet.h"
#include "Sim/Traffic.h"
#include "DriftCar.generated.h"
class ADriftWorld; class ADriftFX; class UCarAudio; class UCameraComponent; class USpotLightComponent; class UPointLightComponent; class UProceduralMeshComponent; class USceneCaptureComponent2D; class UTextureRenderTarget2D;

enum class ECam : uint8 { Chase, Low, Hood, Director, Cockpit, Orbit };

UCLASS()
class ADriftCar : public APawn
{
	GENERATED_BODY()
public:
	float MirrorRate = 60; // mirror pictures a second, all mirrors together
	void SetQuality(int32 Q); // 0 low, 1 medium, 2 high
	ADriftCar(); virtual void Tick(float Dt) override;
	void Init(ADriftWorld* W, ADriftFX* F); void Configure(const drift::CarSpec& S, const drift::Tune& T, const FCarLook& L, bool bRebuild = true);
	void Place(const FVector& P, double Yaw); void ResetToCourse(); double CourseProgress() const;

	drift::Vehicle Sim; drift::Input In; drift::DriftAI AI; drift::DriftScore Score; bool bAI = false, bFrozen = false; ECam Cam = ECam::Chase; FCarLook Look;
	double OrbitYaw = 35, OrbitPitch = 9, OrbitDist = 560, OrbitSide = 0; FVector2D LookStick = FVector2D(0); FVector2D MouseLook = FVector2D(0); bool bLookBack = false; drift::Player AsPlayer() const; void HitTest(); float Shake = 0, Impact = 0, Lines = 0; int32 CourseHint = -1; double WallDist = 9;
	// Online. Peer >= 0: somebody else drives this car and it only follows what the network says
	int32 Peer = -1; uint8 Moved = 0; float Ghost = 0; double HitAt = -9, Heard = 0; float Volume = .7f; void InitPeer(int32 Id); void Report(drift::net::CarState& O) const; void PlaceGrid(int32 Slot); void Knocked(const drift::net::News& N); bool Seen() const { return bSeen; } ADriftFX* Fx() const { return FX; } int32 Hits() const { return NumHits; }
	UPROPERTY() TObjectPtr<UCarAudio> Audio; UPROPERTY() TObjectPtr<UCameraComponent> Camera;
private:
	void Collide(float Dt); void Effects(float Dt); void Visuals(float Dt); void UpdateCamera(float Dt); FLinearColor SmokeTint() const; void Snap();
	void Advance(float Dt); void Strike(const drift::Contact& C, int32 TrafficIndex); void ShowCabin(bool bOn); bool bCabin = false; FInterior Inside; FVector HeadG = FVector(0); double SteerVis = 0; public: double Hands = 0; private:
	void FollowPeer(float Dt); void StrikeCar(const drift::Contact& C, ADriftCar& O); void Crunch(const drift::V3& At, const drift::V3& N, double Vn, double Tl); drift::Obb Box() const; bool bSeen = false; int32 SeenMoved = -1, SeenPops = 0, SeenBlow = 0; drift::V3 Err, ErrV; bool bHeard = false;
	void Snowfall(float Dt); double SnowOn = 0, SnowSet = -1; UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> SnowM; // snow lying on the car, 0 to 1
	void Drive(float Dt); /* the driver at the wheel */ UPROPERTY() TObjectPtr<UProceduralMeshComponent> Arm[6]; // upper arm, forearm and hand, left then right
	void Mirrors(float Dt); int32 MirrorTick = 0; float MirrorWait = 0;
	
	UPROPERTY() TObjectPtr<USceneCaptureComponent2D> Rear[3]; UPROPERTY() TObjectPtr<UTextureRenderTarget2D> RearTex[3]; UPROPERTY() TObjectPtr<UProceduralMeshComponent> Caliper[4];
	UPROPERTY() TObjectPtr<UProceduralMeshComponent> Cabin; UPROPERTY() TObjectPtr<UProceduralMeshComponent> SteerW; UPROPERTY() TObjectPtr<UProceduralMeshComponent> Needles[2]; UPROPERTY() TObjectPtr<UPointLightComponent> Dome;
	UPROPERTY() TObjectPtr<UProceduralMeshComponent> Body; UPROPERTY() TObjectPtr<UProceduralMeshComponent> Wheels[4]; /* the rim, turning */ UPROPERTY() TObjectPtr<UProceduralMeshComponent> Tyres[4]; /* the tyre and the blurred rim, which look the same at any angle */ UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> BlurM[4]; float RimFade[4] = {}; UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> Mids; UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> TailM; UPROPERTY() TObjectPtr<USpotLightComponent> Head; UPROPERTY() TObjectPtr<UPointLightComponent> Tail; UPROPERTY() TObjectPtr<UPointLightComponent> Flash; UPROPERTY() TObjectPtr<UPointLightComponent> Glow; UPROPERTY() TObjectPtr<ADriftWorld> World; UPROPERTY() TObjectPtr<ADriftFX> FX;
	FCarKits Kits; drift::KeyShaper GripKeys; int32 NumResets = 0, NumHits = 0; double HeadYaw = 0; double SmokeAcc[4] = {}, PrevBack = 0, PrevBlow = 0, PrevAng = 0; FVector CamP, CamV, CamL; double CamYaw = 0, CamFov = 80, ShotT = 0, CamRoll = 0, StuckT = 0; int32 Shot = 0, ShotSide = 1; FVector ShotP; bool bSnap = true; float Time = 0;
};
