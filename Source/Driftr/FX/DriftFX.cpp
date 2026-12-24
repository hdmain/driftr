#include "FX/DriftFX.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"

static const FTransform Gone(FQuat::Identity, FVector(0, 0, -50000), FVector(.001));
ADriftFX::ADriftFX() { PrimaryActorTick.bCanEverTick = true; PrimaryActorTick.TickGroup = TG_PostUpdateWork; RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root")); }
void ADriftFX::Init(EMood Md, bool bSnowy)
{
	bSnow = bSnowy; if (bSnow) { Secs = 210; Seg = 72; Step = 40; } // tracks in snow stay: about 1500 m of them for one car
	const FMood& M = MoodDef(Md);
	auto Make = [&](UStaticMesh* S, int32 N, int32 Cd) { auto* I = NewObject<UInstancedStaticMeshComponent>(this); I->SetupAttachment(RootComponent); I->SetStaticMesh(S); I->SetCollisionEnabled(ECollisionEnabled::NoCollision); I->SetCastShadow(false); I->SetNumCustomDataFloats(Cd); I->bAffectDistanceFieldLighting = false; I->RegisterComponent(); TArray<FTransform> T; T.Init(Gone, N); I->AddInstances(T, false); return I; };
	FKit B; B.Col = FLinearColor::White; B.Blob(FVector(0), FVector(50), 9, .07, 3); UMaterialInstanceDynamic* Sm = DriftMID(this, TEXT("M_Smoke")); Sm->SetVectorParameterValue(TEXT("Light"), M.SmokeL); Sm->SetVectorParameterValue(TEXT("Shade"), M.SmokeS); const FVector Sd = FRotator(FMath::Max(35., M.SunEl), M.SunAz, 0).Vector(); Sm->SetVectorParameterValue(TEXT("Sun"), FLinearColor(Sd));
	UStaticMesh* S = FKit::ToMesh(this, { { &B, Sm } }); SmokeI = Make(S, NS, 4); Puffs.SetNum(NS);
	FKit K; K.Col = FLinearColor(1, .50f, .10f); K.Box(FVector(0), FVector(50, 1.1, 1.1)); UMaterialInstanceDynamic* Um = DriftMID(this, TEXT("M_Unlit")); Um->SetScalarParameterValue(TEXT("Glow"), 9); UStaticMesh* Ks = FKit::ToMesh(this, { { &K, Um } }); SparkI = Make(Ks, NK, 0); Sparks.SetNum(NK);
	FKit F; const FLinearColor Fc[3] = { {1,.16f,.02f},{1,.55f,.08f},{.55f,.75f,1} }; for (int32 i = 0; i < 3; ++i) { const double r = 9 - i * 2.6, l = 62 - i * 17; F.Col = Fc[i]; F.Cyl(FVector(0), FVector(l * .28, 0, 0), r * .55, r, 9, false); F.Cyl(FVector(l * .28, 0, 0), FVector(l, 0, 0), r, 0, 9, false); }
	UMaterialInstanceDynamic* Fm = DriftMID(this, TEXT("M_Unlit")); Fm->SetScalarParameterValue(TEXT("Glow"), 5); UStaticMesh* Fs = FKit::ToMesh(this, { { &F, Fm } }); FlameI = Make(Fs, NF, 0); Flames.SetNum(NF); Keep = { S, Ks, Fs, Sm, Um, Fm };
	SkidM = NewObject<UProceduralMeshComponent>(this); SkidM->SetupAttachment(RootComponent); SkidM->RegisterComponent(); SkidM->SetCollisionEnabled(ECollisionEnabled::NoCollision); SkidM->SetCastShadow(false); SkidM->SetTranslucentSortPriority(-5);
	TArray<FVector> V; V.Init(FVector(0, 0, -9000), (Seg + 1) * 2); TArray<FVector> Nn; Nn.Init(FVector::UpVector, V.Num()); TArray<FVector2D> Uv; Uv.SetNumZeroed(V.Num()); TArray<FLinearColor> C; C.Init(FLinearColor(0, 0, 0, 0), V.Num()); TArray<int32> I; for (int32 s = 0; s < Seg; ++s) { const int32 a = s * 2; I.Append({ a, a + 2, a + 1, a + 1, a + 2, a + 3 }); }
	for (int32 s = 0; s < Secs; ++s) { SkidM->CreateMeshSection_LinearColor(s, V, I, Nn, Uv, C, {}, false, false); SkidM->SetMaterial(s, DriftMat(bSnow ? TEXT("M_Track") : TEXT("M_Skid"))); }
}
void ADriftFX::Smoke(const FVector& P, const FVector& V, float S, const FLinearColor& T, float L) { FPuff& Q = Puffs[NextP]; NextP = (NextP + 1) % NS; Q.P = P; Q.V = V; Q.Size = S; Q.Age = 0; Q.Life = L; Q.C = T; Q.Rot = FMath::FRandRange(0.f, 360.f); }
void ADriftFX::Spark(const FVector& P, const FVector& V, int32 N, const FLinearColor&) { for (int32 i = 0; i < N; ++i) { FSpark& Q = Sparks[NextK]; NextK = (NextK + 1) % NK; Q.P = P; Q.V = V * FMath::FRandRange(.3f, 1.f) + FMath::VRand() * FMath::FRandRange(60.f, 330.f) + FVector(0, 0, FMath::FRandRange(40.f, 330.f)); Q.Age = 0; Q.Life = FMath::FRandRange(.18f, .60f); } }
void ADriftFX::Flame(const FVector& P, const FVector& D) { FFlame& F = Flames[NextF]; NextF = (NextF + 1) % NF; F.P = P; F.D = D; F.Age = 0; }
void ADriftFX::Skid(int32 W, bool bOn, const FVector& P, const FVector& N, const FVector& R, double Wd, float A, int32 Kind)
{
	FTrail& T = Trail[W]; if (!bOn) { T.bOn = false; return; }
	const bool Sn = Kind == 2; const FLinearColor C = Sn ? FMath::Lerp(FLinearColor(.40f, .45f, .54f, .92f), FLinearColor(.15f, .16f, .185f, 1), FMath::Clamp(A, 0.f, 1.f)) : Kind == 1 ? FLinearColor(.075f, .05f, .035f, A * .8f) : FLinearColor(.006f, .005f, .009f, A); const FVector Q = P + N * (Sn ? 2.0 : 1.6);
	auto Row = [&](int32 i, const FVector& X, FLinearColor Cc) { for (int32 e = 0; e < 2; ++e) { const int32 k = i * 2 + e; T.V[k] = X + R * (e ? .5 : -.5) * Wd; T.Nn[k] = Sn ? (N + R * (e ? -.38 : .38)).GetSafeNormal() : N; T.UV[k] = FVector2D(e, T.Len * .01); T.C[k] = Cc; } };
	const bool bNew = !T.bOn || T.Sec < 0 || T.N >= Seg; if (T.bOn && FVector::DistSquared(Q, T.Last) < Step * Step) return; if (T.bOn && FVector::DistSquared(Q, T.Last) > 600 * 600) { T.bOn = false; return; }
	if (bNew) { const bool Cont = T.bOn; TArray<FVector> Ev; if (Cont) { Ev = { T.V[T.N * 2], T.V[T.N * 2 + 1] }; } const FLinearColor Lc = Cont ? T.C[T.N * 2] : FLinearColor(C.R, C.G, C.B, 0); T.Sec = NextSec; NextSec = (NextSec + 1) % Secs; T.N = 0; T.V.SetNum((Seg + 1) * 2); T.Nn.SetNum(T.V.Num()); T.UV.SetNum(T.V.Num()); T.C.SetNum(T.V.Num()); Row(0, Cont ? T.Last : Q, Lc); if (Cont) { T.V[0] = Ev[0]; T.V[1] = Ev[1]; } T.bOn = true; if (!Cont) { T.Last = Q; for (int32 i = 1; i <= Seg; ++i) Row(i, Q, FLinearColor(C.R, C.G, C.B, 0)); return; } }
	T.Len += FVector::Dist(Q, T.Last); ++T.N; for (int32 i = T.N; i <= Seg; ++i) Row(i, Q, C); T.Last = Q; SkidM->UpdateMeshSection_LinearColor(T.Sec, T.V, T.Nn, T.UV, T.C, {}, false);
}
void ADriftFX::Tick(float Dt)
{
	Super::Tick(Dt); Dt = FMath::Min(Dt, .05f); if (!SmokeI) return; static thread_local TArray<FTransform> X; X.SetNum(NS, EAllowShrinking::No); TArray<float> Cd; Cd.SetNumUninitialized(NS * 4);
	for (int32 i = 0; i < NS; ++i)
	{
		FPuff& P = Puffs[i]; if (P.Age < 1) { P.Age += Dt / P.Life; P.V *= FMath::Exp(-Dt * 1.9f); P.V.Z += 34 * Dt; P.P += P.V * Dt; P.Rot += Dt * 22; }
		if (P.Age >= 1) X[i] = Gone; else { const float g = P.Size * (.28f + 1.0f * (1 - FMath::Pow(1 - P.Age, 2.6f))); X[i] = FTransform(FRotator(P.Rot * .4f, P.Rot, 0), P.P + FVector(0, 0, g * 32), FVector(g, g, g * .86f)); }
		Cd[i * 4] = P.Age; Cd[i * 4 + 1] = P.C.R; Cd[i * 4 + 2] = P.C.G; Cd[i * 4 + 3] = P.C.B;
	}
	SmokeI->SetCustomData(0, NS - 1, Cd, false); SmokeI->BatchUpdateInstancesTransforms(0, X, true, true, false);
	TArray<FTransform> K; K.SetNum(NK); for (int32 i = 0; i < NK; ++i) { FSpark& S = Sparks[i]; if (S.Age < 1) { S.Age += Dt / S.Life; S.V.Z -= 900 * Dt; S.P += S.V * Dt; } K[i] = S.Age >= 1 ? Gone : FTransform(S.V.ToOrientationQuat(), S.P, FVector(FMath::Clamp(S.V.Size() * .00055, .05, .6), 1 - S.Age * .7, 1 - S.Age * .7)); } SparkI->BatchUpdateInstancesTransforms(0, K, true, true, true);
	TArray<FTransform> F; F.SetNum(NF); for (int32 i = 0; i < NF; ++i) { FFlame& Q = Flames[i]; Q.Age += Dt / .10f; const double s = Q.Age < 1 ? (1.25 - Q.Age) * FMath::FRandRange(.8f, 1.25f) : 0; F[i] = s <= 0 ? Gone : FTransform(Q.D.ToOrientationQuat(), Q.P, FVector(s, s, s)); } FlameI->BatchUpdateInstancesTransforms(0, F, true, true, true);
}
