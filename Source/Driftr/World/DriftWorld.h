#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Core/MeshKit.h"
#include "Net/DriftNet.h"
#include "Sim/Traffic.h"
#include "DriftWorld.generated.h"
class ADriftCar; class UInstancedStaticMeshComponent; class UStaticMeshComponent; class UPointLightComponent; class UPostProcessComponent; class UProceduralMeshComponent;

enum class EPlace : uint8 { Touge, City, Docks, Highway, Circuit, Snow, Airfield, Biedronka }; constexpr int32 NumPlaces = 8, NumMoods = 5; enum class EMood : uint8 { Sunset, Midnight, Sakura, Storm, Snow };
struct FMood
{
	const TCHAR *Name, *Jp; double SunEl, SunAz; FLinearColor Sun; float SunI; FLinearColor Zenith, Mid, Horizon, CloudCol, CloudShade; float Cover, Stars, SunSize, Halo, SkyI;
	FLinearColor Fog; float FogD; float Wet; bool Lamps; FLinearColor ShadowTint, SmokeL, SmokeS; float Lit, Exposure; int32 Weather; // 0 none 1 petals 2 rain
};
const FMood& MoodDef(EMood M); extern const TCHAR* PlaceNames[NumPlaces]; extern const TCHAR* PlaceBlurb[NumPlaces]; const TCHAR* MoodName(int32 Place, int32 Mood);
struct FClipZone { FVector P; double R = 350, Cool = 0, Flash = 0; UProceduralMeshComponent* Mesh = nullptr; };

UCLASS()
class ADriftWorld : public AActor
{
	GENERATED_BODY()
public:
	ADriftWorld();
	virtual void Tick(float Dt) override;
	void Build(EPlace P, EMood M);
	drift::Ground QueryGround(const drift::V3& From, const drift::V3& Down, double Len) const;
	bool WallRay(const FVector& A, const FVector& B, FHitResult& H) const;
	void HitCones(const FVector& P, const FVector& Vel, double R);

	drift::net::Client* Net = nullptr; TArray<ADriftCar*> Others; // online: the connection, and everybody else's cars
	drift::Course Course; EPlace Place = EPlace::Touge; EMood Mood = EMood::Sunset; TArray<FClipZone> Clips; FVector Start; double StartYaw = 0;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> PPCel; UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> PPInk; UPROPERTY() TObjectPtr<UPostProcessComponent> PP;
	bool WolfView(FVector& At, FVector& N) const { if (Spots.IsEmpty()) return false; At = Spots[0].P; N = Spots[0].N; return true; } // for looking at one of them in a test
	bool Snowy() const { return Place == EPlace::Snow || Mood == EMood::Snow; } // snow on the ground
	bool Snowing() const { return Mood == EMood::Snow || (Place == EPlace::Snow && Mood != EMood::Sakura); }
	double AiPace() const { return Snowy() ? (Place == EPlace::Touge ? .42 : .5) : (Place == EPlace::Touge ? .78 : (Place == EPlace::Biedronka ? .85 : 1)); }
	double RoadGrip = 1; drift::SolidSet Solids; drift::Traffic Traffic; void StartTraffic(const drift::Player& P); void StepTraffic(float Dt, const drift::Player& P);
private:
	enum ECol { NoCol, GroundCol, WallCol };
	UProceduralMeshComponent* Add(const FKit& K, UMaterialInterface* M, ECol C = NoCol, bool bShadow = true, FName Tag = NAME_None);
	UInstancedStaticMeshComponent* Inst(UStaticMesh* S, const TArray<FTransform>& T, float Cull = 0, bool bShadow = true, UMaterialInterface* M = nullptr);
	UPointLightComponent* Lamp(const FVector& P, const FLinearColor& C, float Cd, float RadiusM, bool bSpot = false);
	UMaterialInstanceDynamic* Surf(float Grain = .6f, float Rough = .8f, float Emis = 6, float Rand = .3f);
	void Sky(); void BuildTouge(); void BuildCity(); void BuildDocks(); void BuildHighway(); void BuildCircuit(); void BuildSnow(); void BuildAirfield(); void BuildBiedronka(); UMaterialInstanceDynamic* SignMat(const TCHAR* Tex, float Glow); void Wolves(); void MakeTraffic(); void ShowTraffic(); void RoadLights(); void SolidBox(FKit& Wall, const FVector& C, const FVector& H, const FQuat& Q = FQuat::Identity); void SolidPost(const FVector& C, double R, double H); void Mountains(double Dist, double Lift, int32 NumLay, double FujiAz, const FVector& Mid = FVector::ZeroVector); void AddClip(const FVector& P, double R); void Weather(float Dt);
	void Sign(FKit& K, const FVector& C, const FVector& N, double W, double H, bool bVertical, int32 Idx); void ParkedCars(const TArray<FTransform>& T);
	void Cones(const TArray<FVector>& P);
	double Height(double x, double y, double* D = nullptr) const;
	UStaticMesh* TreeMesh(int32 Kind, int32 Seed);
	UPROPERTY() TArray<TObjectPtr<UObject>> Keep; UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> TrafficC; UPROPERTY() TArray<TObjectPtr<UStaticMesh>> TrafficMesh; UPROPERTY() TArray<TObjectPtr<UPointLightComponent>> RoadLamp; UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> TailMat[2]; UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> BlinkMat[2]; TArray<int32> TrafficLit; UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> TrafficPaint; TArray<TArray<int32>> TrafficCols; /* which of those each model may wear */ TArray<FVector> LampHead; int32 LampAt = -1; FKit BoardKit; struct FSpot { FVector P, N; double Size; }; TArray<FSpot> Spots; FKit WolfKit; /* the wolf: places it may turn up, and parked cars that wear it */
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> WeatherISM; UPROPERTY() TObjectPtr<UStaticMeshComponent> RainC; UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> RainM; FVector RainEye = FVector::ZeroVector, RainVel = FVector::ZeroVector, RainFall = FVector::ZeroVector; UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> ConeISM; UPROPERTY() TObjectPtr<UProceduralMeshComponent> Ferris;
	struct FFlake { FVector P; double Ph; }; TArray<FFlake> Flakes; struct FCone { FVector P, V; FRotator R, W; bool bMove; }; TArray<FCone> ConeS; FRandomStream Rng{ 8610 }; int32 NumLamps = 0;
};
