#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "World/DriftWorld.h"
#include "DriftFX.generated.h"

/** Pooled, fully code-driven effects: ink smoke, sparks, exhaust flames and skid ribbons. */
UCLASS()
class ADriftFX : public AActor
{
	GENERATED_BODY()
public:
	ADriftFX(); void Init(EMood M, bool bSnowy); virtual void Tick(float Dt) override;
	void Smoke(const FVector& P, const FVector& V, float Size, const FLinearColor& Tint, float Life);
	void Spark(const FVector& P, const FVector& V, int32 N, const FLinearColor& C = FLinearColor(1, .55f, .12f));
	void Flame(const FVector& P, const FVector& Dir);
	void Skid(int32 Wheel, bool bOn, const FVector& P, const FVector& N, const FVector& Right, double Width, float Alpha, int32 Kind); // 0 rubber on the road, 1 dirt, 2 snow, where Alpha says how much the wheel slides
private:
	static constexpr int32 NS = 760, NK = 260, NF = 10; int32 Secs = 140, Seg = 28; double Step = 22; bool bSnow = false;
	struct FPuff { FVector P, V; float Size = 0, Age = 1, Life = 1, Rot = 0; FLinearColor C; }; TArray<FPuff> Puffs; int32 NextP = 0;
	struct FSpark { FVector P, V; float Age = 1, Life = 1; }; TArray<FSpark> Sparks; int32 NextK = 0;
	struct FFlame { FVector P, D; float Age = 1; }; TArray<FFlame> Flames; int32 NextF = 0;
	struct FTrail { bool bOn = false; int32 Sec = -1, N = 0; FVector Last; double Len = 0; TArray<FVector> V, Nn; TArray<FVector2D> UV; TArray<FLinearColor> C; }; FTrail Trail[4 * 13]; int32 NextSec = 0;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> SmokeI; UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> SparkI; UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> FlameI; UPROPERTY() TObjectPtr<UProceduralMeshComponent> SkidM; UPROPERTY() TArray<TObjectPtr<UObject>> Keep;
};
