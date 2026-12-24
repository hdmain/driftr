#include "World/DriftWorld.h"
#include "Car/CarMesh.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialParameterCollection.h"
#include "ProceduralMeshComponent.h"

using FL = FLinearColor;
static FL Mix(const FL& A, const FL& B, float T) { return A + (B - A) * T; }
static FL Hot(FL C, float E = 1) { C.A = E; return C; }
static FL Mat(float R, float G, float B) { return FL(R, G, B, 0); }
static FVector U(const drift::V3& P) { return FVector(P.x, P.y, P.z) * 100; }
static FVector D3(const drift::V3& P) { return FVector(P.x, P.y, P.z); }
const TCHAR* PlaceNames[NumPlaces] = { TEXT("KUROKAMI PASS"), TEXT("SHINMACHI WARD"), TEXT("KAMOME DOCKS"), TEXT("BAYLINE EXPRESSWAY"), TEXT("HOSHINO CIRCUIT"), TEXT("SHIRAYUKI SNOWFIELD"), TEXT("TSUBAME AIRFIELD"), TEXT("BIEDRONKA") };
const TCHAR* PlaceBlurb[NumPlaces] = { TEXT("Wide mountain road from summit to valley. Big hairpins and three open lots."), TEXT("Downtown street grid. Tight corners between shops and towers."), TEXT("Open harbour lot with a flowing course. The place to learn drifting."), TEXT("Eight lanes round the bay with live traffic. Flat out and close passes."), TEXT("A real race track: pit straight, hairpin, esses, kerbs and grandstands."), TEXT("Packed snow round a frozen lake. Little grip, long gentle slides."), TEXT("A runway, a taxiway and a wide apron. Room for top speed and huge drifts."), TEXT("A big supermarket car park, blocks of flats and patched Polish streets.") };
const TCHAR* MoodName(int32 P, int32 M) { return P == int32(EPlace::Snow) && M == int32(EMood::Storm) ? TEXT("SNOWSTORM") : MoodDef(EMood(M)).Name; }

const FMood& MoodDef(EMood M)
{
	// name, jp, sun elevation/azimuth/colour/strength, zenith, mid, horizon, cloud lit/shade, cover, stars, sun size, halo, sky light, fog colour/density, wetness, lamps, (unused), smoke lit/shade, lit windows, exposure, weather
	static const FMood Def[NumMoods] = {
		{ TEXT("GOLDEN HOUR"), TEXT(""), 11, 62, {1,.66f,.40f}, 7.5f, {.10f,.19f,.42f}, {.42f,.44f,.56f}, {1.05f,.66f,.40f}, {1.15f,.80f,.60f}, {.34f,.32f,.42f}, .52f, 0, .022f, 1.0f, 1.25f, {.72f,.54f,.42f}, .008f, 0, true, {1,1,1}, {.95f,.84f,.74f}, {.50f,.45f,.48f}, .22f, .1f, 0 },
		{ TEXT("NIGHT"), TEXT(""), 38, 70, {.55f,.68f,1}, .9f, {.004f,.007f,.018f}, {.012f,.018f,.040f}, {.070f,.062f,.075f}, {.045f,.050f,.070f}, {.012f,.014f,.024f}, .48f, .9f, .012f, .25f, 1.7f, {.030f,.032f,.048f}, .009f, .45f, true, {1,1,1}, {.42f,.44f,.50f}, {.12f,.13f,.17f}, .34f, .55f, 0 },
		{ TEXT("CLEAR DAY"), TEXT(""), 42, 40, {1,.95f,.86f}, 8.5f, {.07f,.20f,.55f}, {.24f,.46f,.82f}, {.68f,.80f,.92f}, {1.15f,1.12f,1.08f}, {.55f,.62f,.74f}, .50f, 0, .014f, .45f, 1.35f, {.58f,.70f,.84f}, .004f, 0, false, {1,1,1}, {.98f,.98f,.98f}, {.62f,.66f,.72f}, .04f, -.35f, 0 },
		{ TEXT("RAIN"), TEXT(""), 48, 250, {.72f,.82f,.92f}, 1.3f, {.040f,.052f,.068f}, {.070f,.088f,.108f}, {.13f,.155f,.175f}, {.14f,.16f,.18f}, {.050f,.060f,.072f}, .80f, 0, .001f, .10f, 1.7f, {.085f,.102f,.118f}, .015f, 1, true, {1,1,1}, {.50f,.54f,.58f}, {.20f,.23f,.27f}, .42f, .45f, 2 },
		{ TEXT("SNOW"), TEXT(""), 34, 55, {.92f,.95f,1}, 2.1f, {.20f,.25f,.33f}, {.30f,.36f,.44f}, {.46f,.51f,.58f}, {.52f,.56f,.62f}, {.27f,.31f,.38f}, .82f, 0, .001f, .10f, 1.35f, {.40f,.45f,.52f}, .012f, 0, true, {1,1,1}, {.86f,.89f,.94f}, {.48f,.53f,.60f}, .30f, .0f, 1 } };
	return Def[int32(M)];
}

ADriftWorld::ADriftWorld() { PrimaryActorTick.bCanEverTick = true; RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root")); RootComponent->SetMobility(EComponentMobility::Movable); }

UProceduralMeshComponent* ADriftWorld::Add(const FKit& K, UMaterialInterface* M, ECol C, bool bShadow, FName Tag)
{
	if (K.Empty()) return nullptr;
	UProceduralMeshComponent* P = NewObject<UProceduralMeshComponent>(this); P->bUseAsyncCooking = false; P->bUseComplexAsSimpleCollision = true; P->SetupAttachment(RootComponent); P->RegisterComponent();
	P->SetCollisionEnabled(C == NoCol ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryOnly); P->SetCollisionResponseToAllChannels(ECR_Ignore); if (C != NoCol) P->SetCollisionResponseToChannel(C == GroundCol ? ECC_Visibility : ECC_Camera, ECR_Block);
	K.ToSection(P, 0, M, C != NoCol); P->SetCastShadow(bShadow); if (!Tag.IsNone()) P->ComponentTags.Add(Tag); return P;
}
static double InstSum = 0; // for -dsolids
UInstancedStaticMeshComponent* ADriftWorld::Inst(UStaticMesh* S, const TArray<FTransform>& T, float Cull, bool bShadow, UMaterialInterface* M)
{ for (int32 i = 0; i < T.Num(); ++i) { const FTransform& q = T[i]; InstSum += q.GetScale3D().X * (i % 97 + 1) + q.GetScale3D().Y * 3 + q.GetRotation().Rotator().Yaw * .01 * (i % 89 + 1) + q.GetLocation().X * .001; }
	UInstancedStaticMeshComponent* I = NewObject<UInstancedStaticMeshComponent>(this); I->SetupAttachment(RootComponent); I->SetStaticMesh(S); if (M) I->SetMaterial(0, M); I->SetCollisionEnabled(ECollisionEnabled::NoCollision); I->SetCastShadow(bShadow);
	if (Cull > 0) I->SetCullDistances(Cull * 80, Cull * 100); I->RegisterComponent(); if (T.Num()) I->AddInstances(T, false); return I;
}
UPointLightComponent* ADriftWorld::Lamp(const FVector& P, const FL& C, float Cd, float R, bool bSpot)
{
	if (NumLamps++ > 190) return nullptr; UPointLightComponent* L = bSpot ? NewObject<USpotLightComponent>(this) : NewObject<UPointLightComponent>(this); L->SetupAttachment(RootComponent); L->SetIntensityUnits(ELightUnits::Candelas);
	L->SetIntensity(Mood == EMood::Snow ? Cd * .22f : Cd); /* it is day, and snow throws everything back */ L->SetLightColor(C); L->SetAttenuationRadius(R * 100); L->SetCastShadows(false); L->MaxDrawDistance = 17000; L->MaxDistanceFadeRange = 4000; L->SetSpecularScale(.6f);
	if (USpotLightComponent* S = Cast<USpotLightComponent>(L)) { S->SetOuterConeAngle(66); S->SetInnerConeAngle(38); S->SetRelativeRotation(FRotator(-90, 0, 0)); } L->SetRelativeLocation(P); L->RegisterComponent(); return L;
}
UMaterialInstanceDynamic* ADriftWorld::Surf(float G, float R, float E, float Rd)
{
	UMaterialInstanceDynamic* M = DriftMID(this, TEXT("M_Surface")); M->SetScalarParameterValue(TEXT("Grain"), G); M->SetScalarParameterValue(TEXT("Rough"), R); M->SetScalarParameterValue(TEXT("Emis"), E); M->SetScalarParameterValue(TEXT("RandomTint"), Rd); Keep.Add(M); return M;
}
drift::Ground ADriftWorld::QueryGround(const drift::V3& F, const drift::V3& Dn, double Len) const
{
	drift::Ground G; FHitResult H; const FVector A = U(F), B = A + D3(Dn) * Len * 100;
	if (!GetWorld()->LineTraceSingleByChannel(H, A, B, ECC_Visibility)) return G;
	G.hit = true; G.p = drift::V3(H.ImpactPoint.X * .01, H.ImpactPoint.Y * .01, H.ImpactPoint.Z * .01); FVector N = H.ImpactNormal; if (N.Z < 0) N = -N; G.n = drift::V3(N.X, N.Y, N.Z);
	const bool Sn = Snowy(); const bool Dirt = H.Component.IsValid() && H.Component->ComponentHasTag(TEXT("Dirt")); G.grip = Sn ? (Dirt ? .42 : RoadGrip) : (Dirt ? .62 : RoadGrip); G.drag = Dirt ? 1 : 0; G.surface = Dirt || Sn; return G;
}
bool ADriftWorld::WallRay(const FVector& A, const FVector& B, FHitResult& H) const { return GetWorld()->LineTraceSingleByChannel(H, A, B, ECC_Camera); }

// Solid things exist twice: a wall the sight lines can hit, and an exact shape the car body collides with
void ADriftWorld::SolidBox(FKit& K, const FVector& C, const FVector& H, const FQuat& Q) { K.Box(C, H, Q); Solids.Box(C.X * .01, C.Y * .01, FMath::DegreesToRadians(Q.Rotator().Yaw), H.X * .01, H.Y * .01, (C.Z - H.Z) * .01, (C.Z + H.Z) * .01); }
void ADriftWorld::SolidPost(const FVector& C, double R, double H) { Solids.Post(C.X * .01, C.Y * .01, R * .01, C.Z * .01, (C.Z + H) * .01); }

void ADriftWorld::Sign(FKit& K, const FVector& C, const FVector& N, double W, double H, bool bV, int32 Idx)
{
	const FVector R = FVector::CrossProduct(N, FVector::UpVector).GetSafeNormal() * W * .5, Z(0, 0, H * .5); const double cu = bV ? 1 / 8. : 1 / 4., cv = bV ? .5 : 1 / 8.; const int32 Nc = bV ? 8 : 4, i = Idx % Nc, j = Idx / Nc, e = 0;
	const double p = .004; K.Quad(C - R - Z, C + R - Z, C + R + Z, C - R + Z, N, FVector2D(i * cu + p, (j + 1) * cv - p + e), FVector2D((i + 1) * cu - p, j * cv + p));
}
void ADriftWorld::AddClip(const FVector& P, double R)
{
	FKit K; K.Col = FL(1, .55f, .12f, .7f); for (int32 J = 0; J < 40; ++J) for (int32 Q = 0; Q < 2; ++Q) { const double a = 2 * PI * J / 40, b = 2 * PI * (J + (Q ? .55 : 1)) / 40, r0 = Q ? R * .55 : R * .93, r1 = Q ? R * .62 : R; auto E = [&](double t, double r) { return FVector(cos(t) * r, sin(t) * r, 0); }; K.Quad(E(a, r0), E(b, r0), E(b, r1), E(a, r1), FVector::UpVector); }
	UMaterialInstanceDynamic* M = DriftMID(this, TEXT("M_Glow")); M->SetScalarParameterValue(TEXT("Glow"), 1.6f); UProceduralMeshComponent* C = Add(K, M, NoCol, false);
	FHitResult H; FVector N = FVector::UpVector, Q = P; if (GetWorld()->LineTraceSingleByChannel(H, P + FVector(0, 0, 300), P - FVector(0, 0, 500), ECC_Visibility)) { Q = H.ImpactPoint; N = H.ImpactNormal.Z < 0 ? -H.ImpactNormal : H.ImpactNormal; }
	C->SetWorldLocationAndRotation(Q + N * 5, FRotationMatrix::MakeFromZ(N).ToQuat()); FClipZone Z; Z.P = Q; Z.R = R; Z.Mesh = C; Clips.Add(Z);
}

void ADriftWorld::Sky()
{
	const FMood& M = MoodDef(Mood); const FRotator Sr(M.SunEl, M.SunAz, 0); const FVector Sd = Sr.Vector(); const bool City = Place == EPlace::City;
	UDirectionalLightComponent* L = NewObject<UDirectionalLightComponent>(this); L->SetupAttachment(RootComponent); L->SetWorldRotation((-Sd).Rotation()); L->SetIntensity(M.SunI); L->SetLightColor(M.Sun); L->DynamicShadowDistanceMovableLight = Place == EPlace::Highway ? 22000 : 16000; L->DynamicShadowCascades = 4; L->CascadeDistributionExponent = 2.6f; L->ShadowBias = .6f; L->SetLightSourceAngle(.3f); L->RegisterComponent();
	UMaterialInstanceDynamic* S = DriftMID(this, TEXT("M_Sky")); Keep.Add(S); auto V = [&](const TCHAR* N, FL C) { S->SetVectorParameterValue(N, C); }; auto F = [&](const TCHAR* N, float C) { S->SetScalarParameterValue(N, C); };
	V(TEXT("Zenith"), M.Zenith); V(TEXT("Mid"), M.Mid); V(TEXT("Horizon"), M.Horizon); V(TEXT("Sun"), FL(Sd)); V(TEXT("SunCol"), M.Sun * (Mood == EMood::Midnight ? 1.6f : 1.5f)); V(TEXT("CloudCol"), M.CloudCol); V(TEXT("CloudShade"), M.CloudShade); F(TEXT("SunSize"), M.SunSize); F(TEXT("Halo"), M.Halo); F(TEXT("Stars"), M.Stars); F(TEXT("Cover"), M.Cover);
	FKit K; const double R = 1200000; for (int32 i = 0; i < 16; ++i) for (int32 j = 0; j < 32; ++j) { auto P = [&](int32 a, int32 b) { const double t = PI * a / 16, p = 2 * PI * b / 32; return FVector(sin(t) * cos(p), sin(t) * sin(p), cos(t)) * R; }; const FVector a = P(i, j), b = P(i, j + 1), c = P(i + 1, j + 1), d = P(i + 1, j); if (i) K.Tri(a, b, c, -a); if (i < 15) K.Tri(a, c, d, -a); }
	Add(K, S, NoCol, false);
	UExponentialHeightFogComponent* H = NewObject<UExponentialHeightFogComponent>(this); H->SetupAttachment(RootComponent); H->RegisterComponent(); H->SetFogDensity(M.FogD * (City ? 1.2f : (Place == EPlace::Highway ? .55f : 1))); H->SetFogHeightFalloff(City ? .08f : .025f); H->SetFogInscatteringColor(M.Fog); H->SetStartDistance(City ? 1500 : 3000); H->SetFogMaxOpacity(.93f); H->SetFogCutoffDistance(900000); H->SetDirectionalInscatteringColor(M.Sun * M.Halo * .35f); H->SetDirectionalInscatteringExponent(6); H->SetWorldLocation(FVector(0, 0, Place == EPlace::Touge ? 2500 : 0));
	USkyLightComponent* A = NewObject<USkyLightComponent>(this); A->SetupAttachment(RootComponent); A->SetMobility(EComponentMobility::Movable); A->bLowerHemisphereIsBlack = true; A->SetLowerHemisphereColor(Mix(M.Mid, M.Fog, .5f) * .55f); A->SetIntensity(M.SkyI); A->SkyDistanceThreshold = 200000; A->RegisterComponent(); A->RecaptureSky();

	PP = NewObject<UPostProcessComponent>(this); PP->SetupAttachment(RootComponent); PP->bUnbound = true; FPostProcessSettings& P = PP->Settings;
	P.bOverride_AutoExposureMethod = true; P.AutoExposureMethod = AEM_Manual; P.bOverride_AutoExposureApplyPhysicalCameraExposure = true; P.AutoExposureApplyPhysicalCameraExposure = false; P.bOverride_AutoExposureBias = true; P.AutoExposureBias = M.Exposure;
	P.bOverride_BloomIntensity = true; P.BloomIntensity = M.Lamps ? .55f : .30f; P.bOverride_BloomThreshold = true; P.BloomThreshold = 1.0f; P.bOverride_VignetteIntensity = true; P.VignetteIntensity = .32f; P.bOverride_MotionBlurAmount = true; P.MotionBlurAmount = .35f; P.bOverride_MotionBlurMax = true; P.MotionBlurMax = 3;
	P.bOverride_ColorSaturation = true; P.ColorSaturation = FVector4(1.06, 1.06, 1.06, 1); P.bOverride_ColorContrast = true; P.ColorContrast = FVector4(1.08, 1.08, 1.08, 1); P.bOverride_FilmGrainIntensity = true; P.FilmGrainIntensity = 0; P.bOverride_ScreenSpaceReflectionIntensity = true; P.ScreenSpaceReflectionIntensity = 100; P.bOverride_ScreenSpaceReflectionQuality = true; P.ScreenSpaceReflectionQuality = 70; P.bOverride_ScreenSpaceReflectionMaxRoughness = true; P.ScreenSpaceReflectionMaxRoughness = .55f; P.bOverride_AmbientOcclusionIntensity = true; P.AmbientOcclusionIntensity = .8f; P.bOverride_AmbientOcclusionRadius = true; P.AmbientOcclusionRadius = 140;
	PP->RegisterComponent();

	const int32 Wx = Place == EPlace::Snow ? (Snowing() ? 1 : 0) : M.Weather; // it nearly always snows there
	if (Wx == 2)
	{
		// One mesh for all the rain, M_Rain hangs its streaks round the camera: close, middle and far
		FKit W; const int32 Num[3] = { 1100, 2600, 5200 }; for (int32 k = 0; k < 3; ++k) for (int32 i = 0; i < Num[k]; ++i)
		{
			const float Ry = Rng.FRand(), Rx = Rng.FRand(); const FVector2D Ua(Rx, Ry), Ub(Rng.FRand(), 0); const int32 V0 = W.V.Num(); for (int32 c = 0; c < 4; ++c) { const float r = c == 1 || c == 2, g = c > 1; W.V.Add({ r, g, i * .001 }); W.N.Add({ 0, 0, 1 }); W.UV.Add(Ua); W.UV1.Add(Ub); W.C.Add(FL(r, g, k * .5f, 1)); } W.I.Append({ V0, V0 + 1, V0 + 2, V0, V0 + 2, V0 + 3 });
		}
		RainM = DriftMID(this, TEXT("M_Rain")); RainM->SetVectorParameterValue(TEXT("Tint"), M.Lamps ? FL(.46f, .55f, .64f) : FL(.60f, .68f, .75f)); UStaticMesh* Sm = FKit::ToMeshLods(this, { RainM }, { { &W } }, { 1 }); Sm->SetPositiveBoundsExtension(FVector(7000)); Sm->SetNegativeBoundsExtension(FVector(7000)); Sm->CalculateExtendedBounds(); Keep.Add(Sm);
		RainC = NewObject<UStaticMeshComponent>(this); RainC->SetMobility(EComponentMobility::Movable); RainC->SetupAttachment(RootComponent); RainC->SetStaticMesh(Sm); RainC->SetCollisionEnabled(ECollisionEnabled::NoCollision); RainC->SetCastShadow(false); RainC->RegisterComponent();
	}
	else if (Wx)
	{
		FKit W; W.Col = FL::White; W.Quad({ -3,-2,0 }, { 3,-2.5,1 }, { 3.6,2,0 }, { -3,2.4,1 }, FVector::UpVector);
		UMaterialInstanceDynamic* Mt = DriftMID(this, TEXT("M_Petal")); Mt->SetVectorParameterValue(TEXT("Tint"), Snowing() ? FL(.86f, .90f, 1) * (Mood == EMood::Snow ? .95f : (M.Lamps ? .55f : 1.f)) : FL(1.25f, .62f, .78f)); UStaticMesh* Sm = FKit::ToMesh(this, { { &W, Mt } }); Keep.Add(Sm);
		const int32 N = Snowing() ? (Mood == EMood::Storm ? 1300 : (Mood == EMood::Snow ? 1500 : 650)) : 420; TArray<FTransform> T; for (int32 i = 0; i < N; ++i) { const double Fz = Rng.FRandRange(-200, 1200), Fy = Rng.FRandRange(-2200, 2200), Fx = Rng.FRandRange(-2200, 2200); Flakes.Add({ FVector(Fx, Fy, Fz), Rng.FRand() * 6.28 }); T.Add(FTransform::Identity); } WeatherISM = Inst(Sm, T, 0, false);
	}
}
void ADriftWorld::Weather(float Dt)
{
	if (!WeatherISM && !RainC) return; APlayerController* C = GetWorld()->GetFirstPlayerController(); if (!C || !C->PlayerCameraManager) return; const FVector O = C->PlayerCameraManager->GetCameraLocation();
	if (RainC)
	{
		const FVector Fall(180, 80, -1300); if (Dt > 1e-4) { FVector V = (O - RainEye) / Dt; if (V.Size() > 15000) V = FVector::ZeroVector; /* the view has cut to somewhere else */ RainVel = FMath::Lerp(RainVel, V, FMath::Min(1., Dt * 10)); RainFall += Fall * Dt; } RainEye = O; RainC->SetWorldLocation(O);
		const FVector Bx[3] = { FVector(1600), FVector(4500, 4500, 3000), FVector(13000, 13000, 6000) }; static const FName Nm[3] = { TEXT("S0"), TEXT("S1"), TEXT("S2") }; for (int32 k = 0; k < 3; ++k) { const FVector q = (RainFall - O) / Bx[k]; RainM->SetVectorParameterValue(Nm[k], FL(FMath::Frac(q.X), FMath::Frac(q.Y), FMath::Frac(q.Z), 0)); }
		const FVector Rel = Fall - RainVel; RainM->SetVectorParameterValue(TEXT("Vel"), FL(Rel.X, Rel.Y, Rel.Z, 0)); return; // as seen from the moving camera
	}
	const double T = GetWorld()->GetTimeSeconds(), S = 2200; TArray<FTransform> X; X.Reserve(Flakes.Num()); const FVector Wd = (Snowing() ? (Mood == EMood::Storm ? FVector(620, 340, -330) : FVector(90, 50, -150)) : FVector(110, 60, -95));
	for (FFlake& F : Flakes)
	{
		F.P += (Wd + FVector(sin(T * 1.7 + F.Ph) * 90, cos(T * 1.3 + F.Ph) * 90, sin(T * 2.1 + F.Ph) * 30)) * Dt; FVector D = F.P - O;
		if (FMath::Abs(D.X) > S) F.P.X = O.X + (D.X > 0 ? -S : S) * (Rng.FRand() * .1 + .9); if (FMath::Abs(D.Y) > S) F.P.Y = O.Y + (D.Y > 0 ? -S : S) * (Rng.FRand() * .1 + .9); if (D.Z < -500) F.P.Z = O.Z + 900; if (D.Z > 1000) F.P.Z = O.Z - 400;
		if ((F.P - O).SizeSquared() < 32000) { X.Add(FTransform(FQuat::Identity, F.P, FVector(0))); continue; } // never inside the cabin
		X.Add(FTransform(FRotator(T * 90 + F.Ph * 57, F.Ph * 110 + T * 40, T * 130 + F.Ph * 80), F.P, FVector((.7 + .5 * FMath::Frac(F.Ph)) * (Mood == EMood::Snow ? 1.7 : 1))));
	}
	WeatherISM->BatchUpdateInstancesTransforms(0, X, true, true, true);
}

void ADriftWorld::Mountains(double Dist, double Lift, int32 NumLay, double FujiAz, const FVector& Mid)
{
	// Sansui-style receding ridges: every layer dissolves into horizon-coloured mist at its foot.
	const FMood& M = MoodDef(Mood); FKit K; const FL Far = M.Horizon * .92f, Near = Mix(Mix(M.Zenith, M.CloudShade, .6f), FL(.10f, .13f, .10f), .3f) * .7f;
	for (int32 L = NumLay - 1; L >= 0; --L)
	{
		const double R = Dist * (1 + L * .45), Hh = Dist * (.10 + .050 * L); const float t = float(L + 1) / (NumLay + 1); const FL Tp = Mix(Near, Far, t * .85f), Bt = Mix(Tp, Far, .8f); const int32 N = 220;
		auto Rd = [&](int32 i) { const double a = 2 * PI * (i % N) / N; return Hh * (.45 + .28 * sin(a * 3 + L * 2.1) + .20 * sin(a * 7 + L * 4.7) + .13 * FMath::Abs(sin(a * 17 + L)) + .06 * sin(a * 41 + L * 3)); };
		for (int32 i = 0; i < N; ++i) { const double a = 2 * PI * i / N, b = 2 * PI * (i + 1) / N; const FVector A(cos(a) * R, sin(a) * R, 0), B(cos(b) * R, sin(b) * R, 0), Z(0, 0, 1); const int32 S = K.V.Num(); K.Quad(A - Z * Dist * .25, B - Z * Dist * .25, B + Z * Rd(i + 1), A + Z * Rd(i), -A); for (int32 q = S; q < K.V.Num(); ++q) K.C[q] = K.V[q].Z > -Dist * .1 ? Tp : Bt; }
	}
	UProceduralMeshComponent* P = Add(K, DriftMat(TEXT("M_Unlit")), NoCol, false); P->SetWorldLocation(Mid + FVector(0, 0, Lift));
}

UStaticMesh* ADriftWorld::TreeMesh(int32 Kind, int32 Sd)
{
	FKit L, T; FRandomStream R(Sd * 77 + Kind); T.Col = Mat(.13f, .085f, .075f);
	if (Kind == 0) { const double H = R.FRandRange(900, 1500); T.Cyl({ 0,0,-150 }, { 0,0,H * .5 }, 22, 12, 7, false); for (int32 i = 0; i < 6; ++i) { const double t = i / 6., r = (1 - t * .86) * H * .19; L.Col = Mat(.040f + .025f * i / 6, .088f + .040f * i / 6, .036f); L.Blob({ R.FRandRange(-14, 14), R.FRandRange(-14, 14), H * (.20 + t * .72) }, { r, r, H * .135 }, 6, .10, Sd + i); } }
	else if (Kind == 4)
	{
		// A fir under snow: dark skirts, each with a white cap that covers most of it
		const double H = R.FRandRange(800, 1450); T.Cyl({ 0,0,-150 }, { 0,0,H * .4 }, 20, 12, 7, false);
		for (int32 i = 0; i < 6; ++i) { const double t = i / 6., r = (1 - t * .86) * H * .19, z = H * (.18 + t * .72); const double Oy = R.FRandRange(-12, 12), Ox = R.FRandRange(-12, 12); const FVector O(Ox, Oy, z); L.Col = Mat(.045f, .075f, .060f); L.Cyl(O - FVector(0, 0, H * .055), O + FVector(0, 0, H * .15), r, r * .12, 9, true); L.Col = Mat(.60f, .68f, .81f); L.Col.A = MoodDef(Mood).Lamps ? 0 : .02f; L.Cyl(O - FVector(0, 0, H * .012), O + FVector(0, 0, H * .165), r * .86, r * .06, 9, false); }
		L.Smooth(50);
	}
	else
	{
		const FL Cs[4] = { {}, Mat(.20f, .27f, .070f), Mat(.44f, .23f, .055f), Mat(.13f, .22f, .060f) }; const double H = R.FRandRange(420, 620); T.Cyl({ 0,0,-120 }, { 14,8,H * .55 }, 24, 15, 7, false);
		for (int32 i = 0; i < 7; ++i) { const double a = i * 2.4, r = i ? H * .30 : 0; const FVector P(cos(a) * r + 14, sin(a) * r + 8, H * (i ? R.FRandRange(.68, .95) : 1.02)); T.Cyl({ 14,8,H * .50 }, P, 9, 4, 5, false); const double q = H * R.FRandRange(.26, .36); L.Col = Cs[Kind] * R.FRandRange(.88, 1.10); L.Col.A = 0; L.Blob(P, { q, q, q * .74 }, 6, .13, Sd + i); }
	}
	T.Smooth(60); UStaticMesh* S = FKit::ToMesh(this, { { &L, DriftMat(TEXT("M_Foliage")) }, { &T, Surf(.5f) } }); Keep.Add(S); return S;
}
void ADriftWorld::ParkedCars(const TArray<FTransform>& T)
{
	const auto& Cat = drift::Catalogue(); const FMood& M = MoodDef(Mood); FKit Body, Gls; UMaterialInterface* G = DriftMat(TEXT("M_Glass"));
	for (int32 i = 0; i < T.Num(); ++i)
	{
		const drift::CarSpec& S = Cat[(i * 3 + 1) % Cat.size()]; FCarLook L; L.Kit = i % 3; L.Wing = i % 5; L.Wheel = i % 6; FCarKits K; BuildCarBody(S, L, K); FL Pc = PaintColors()[(i * 5) % PaintColors().Num()].C; Pc.A = 0; FKit A, B, W, Rm, Lt;
		A.Append(K.P[CP_Paint], FTransform::Identity, &Pc); A.Append(K.P[CP_Dark]); A.Append(K.P[CP_Metal]); const FL Hd = M.Lamps ? FL(1, .9f, .7f, .5f) : Mat(.7f, .7f, .75f), Tl = FL(1, .03f, .05f, M.Lamps ? .5f : .1f); A.Append(K.P[CP_Head], FTransform::Identity, &Hd); A.Append(K.P[CP_Tail], FTransform::Identity, &Tl); B.Append(K.P[CP_Glass]);
		BuildWheel(S.radiusF, S.widthF, L.Wheel, W, Lt, Rm); W.Append(Lt); W.Append(Rm); const double a = S.wheelbase * (1 - S.frontWeight), b = -S.wheelbase * S.frontWeight; for (int32 q = 0; q < 4; ++q) A.Append(W, FTransform(q & 1 ? FQuat::Identity : FQuat(FVector::UpVector, PI), FVector(q < 2 ? a : b, (q & 1 ? .5 : -.5) * S.trackF, S.radiusF)));
		A.Scale(100); B.Scale(100); Body.Append(A, T[i]); Gls.Append(B, T[i]); if (FMath::Rand() % 6 == 0) { FKit Wf; BuildSticker(K, 1 + FMath::Rand() % 3, Wf); Wf.Scale(100); WolfKit.Append(Wf, T[i]); }
	}
	Add(Body, Surf(.12f, .3f, 5)); Add(Gls, G); FKit Hull; for (const FTransform& X : T) SolidBox(Hull, X.TransformPosition({ 0,0,60 }), { 215,85,60 }, X.GetRotation()); if (auto* P = Add(Hull, G, WallCol, false)) P->SetVisibility(false);
}
void ADriftWorld::Cones(const TArray<FVector>& P)
{
	FKit K; K.Col = Mat(.95f, .16f, .02f); K.Cyl({ 0,0,3 }, { 0,0,70 }, 16, 3.5, 14); K.Box({ 0,0,2 }, { 20,20,2 }); K.Col = Mat(.9f, .9f, .9f); K.Cyl({ 0,0,30 }, { 0,0,44 }, 11.8, 9.4, 14, false); K.Smooth(40);
	UStaticMesh* S = FKit::ToMesh(this, { { &K, Surf(.1f, .6f) } }); Keep.Add(S); TArray<FTransform> T; for (const FVector& Q : P) { ConeS.Add({ Q, FVector(0), FRotator::ZeroRotator, FRotator::ZeroRotator, false }); T.Add(FTransform(Q)); } ConeISM = Inst(S, T, 220);
}
void ADriftWorld::HitCones(const FVector& P, const FVector& V, double R)
{
	for (FCone& C : ConeS) if (!C.bMove && FVector::DistSquared2D(C.P, P) < R * R && V.SizeSquared() > 90000) { C.bMove = true; C.V = V * Rng.FRandRange(.6, 1.05) + FVector(Rng.FRandRange(-200, 200), Rng.FRandRange(-200, 200), Rng.FRandRange(200, 520)); C.W = FRotator(Rng.FRandRange(-500, 500), Rng.FRandRange(-300, 300), Rng.FRandRange(-500, 500)); }
}
void ADriftWorld::Tick(float Dt)
{
	Super::Tick(Dt); Weather(Dt); RoadLights(); if (Ferris) Ferris->AddLocalRotation(FRotator(0, 0, 0).Quaternion() * FQuat(FVector::ForwardVector, Dt * .05));
	for (int32 i = 0; i < ConeS.Num(); ++i) if (ConeS[i].bMove) { FCone& C = ConeS[i]; C.V.Z -= 980 * Dt; C.P += C.V * Dt; C.R += C.W * Dt; if (C.P.Z < 8) { C.P.Z = 8; if (C.V.Z < -120) { C.V.Z *= -.35; C.V *= .7; C.W *= .6; } else { C.V = FVector(0); C.bMove = false; C.R.Pitch = 84; C.R.Roll = 0; } } ConeISM->UpdateInstanceTransform(i, FTransform(C.R, C.P), true, true, true); }
	for (FClipZone& Z : Clips) { Z.Cool = FMath::Max(0., Z.Cool - Dt); Z.Flash = FMath::Max(0., Z.Flash - Dt * 1.4); const double S = 1 + .05 * sin(GetWorld()->GetTimeSeconds() * 3 + Z.P.X) + Z.Flash * .5; Z.Mesh->SetRelativeScale3D(FVector(S, S, 1)); Cast<UMaterialInstanceDynamic>(Z.Mesh->GetMaterial(0))->SetScalarParameterValue(TEXT("Glow"), Z.Cool > 0 ? .25f + Z.Flash * 8 : 1.5f); }
}

double ADriftWorld::Height(double x, double y, double* Do) const { return Course.Hill(x, y, Do); }

void ADriftWorld::BuildTouge()
{
	Course = drift::MakeTouge(); const FMood& M = MoodDef(Mood); const int32 N = int32(Course.n.size()); const double H = 9; auto Hw = [&](int32 i) { return Course.n[i].half; }; const bool Sak = Mood == EMood::Sakura;
	auto At = [&](int32 i, double lat, double up) { const auto& q = Course.n[i]; return (D3(q.p) + D3(q.right) * lat + FVector(0, 0, up - FMath::Clamp(q.k * 260, -.45, .45) * lat * .11 * -1 * -1)) * 100; };   // light banking into the turn
	FKit Rd, Vg, Wl, Rl, Cw; Vg.Col = Mat(.10f, .13f, .075f); Wl.Col = Mat(.30f, .30f, .34f); Rl.Col = Mat(.78f, .79f, .82f);
	auto Ln = [](int32 j, double h) { const double L[] = { h + 1.4, h, h - 1.5, 1.5, 0 }; return j < 4 ? -L[j] : L[8 - j]; }; auto La = [&](int32 i, int32 j) { return Ln(j, Hw(i)); }; auto Lu = [&](int32, int32 j) { return Ln(j, H); }; // the painted lines follow the edge
	for (int32 i = 0; i + 1 < N; ++i)
	{
		const double s0 = Course.n[i].s, s1 = Course.n[i + 1].s; for (int32 j = 0; j < 8; ++j) Rd.Quad(At(i, La(i, j), 0), At(i, La(i, j + 1), 0), At(i + 1, La(i + 1, j + 1), 0), At(i + 1, La(i + 1, j), 0), FVector::UpVector, FVector2D(Lu(i, j), s0), FVector2D(Lu(i, j + 1), s1));
		for (int32 q = -1; q < 2; q += 2)
		{
			auto P = [&](int32 k, double Out, double Up) { return At(i + k, q * (Hw(i + k) + Out), Up); }; Vg.Quad(P(0, 1.4, 0), P(0, 7, -1.5), P(1, 7, -1.5), P(1, 1.4, 0), FVector::UpVector);
			const FVector Pr = P(0, 15, 0) * .01; const bool Up = Height(Pr.X, Pr.Y) > Pr.Z + .6; const FVector In = -D3(Course.n[i].right) * q;
			Cw.Quad(P(0, 1.07, -.3), P(1, 1.07, -.3), P(1, 1.07, 1.6), P(0, 1.07, 1.6), In);
			if (Up && i % 12 == 5 && FMath::Abs(Course.n[i].k) < .01) Spots.Add({ (P(0, 1.40, 1.05) + P(1, 1.40, 1.05)) / 2, (In + FVector(0, 0, .2)).GetSafeNormal(), 170 });
			if (Up) { Wl.Quad(P(0, 1.15, -.3), P(1, 1.15, -.3), P(1, 1.7, 2.3), P(0, 1.7, 2.3), In); Wl.Quad(P(0, 1.7, 2.3), P(1, 1.7, 2.3), P(1, 3.7, 2.5), P(0, 3.7, 2.5), FVector::UpVector); }
			else { for (int32 k = 0; k < 2; ++k) { const double z = .48 + k * .20; Rl.Quad(P(0, 1.15, z), P(1, 1.15, z), P(1, 1.15, z + .15), P(0, 1.15, z + .15), In); Rl.Quad(P(0, 1.21, z), P(1, 1.21, z), P(1, 1.21, z + .15), P(0, 1.21, z + .15), -In); } Rl.Cyl(P(0, 1.25, -.4), P(0, 1.25, .85), 6, 6, 6); const FL Sv = Rl.Col; Rl.Col = FL(1, .55f, .08f, M.Lamps ? .7f : .1f); if (i % 2 == 0) Rl.Box(P(0, 1.15, .92), FVector(4)); Rl.Col = Sv; }
		}
	}
	// Both ends are closed by a wall
	for (int32 i = 0; i < N; i += N - 1) { const FVector In = D3(Course.n[i].dir) * (i ? -1 : 1), B = -In * 40; const double w = Hw(i) + 1.4; Cw.Quad(At(i, -w, -.3), At(i, w, -.3), At(i, w, 1.6), At(i, -w, 1.6), In); Wl.Quad(At(i, -w, -.3), At(i, w, -.3), At(i, w, 1.1), At(i, -w, 1.1), In); Wl.Quad(At(i, -w, 1.1), At(i, w, 1.1), At(i, w, 1.1) + B, At(i, -w, 1.1) + B, FVector::UpVector); }
	Rd.Smooth(60); Vg.Smooth(60); Rl.Smooth(35);
	UMaterialInstanceDynamic* Rm = DriftMID(this, TEXT("M_Road")); Rm->SetScalarParameterValue(TEXT("Half"), H); Rm->SetScalarParameterValue(TEXT("Wet"), M.Wet); Keep.Add(Rm); Add(Rd, Rm, GroundCol); Add(Vg, Surf(.8f), GroundCol, true, TEXT("Dirt")); Add(Wl, Surf(.9f)); Add(Rl, Surf(.15f, .4f)); if (auto* P = Add(Cw, DriftMat(TEXT("M_Surface")), WallCol, false)) P->SetVisibility(false);

	// Terrain follows the road through inverse-distance weighting, hills to one side and a valley to the other
	double x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9; for (auto& q : Course.n) { x0 = FMath::Min(x0, q.p.x); x1 = FMath::Max(x1, q.p.x); y0 = FMath::Min(y0, q.p.y); y1 = FMath::Max(y1, q.p.y); } x0 -= 280; x1 += 280; y0 -= 280; y1 += 280;
	const double Cs = 7.5; const int32 Gx = int32((x1 - x0) / Cs), Gy = int32((y1 - y0) / Cs); FKit Tr; Tr.V.SetNum((Gx + 1) * (Gy + 1)); TArray<double> Ds; Ds.SetNum(Tr.V.Num());
	ParallelFor(Gy + 1, [&](int32 j) { for (int32 i = 0; i <= Gx; ++i) { const double x = x0 + i * Cs, y = y0 + j * Cs; Tr.V[j * (Gx + 1) + i] = FVector(x, y, Height(x, y, &Ds[j * (Gx + 1) + i])) * 100; } });
	Tr.N.SetNum(Tr.V.Num()); Tr.C.SetNum(Tr.V.Num()); Tr.UV.SetNumZeroed(Tr.V.Num()); Tr.UV1.SetNumZeroed(Tr.V.Num()); const FL Gr = Sak ? Mat(.125f, .17f, .060f) : Mat(.100f, .135f, .055f), Rk = Mat(.21f, .185f, .20f);
	for (int32 j = 0; j <= Gy; ++j) for (int32 i = 0; i <= Gx; ++i) { auto P = [&](int32 a, int32 b) { return Tr.V[FMath::Clamp(b, 0, Gy) * (Gx + 1) + FMath::Clamp(a, 0, Gx)]; }; FVector n = FVector::CrossProduct(P(i + 1, j) - P(i - 1, j), P(i, j + 1) - P(i, j - 1)).GetSafeNormal(); if (n.Z < 0) n = -n; const int32 k = j * (Gx + 1) + i; Tr.N[k] = n; Tr.C[k] = Mix(Rk, Gr, float(drift::Smooth(.70, .88, n.Z))); if (i < Gx && j < Gy) { const int32 a = k, b = k + 1, c = k + Gx + 2, d = k + Gx + 1; Tr.I.Append({ a, d, b, b, d, c }); } }
	Add(Tr, Surf(.9f), GroundCol, true, TEXT("Dirt"));

	// Forest
	TArray<FTransform> Tf[9]; for (int32 i = 0; i < 9000; ++i) { const auto& q = Course.n[Rng.RandHelper(N)]; const double t = Rng.FRand(), l = (Rng.FRand() < .5 ? -1 : 1) * (q.half + 8.5 + 95 * t * t); const double x = q.p.x + q.right.x * l + Rng.FRandRange(-6, 6), y = q.p.y + q.right.y * l + Rng.FRandRange(-6, 6); double d; const double h = Height(x, y, &d); if (d < 7.5) continue;
		const double g = sin(x * .017) + cos(y * .023) + Rng.FRandRange(-.5, .5); const int32 kd = d < 29 && g > .45 ? (g > 1.35 ? 2 : (g > .9 ? 1 : 3)) : 0; const int32 v = kd == 0 ? Rng.RandHelper(3) : (kd == 1 ? 3 + Rng.RandHelper(2) : (kd == 2 ? 5 + Rng.RandHelper(2) : 7 + Rng.RandHelper(2))); const double Sz = Rng.FRandRange(.8, 1.35), Yw = Rng.FRand() * 360; Tf[v].Add(FTransform(FRotator(0, Yw, 0), FVector(x, y, h) * 100, FVector(Sz))); SolidPost(FVector(x, y, h) * 100, 26, 600); }
	const int32 Kd[9] = { 0,0,0,1,1,2,2,3,3 }; for (int32 v = 0; v < 9; ++v) if (Tf[v].Num()) Inst(TreeMesh(Kd[v], v), Tf[v], 420);

	// One gate marks the summit
	FKit To; auto Torii = [&](int32 i, double S) { const FVector C = At(i, 0, 0), R = D3(Course.n[i].right) * 100, F = D3(Course.n[i].dir) * 100; const double w = Hw(i) + 2.1; FVector Fl = F; Fl.Z = 0; const FQuat Q = FRotationMatrix::MakeFromXZ(Fl, FVector::UpVector).ToQuat(); To.Col = Mat(.80f, .085f, .025f); for (int32 q = -1; q < 2; q += 2) { SolidPost(C + R * w * q * 1.05 - FVector(0, 0, 100), 36, 700); To.Cyl(C + R * w * q * 1.06 - FVector(0, 0, 100), C + R * w * q + FVector(0, 0, 620 * S), 30, 25, 14); To.Col = Mat(.03f, .03f, .04f); To.Cyl(C + R * w * q * 1.06 - FVector(0, 0, 100), C + R * w * q * 1.05 + FVector(0, 0, 55), 36, 36, 14); To.Col = Mat(.80f, .085f, .025f); } To.Box(C + FVector(0, 0, 500 * S), { 13, w * 110, 22 }, Q); To.Box(C + FVector(0, 0, 640 * S), { 26, w * 122, 20 }, Q); To.Col = Mat(.035f, .03f, .04f); To.Box(C + FVector(0, 0, 672 * S), { 38, w * 128, 13 }, Q); To.Col = Mat(.80f, .085f, .025f); To.Box(C + FVector(0, 0, 570 * S), { 9, 40, 52 }, Q); };
	Torii(40, 1.3); Add(To, Surf(.35f, .55f));

	// Lamps, stone lanterns, curve boards
	FKit Lp, Gw, Sg; int32 NumL = 0; for (int32 i = 8; i < N - 4; i += 9) { const bool Lot = Hw(i) > 17; const int32 q0 = NumL++ & 1 ? 1 : -1; for (int32 q = q0; FMath::Abs(q) == 1; q = Lot && q == q0 ? -q0 : 9) { const double z = Lot ? 11.5 : 7.4; const FVector B = At(i, q * (Hw(i) + 1.7), -.4), T = At(i, q * (Hw(i) + 1.7), z - .5), E = At(i, q * (Hw(i) - (Lot ? 3 : 1)), z); Lp.Col = Mat(.10f, .11f, .14f); SolidPost(B, 9, 700); Lp.Cyl(B, T, 9, 6, 8); Lp.Beam(T, E, 9, 9); Lp.Col = M.Lamps ? FL(1, .72f, .38f, 1) : Mat(.8f, .8f, .8f); Lp.Box(E - FVector(0, 0, 9), { 34, 16, 5 }, FRotationMatrix::MakeFromX(E - T).ToQuat()); if (M.Lamps) { Lamp(E - FVector(0, 0, 25), FL(1, .66f, .34f), Lot ? 800 : 290, Lot ? 42 : 26, true); Gw.Col = FL(1, .62f, .28f, .28f); const int32 S0 = Gw.V.Num(); Gw.Cyl(E - FVector(0, 0, 20), E - FVector(0, 0, 560), 25, 330, 18, false); for (int32 v = S0; v < Gw.V.Num(); ++v) if (Gw.V[v].Z < E.Z - 300) Gw.C[v].A = 0; } } }
	int32 LastC = -99; for (int32 i = 6; i < N - 6; ++i) { const double k = Course.n[i].k; if (FMath::Abs(k) > .0125 && FMath::Abs(k) >= FMath::Abs(Course.n[i - 1].k) && FMath::Abs(k) >= FMath::Abs(Course.n[i + 1].k) && i - LastC > 14) { LastC = i; AddClip(At(i, (k > 0 ? -1 : 1) * Hw(i) * .42, 0), 340); for (int32 j = -6; j <= 6; j += 3) { const int32 Bi = FMath::Clamp(i + j * 2, 0, N - 1); const FVector P = At(Bi, (k > 0 ? -1 : 1) * (Hw(Bi) + 2.0), 2.0); const FVector Nn = (At(FMath::Max(0, i - 14), 0, 0) - P).GetSafeNormal2D(); Sign(Sg, P, Nn, 170, 85, false, j == 0 ? 25 : 24); Lp.Col = Mat(.2f, .2f, .22f); Lp.Box(P - Nn * 5, { 3, 88, 45 }, FRotationMatrix::MakeFromX(Nn).ToQuat()); Lp.Cyl(P - Nn * 9 - FVector(0, 0, 230), P - Nn * 9, 4, 4, 6); SolidPost(P - Nn * 9 - FVector(0, 0, 230), 5, 270); } } }
	// Summit tea house
	{ const FVector C = At(14, -(Hw(14) + 12.5), .1); const FVector R = D3(Course.n[14].right); const FQuat Q = FRotationMatrix::MakeFromXZ(R, FVector::UpVector).ToQuat(); auto P = [&](double x, double y, double z) { return C + Q.RotateVector(FVector(x, y, z) * 100); }; FKit Hs; Hs.Col = Mat(.17f, .10f, .07f); Hs.Box(P(0, 0, -1), { 520, 850, 115 }, Q); Hs.Col = Mat(.72f, .66f, .54f); Hs.Box(P(-.4, 0, 1.7), { 400, 700, 160 }, Q); { FKit Hb; SolidBox(Hb, P(0, 0, 1), { 520, 850, 300 }, Q); } Hs.Col = Mat(.15f, .08f, .06f); for (int32 i = -4; i <= 4; ++i) Hs.Box(P(3.66, i * 1.7, 1.7), { 7, 9, 160 }, Q); Hs.Col = FL(1, .62f, .28f, M.Lamps ? .32f : .03f); for (int32 i = -4; i < 4; ++i) Hs.Box(P(3.62, i * 1.7 + .85, 1.7), { 5, 66, 95 }, Q);
		Hs.Col = Mat(.075f, .085f, .12f); for (int32 q = -1; q < 2; q += 2) { Hs.Quad(P(q * 6.2, -9.2, 3.1), P(q * 6.2, 9.2, 3.1), P(q * 2.4, 8.3, 5.0), P(q * 2.4, -8.3, 5.0), Q.RotateVector(FVector(q, 0, 2))); Hs.Quad(P(q * 2.4, -8.3, 5.0), P(q * 2.4, 8.3, 5.0), P(0, 8.3, 6.9), P(0, -8.3, 6.9), Q.RotateVector(FVector(q, 0, 1))); Hs.Tri(P(-6.2, q * 9.2, 3.1), P(6.2, q * 9.2, 3.1), P(0, q * 8.3, 5.0), Q.RotateVector(FVector(0, q, 1))); Hs.Tri(P(-2.4, q * 8.3, 5.0), P(2.4, q * 8.3, 5.0), P(0, q * 8.3, 6.9), Q.RotateVector(FVector(0, q, .1))); } Hs.Box(P(0, 0, 6.95), { 22, 850, 14 }, Q); Hs.Quad(P(-6.2, -9.2, 3.08), P(6.2, -9.2, 3.08), P(6.2, 9.2, 3.08), P(-6.2, 9.2, 3.08), -FVector::UpVector);
		for (int32 i = -4; i <= 4; ++i) { Hs.Col = FL(1, .62f, .32f, M.Lamps ? .4f : .06f); Hs.Blob(P(5.6, i * 1.9, 2.55), { 24, 24, 32 }, 7, 0, 1); } Add(Hs, Surf(.5f)); Sign(Sg, P(3.85, 0, 3.6), R, 420, 170, false, 11); Sign(Sg, P(4.6, 6.6, 1.6), R, 75, 290, true, 15); if (M.Lamps) { Lamp(P(6, -4, 2.4), FL(1, .40f, .15f), 60, 14); Lamp(P(6, 4, 2.4), FL(1, .40f, .15f), 60, 14); } }
	Add(Lp, Surf(.3f)); if (auto* P = Add(Gw, DriftMat(TEXT("M_Glow")), NoCol, false)) Cast<UMaterialInstanceDynamic>(P->CreateDynamicMaterialInstance(0))->SetScalarParameterValue(TEXT("Glow"), .16f); UMaterialInstanceDynamic* Sm = DriftMID(this, TEXT("M_Sign")); Sm->SetScalarParameterValue(TEXT("Glow"), M.Lamps ? 1.6f : .9f); Add(Sg, Sm, NoCol, false);
	const FVector Mid((x0 + x1) * .5, (y0 + y1) * .5, 0); // Town lights in the valley
	if (M.Lamps) { FKit Tw; for (int32 i = 0; i < 1500; ++i) { const double a = Rng.FRandRange(.55, 2.6), r = Rng.FRandRange(1350, 2700); const FL Cc[4] = { {1,.7f,.35f},{.6f,.85f,1},{1,.4f,.6f},{1,.9f,.7f} }; Tw.Col = Cc[Rng.RandHelper(4)]; Tw.Box(FVector(Mid.X + cos(a) * r, Mid.Y + sin(a) * r, -28 - r * .02) * 100, FVector(130, 130, 90) * Rng.FRandRange(.5, 1.5)); } auto* P = Add(Tw, DriftMat(TEXT("M_Unlit")), NoCol, false); P->CreateDynamicMaterialInstance(0)->SetScalarParameterValue(TEXT("Glow"), 2.4f); }
	Mountains(300000, -9000, 4, 1.15, Mid * 100); Start = At(6, 0, .1); StartYaw = FMath::Atan2(Course.n[6].dir.y, Course.n[6].dir.x);
}

void ADriftWorld::BuildCity()
{
	const FMood& M = MoodDef(Mood); const double P = 88, Hs = 9, In = (P - 2 * Hs) / 2; const int32 G = 3; Course = drift::MakeCity(P); const double Ed = G * P + Hs;
	FKit Gd; Gd.Quad(FVector(-Ed, -Ed, 0) * 100, FVector(Ed, -Ed, 0) * 100, FVector(Ed, Ed, 0) * 100, FVector(-Ed, Ed, 0) * 100, FVector::UpVector);
	UMaterialInstanceDynamic* Rm = DriftMID(this, TEXT("M_Road")); Keep.Add(Rm); Rm->SetScalarParameterValue(TEXT("Mode"), 1); Rm->SetScalarParameterValue(TEXT("Half"), Hs); Rm->SetScalarParameterValue(TEXT("Pitch"), P); Rm->SetScalarParameterValue(TEXT("Wet"), Mood == EMood::Midnight ? .5f : M.Wet); Add(Gd, Rm, GroundCol);
	FKit Pv, Pd, SgV, SgH, Wall, Dt; TArray<FTransform> Bd, Rf, Cars, Tr; const FL Neon[7] = { {1,.28f,.26f},{.30f,.68f,1},{1,.70f,.36f},{1,.88f,.70f},{.35f,.88f,.72f},{1,.45f,.20f},{.62f,.76f,1} };
	auto Building = [&](FVector C, FVector H) { Bd.Add(FTransform(FQuat::Identity, FVector(C.X, C.Y, H.Z) * 100, FVector(H.X, H.Y, H.Z) * 2)); SolidBox(Wall, FVector(C.X, C.Y, 2) * 100, FVector(H.X, H.Y, 2.2) * 100); for (int32 q = 0; q < 3; ++q) { const double Sz = Rng.FRandRange(1.2, 3.2), Sy = Rng.FRandRange(1.2, 3.5), Sx = Rng.FRandRange(1.2, 3.5), Py = Rng.FRandRange(-.6, .6), Px = Rng.FRandRange(-.6, .6); Rf.Add(FTransform(FQuat::Identity, FVector(C.X + Px * H.X, C.Y + Py * H.Y, H.Z * 2 + .8) * 100, FVector(Sx, Sy, Sz))); } };
	for (int32 i = -G; i < G; ++i) for (int32 j = -G; j < G; ++j)
	{
		const FVector C((i + .5) * P, (j + .5) * P, 0); const double Rc = FVector2D(C.X, C.Y).Size(); const bool Park = (i == -1 && j == -1) || (i == 0 && j == 1), Shrine = i == 0 && j == 0;
		if (Park)
		{
			for (int32 q = 0; q < 12; ++q) if (q % 4 != 1) { Cars.Add(FTransform(FRotator(0, 90 + Rng.FRandRange(-2, 2), 0), FVector(C.X - 28 + q * 5, C.Y + 30, 0) * 100)); } Dt.Col = Mat(.08f, .09f, .12f);
			for (int32 q = -1; q < 2; q += 2) { Dt.Cyl(FVector(C.X + q * 26, C.Y + 33, 0) * 100, FVector(C.X + q * 26, C.Y + 33, 9) * 100, 14, 10, 8); SolidPost(FVector(C.X + q * 26, C.Y + 33, 0) * 100, 14, 900); Dt.Col = FL(.8f, .9f, 1, M.Lamps ? 1 : 0); Dt.Box(FVector(C.X + q * 26, C.Y + 32.4, 9) * 100, { 70,24,8 }); if (M.Lamps) Lamp(FVector(C.X + q * 26, C.Y + 31, 8.6) * 100, FL(.75f, .88f, 1), 520, 34); Dt.Col = Mat(.08f, .09f, .12f); } Sign(SgH, FVector(C.X, C.Y + 34.4, 5) * 100, FVector(0, -1, 0), 900, 450, false, 15); Dt.Box(FVector(C.X, C.Y + 34.6, 3.6) * 100, { 470, 12, 380 }); SolidBox(Wall, FVector(C.X, C.Y + 34.6, 2) * 100, { 480, 25, 200 }); continue;
		}
		Pv.Col = Shrine ? Mat(.30f, .27f, .24f) : Mat(.17f, .17f, .22f); Pv.Box(FVector(C.X, C.Y, -.36) * 100, FVector(In, In, .5) * 100); Pd.Col = Mat(.42f, .42f, .46f); for (int32 q = 0; q < 4; ++q) { const FVector d = FRotator(0, q * 90, 0).RotateVector(FVector::ForwardVector), t(-d.Y, d.X, 0); Pd.Box((C + d * (In - .12) + FVector(0, 0, .08)) * 100, (d.GetAbs() * .13 + t.GetAbs() * In + FVector(0, 0, .075)) * 100); }
		if (Shrine)
		{
			for (int32 q = 0; q < 26; ++q) { const double a = q * 2.4, r = 11 + (q % 5) * 4.2; Tr.Add(FTransform(FRotator(0, q * 71, 0), (C + FVector(cos(a) * r, sin(a) * r, .1)) * 100, FVector(Rng.FRandRange(1, 1.6)))); SolidPost((C + FVector(cos(a) * r, sin(a) * r, 0)) * 100, 30, 500); } Dt.Col = Mat(.80f, .085f, .025f);
			for (int32 q = 0; q < 7; ++q) { const FVector T = C + FVector(-32 + q * 4.2, 0, .1); for (int32 k = -1; k < 2; k += 2) { Dt.Cyl((T + FVector(0, k * 2.6, 0)) * 100, (T + FVector(0, k * 2.45, 5)) * 100, 20, 17, 12); SolidPost((T + FVector(0, k * 2.55, 0)) * 100, 20, 500); } Dt.Box((T + FVector(0, 0, 4.1)) * 100, { 9, 270, 14 }); Dt.Box((T + FVector(0, 0, 5.1)) * 100, { 20, 340, 15 }); } if (M.Lamps) for (int32 q = 0; q < 4; ++q) Lamp((C + FVector(-28 + q * 14, q % 2 ? 9 : -9, 3)) * 100, FL(1, .45f, .60f), 130, 20);
			Dt.Col = Mat(.55f, .10f, .05f); Dt.Box((C + FVector(6, 0, 2.2)) * 100, { 420, 520, 210 }); Dt.Col = Mat(.06f, .09f, .10f); Dt.Cyl((C + FVector(6, 0, 4.2)) * 100, (C + FVector(6, 0, 8.4)) * 100, 980, 60, 4); SolidBox(Wall, (C + FVector(6, 0, 2)) * 100, { 420, 520, 200 }); continue;
		}
		// Perimeter lots, taller towards the centre
		const int32 L = 4; const double Cw = (In - 3.4) * 2 / L; for (int32 a = 0; a < L; ++a) for (int32 b = 0; b < L; ++b)
		{
			if (a > 0 && a < L - 1 && b > 0 && b < L - 1) continue; const double hh = FMath::Lerp(34., 9., FMath::Clamp(Rc / 260, 0., 1.)) * FMath::Pow(Rng.FRandRange(.45, 1.35), 1.6) + 5; const double Gy = Rng.FRandRange(.05, .9), Gx = Rng.FRandRange(.05, .9); const FVector O(C.X - In + 3.4 + (a + .5) * Cw, C.Y - In + 3.4 + (b + .5) * Cw, 0), Hf(Cw * .5 - Gx, Cw * .5 - Gy, hh * .5); Building(O, Hf);
			for (int32 f = 0; f < 4; ++f)
			{
				const FVector d = f == 0 ? FVector(1, 0, 0) : f == 1 ? FVector(-1, 0, 0) : f == 2 ? FVector(0, 1, 0) : FVector(0, -1, 0); if (!((f == 0 && a == L - 1) || (f == 1 && a == 0) || (f == 2 && b == L - 1) || (f == 3 && b == 0))) continue; const FVector t(-d.Y, d.X, 0); const double he = FMath::Abs(FVector::DotProduct(Hf, d.GetAbs())), hw = FMath::Abs(FVector::DotProduct(Hf, t.GetAbs())); const FVector Fc = O + d * he; const FL Nc = Neon[Rng.RandHelper(7)];
				// Ground-floor shopfront, awning, projecting vertical sign, wall sign
				{ // Shopfront: glazed bays with different interiors behind a dark frame
					Dt.Col = Mat(.035f, .037f, .042f); Dt.Box((Fc + d * .04 + FVector(0, 0, 1.62)) * 100, (d.GetAbs() * .06 + t.GetAbs() * hw * .84 + FVector(0, 0, 1.32)) * 100); const int32 Nb = FMath::Max(2, int32(hw * 1.1)); const double bw = hw * 1.64 / Nb; const bool Shut = Rng.FRand() < .28; const FL In0 = Rng.FRand() < .7 ? FL(1, .74f, .46f) : FL(.80f, .92f, 1);
					for (int32 b2 = 0; b2 < Nb; ++b2) { const FVector Bc = Fc + d * .11 + t * (-hw * .82 + (b2 + .5) * bw); if (Shut) { for (int32 sl = 0; sl < 7; ++sl) { Dt.Col = Mat(.17f, .175f, .185f) * (sl & 1 ? 1.f : .8f); Dt.Col.A = 0; Dt.Box((Bc + FVector(0, 0, .45 + sl * .35)) * 100, (d.GetAbs() * .02 + t.GetAbs() * bw * .46 + FVector(0, 0, .17)) * 100); } continue; }
						const float Br = Rng.FRandRange(.025f, .075f) * (M.Lamps ? 1 : .3f); for (int32 lv = 0; lv < 3; ++lv) { Dt.Col = In0 * (lv == 2 ? 1.f : .75f); Dt.Col.A = Br * (lv == 0 ? .55f : (lv == 1 ? 1 : 1.5f)); Dt.Box((Bc + FVector(0, 0, .78 + lv * .78)) * 100, (d.GetAbs() * .02 + t.GetAbs() * bw * .45 + FVector(0, 0, .37)) * 100); } } } Dt.Col = Nc * .55f; Dt.Col.A = 0; Dt.Box((Fc + d * .65 + FVector(0, 0, 3.1)) * 100, (d.GetAbs() * .7 + t.GetAbs() * hw * .86 + FVector(0, 0, .10)) * 100);
				if (Rng.FRand() < .82) { const double w = FMath::Min(hw * 1.7, 5.6); Sign(SgH, (Fc + d * .12 + FVector(0, 0, 4.5)) * 100, d, w * 100, w * 50, false, Rng.RandHelper(28)); } else if (hh > 8) Spots.Add({ (Fc + d * .14 + FVector(0, 0, 5.4)) * 100, d, 260 });
				if (Rng.FRand() < .72 && hh > 10) { const double z = FMath::Min(hh - 4, Rng.FRandRange(7.5, 11)), hgt = FMath::Min(6.6, hh * .42), w = hgt * .25; const FVector S = Fc + d * (w * .5 + .35) + t * hw * (Rng.FRand() < .5 ? .75 : -.75) + FVector(0, 0, z + 1); const int32 Id = Rng.RandHelper(16); Sign(SgV, (S + t * .17) * 100, t, w * 100, hgt * 100, true, Id); Sign(SgV, (S - t * .17) * 100, -t, w * 100, hgt * 100, true, Id); Dt.Col = Mat(.06f, .06f, .09f); Dt.Box(S * 100, (d.GetAbs() * w * .5 + t.GetAbs() * .15 + FVector(0, 0, hgt * .5)) * 100); }
				if (hh > 26 && Rng.FRand() < .5) { Dt.Col = Hot(Nc, .8f); for (int32 q = -1; q < 2; q += 2) Dt.Box((Fc + d * .1 + t * hw * q * .97 + FVector(0, 0, hh * .55)) * 100, FVector(10, 10, hh * 40)); }
				if (Rng.FRand() < .35) { for (int32 q = 0; q < 2; ++q) { const FVector V = Fc + d * .55 + t * (hw * .5 + q * 1.15); Dt.Col = q ? Mat(.75f, .05f, .06f) : Mat(.08f, .22f, .62f); Dt.Box((V + FVector(0, 0, 1.05)) * 100, { 45,45,92 }); { FKit Vb; SolidBox(Vb, (V + FVector(0, 0, 1.05)) * 100, { 45,45,92 }); } Dt.Col = FL(.85f, .95f, 1, M.Lamps ? .55f : .1f); Dt.Box((V + d * .44 + FVector(0, 0, 1.3)) * 100, (d.GetAbs() * .03 + t.GetAbs() * .36 + FVector(0, 0, .48)) * 100); } }
				if (M.Lamps && Rc < 230 && Rng.FRand() < .55) Lamp((Fc + d * 3.2 + FVector(0, 0, 4.2)) * 100, Nc, 150, 19);
			}
		}
		// Utility poles and their wires
		for (int32 q = 0; q < 2; ++q) { const double y = C.Y - In + 1.1, x = C.X - In * .5 + q * In; const FVector B(x, y, 0); Dt.Col = Mat(.25f, .24f, .26f); Dt.Cyl(B * 100, (B + FVector(0, 0, 9.5)) * 100, 17, 12, 8); SolidPost(B * 100, 17, 950); for (int32 k = 0; k < 2; ++k) Dt.Box((B + FVector(0, 0, 8.4 + k * .7)) * 100, { 6, 110, 6 }); Dt.Cyl((B + FVector(0, .45, 6.6)) * 100, (B + FVector(0, .45, 7.7)) * 100, 28, 28, 10); Dt.Col = Mat(.015f, .015f, .02f); for (int32 k = 0; k < 4; ++k) { const FVector W0 = B + FVector(0, -.95 + k * .62, 9.0); FVector Pv0 = W0; const double Sp = q ? P - In : In; for (int32 s = 1; s <= 6; ++s) { const double t = s / 6.; const FVector W1 = W0 + FVector(Sp * t, 0, -4 * .8 * t * (1 - t)); Dt.Beam(Pv0 * 100, W1 * 100, 3, 3); Pv0 = W1; } } }
	}
	// Lantern strings over the central avenues, traffic lights, outer wall
	for (int32 q = -2; q <= 2; ++q) for (int32 s = -11; s <= 11; ++s) { if (FMath::Abs(FMath::Frac(FMath::Abs(s) * 8 / P + .5) - .5) * P < 11) continue; const FVector A(s * 8, q * P, 0); if (FMath::Abs(q) != 1) continue; for (int32 k = -4; k <= 4; ++k) { const double v = k / 4.; Dt.Col = FL(1, .76f, .46f, M.Lamps ? .8f : .1f); Dt.Blob((A + FVector(0, v * 8.4, 6.78 + 1.1 * v * v)) * 100, { 9,9,11 }, 4, 0, 1); } Dt.Col = Mat(.02f, .02f, .02f); for (int32 k = -4; k < 4; ++k) { const double v = k / 4., u = (k + 1) / 4.; Dt.Beam((A + FVector(0, v * 8.4, 6.95 + 1.1 * v * v)) * 100, (A + FVector(0, u * 8.4, 6.95 + 1.1 * u * u)) * 100, 3, 3); } }
	for (int32 i = -2; i <= 2; ++i) for (int32 j = -2; j <= 2; ++j) { const FVector B(i * P + Hs + 1, j * P + Hs + 1, 0); Dt.Col = Mat(.22f, .23f, .26f); Dt.Cyl(B * 100, (B + FVector(0, 0, 6)) * 100, 10, 8, 8); SolidPost(B * 100, 10, 600); Dt.Beam((B + FVector(0, 0, 5.8)) * 100, (B + FVector(0, -5.5, 5.9)) * 100, 9, 9); Dt.Col = Mat(.05f, .06f, .08f); Dt.Box((B + FVector(0, -5, 5.9)) * 100, { 16, 72, 24 }); const FL Lc[3] = { {.05f,1,.6f,1},{1,.6f,.05f,.05f},{1,.05f,.05f,.05f} }; for (int32 q = 0; q < 3; ++q) { Dt.Col = Lc[(q + (i + j + 6)) % 3]; for (int32 e = -1; e < 2; e += 2) Dt.Cyl((B + FVector(e * .16, -5.45 + q * .45, 5.9)) * 100, (B + FVector(e * .19, -5.45 + q * .45, 5.9)) * 100, 16, 16, 12); } }
	for (int32 q = 0; q < 4; ++q) { const FVector d = FRotator(0, q * 90, 0).RotateVector(FVector::ForwardVector), t(-d.Y, d.X, 0); Dt.Col = Mat(.34f, .34f, .38f); Dt.Box((d * (Ed + .3) + FVector(0, 0, .5)) * 100, (d.GetAbs() * .3 + t.GetAbs() * Ed + FVector(0, 0, .55)) * 100); Dt.Col = Hot(Neon[q], M.Lamps ? .8f : .1f); Dt.Box((d * (Ed - .02) + FVector(0, 0, .85)) * 100, (d.GetAbs() * .04 + t.GetAbs() * Ed + FVector(0, 0, .05)) * 100); SolidBox(Wall, (d * (Ed + .5) + FVector(0, 0, 2)) * 100, (d.GetAbs() * .5 + t.GetAbs() * Ed + FVector(0, 0, 3)) * 100);
		for (int32 k = 0; k < 120; ++k) { const double r = Ed + Rng.FRandRange(16, 340), s = Rng.FRandRange(-1.1, 1.1) * (Ed + 200); const double h = Rng.FRandRange(10, 34) + (r - Ed) * Rng.FRandRange(.02, .20); const FVector O = d * r + t * s; const double Sy = Rng.FRandRange(14, 26), Sx = Rng.FRandRange(14, 26); Bd.Add(FTransform(FQuat::Identity, FVector(O.X, O.Y, h) * 100, FVector(Sx, Sy, h * 2))); } }
	{ FKit Gl; Gl.Col = Mat(.03f, .03f, .045f); Gl.Quad(FVector(-1500, -1500, -.6) * 100, FVector(1500, -1500, -.6) * 100, FVector(1500, 1500, -.6) * 100, FVector(-1500, 1500, -.6) * 100, FVector::UpVector); Add(Gl, Surf(.3f), NoCol, false); }
	// Radio tower landmark
	{ FKit Tw; const FVector C(330, 330, 0); const double H = 210; auto W = [&](double z) { return 26 * FMath::Pow(1 - z / H, 1.7) + 1.4; }; for (int32 k = 0; k < 14; ++k) { const double z0 = H * k / 14, z1 = H * (k + 1) / 14, a = W(z0), b = W(z1); Tw.Col = k & 1 ? FL(1, .22f, .06f, M.Lamps ? .32f : .02f) : FL(1, .82f, .62f, M.Lamps ? .32f : .02f); const FVector2D S[4] = { {1,1},{-1,1},{-1,-1},{1,-1} }; for (int32 q = 0; q < 4; ++q) { const FVector2D& s = S[q], &e = S[(q + 1) % 4]; Tw.Beam((C + FVector(s.X * a, s.Y * a, z0)) * 100, (C + FVector(s.X * b, s.Y * b, z1)) * 100, 110, 110); Tw.Beam((C + FVector(s.X * a, s.Y * a, z0)) * 100, (C + FVector(e.X * b, e.Y * b, z1)) * 100, 55, 55); Tw.Beam((C + FVector(s.X * b, s.Y * b, z1)) * 100, (C + FVector(e.X * b, e.Y * b, z1)) * 100, 60, 60); } } Tw.Col = FL(1, .9f, .8f, .5f); Tw.Box((C + FVector(0, 0, H * .55)) * 100, { 1000,1000,350 }); Tw.Col = FL(1, .05f, .05f, 1); Tw.Cyl((C + FVector(0, 0, H)) * 100, (C + FVector(0, 0, H + 32)) * 100, 90, 25, 6); Add(Tw, Surf(0), NoCol, false); }
	// Elevated expressway crossing the ward
	{ FKit Ex; const double y = 1.5 * P; Ex.Col = Mat(.26f, .27f, .32f); Ex.Box(FVector(0, P * -2.5, 13) * 100, FVector(700, 7.5, .8) * 100); for (int32 q = -1; q < 2; q += 2) { Ex.Col = Mat(.32f, .33f, .38f); Ex.Box(FVector(0, P * -2.5 + q * 7.4, 14.3) * 100, FVector(700, .2, .7) * 100); Ex.Col = FL(1, .55f, .15f, M.Lamps ? .7f : .05f); Ex.Box(FVector(0, P * -2.5 + q * 7.62, 13.5) * 100, FVector(700, .03, .06) * 100); } (void)y; Add(Ex, Surf(.6f)); }
	UMaterialInstanceDynamic* Bm = DriftMID(this, TEXT("M_Building")); Keep.Add(Bm); Bm->SetScalarParameterValue(TEXT("Lit"), M.Lit); Bm->SetScalarParameterValue(TEXT("Emis"), M.Lamps ? 1.7f : .5f); if (!M.Lamps) { Bm->SetVectorParameterValue(TEXT("ColA"), FL(.42f, .43f, .45f)); Bm->SetVectorParameterValue(TEXT("ColB"), FL(.62f, .56f, .50f)); Bm->SetVectorParameterValue(TEXT("Glass"), FL(.10f, .15f, .20f)); }
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")); Inst(Cube, Bd, 0, true, Bm); FKit Rk; Rk.Col = Mat(.20f, .20f, .25f); Rk.Box(FVector(0), FVector(50)); UStaticMesh* Rs = FKit::ToMesh(this, { { &Rk, Surf(.5f) } }); Keep.Add(Rs); Inst(Rs, Rf, 400);
	if (Tr.Num()) Inst(TreeMesh(1, 4), Tr); Add(Pv, Surf(.7f, M.Wet > .4f ? .35f : .8f), GroundCol); Add(Pd, Surf(.4f)); Add(Dt, Surf(.25f, .6f, 5)); if (auto* W = Add(Wall, DriftMat(TEXT("M_Surface")), WallCol, false)) W->SetVisibility(false);
	auto Sm = [&](const TCHAR* T) { UMaterialInstanceDynamic* S = DriftMID(this, TEXT("M_Sign")); S->SetTextureParameterValue(TEXT("Tex"), LoadObject<UTexture>(nullptr, T)); S->SetScalarParameterValue(TEXT("Glow"), M.Lamps ? 1.5f : .55f); Keep.Add(S); return S; }; Add(SgV, Sm(TEXT("/Game/Gen/T_SignsV.T_SignsV")), NoCol, false); Add(SgH, Sm(TEXT("/Game/Gen/T_SignsH.T_SignsH")), NoCol, false); ParkedCars(Cars);
	for (size_t i = 3; i + 3 < Course.n.size(); ++i) { const double k = FMath::Abs(Course.n[i].k); if (k > .05 && k >= FMath::Abs(Course.n[i - 1].k) && k > FMath::Abs(Course.n[i + 1].k)) { const auto& q = Course.n[i]; if (!Clips.Num() || FVector::Dist(Clips.Last().P, U(q.p)) > 3000) AddClip(U(q.p + q.right * (q.k > 0 ? -4.0 : 4.0)), 380); } }
	Start = U(Course.n[2].p); StartYaw = FMath::Atan2(Course.n[2].dir.y, Course.n[2].dir.x);
}

void ADriftWorld::BuildDocks()
{
	const FMood& M = MoodDef(Mood); Course = drift::MakeDocks(); const double Hx = 150, Hy = 112; FKit Gd; Gd.Quad(FVector(-Hx, -Hy, 0) * 100, FVector(Hx, -Hy, 0) * 100, FVector(Hx, Hy, 0) * 100, FVector(-Hx, Hy, 0) * 100, FVector::UpVector);
	UMaterialInstanceDynamic* Rm = DriftMID(this, TEXT("M_Road")); Keep.Add(Rm); Rm->SetScalarParameterValue(TEXT("Mode"), 2); Rm->SetScalarParameterValue(TEXT("Wet"), M.Wet); Rm->SetVectorParameterValue(TEXT("Lot"), FL(0, 0, 126, 84)); Add(Gd, Rm, GroundCol);
	FKit Dt, Wall, Sg; const FL Neon[4] = { {1,.38f,.26f},{.30f,.68f,1},{1,.72f,.38f},{.85f,.92f,1} };
	for (int32 q = 0; q < 4; ++q) { const FVector d = FRotator(0, q * 90, 0).RotateVector(FVector::ForwardVector), t(-d.Y, d.X, 0); const double r = q & 1 ? Hy : Hx, l = q & 1 ? Hx : Hy; Dt.Col = Mat(.50f, .50f, .52f); Dt.Box((d * r + FVector(0, 0, .2)) * 100, (d.GetAbs() * .5 + t.GetAbs() * l + FVector(0, 0, .65)) * 100); const FVector Tn = t; for (double s = -l; s < l; s += 6) { Dt.Col = (int32((s + l) / 6) & 1) ? Mat(.85f, .10f, .05f) : Mat(.9f, .9f, .88f); Dt.Box((d * (r - .52) + Tn * (s + 3) + FVector(0, 0, .55)) * 100, (d.GetAbs() * .04 + t.GetAbs() * 3 + FVector(0, 0, .18)) * 100); } SolidBox(Wall, (d * (r + .3) + FVector(0, 0, 2)) * 100, (d.GetAbs() * .8 + t.GetAbs() * l + FVector(0, 0, 3)) * 100); }
	// Container stacks frame the course
	auto Box20 = [&](FVector P, double Yaw, int32 Lv) { const FQuat Q(FVector::UpVector, FMath::DegreesToRadians(Yaw)); const FL Cc[6] = { Mat(.62f,.10f,.07f),Mat(.05f,.22f,.42f),Mat(.80f,.42f,.05f),Mat(.08f,.35f,.30f),Mat(.55f,.56f,.60f),Mat(.42f,.10f,.30f) }; for (int32 l = 0; l < Lv; ++l) { const FL C = Cc[Rng.RandHelper(6)]; const FVector O = P + FVector(0, 0, 1.3 + l * 2.62); Dt.Col = C; Dt.Box(O * 100, { 605,122,130 }, Q); Dt.Col = C * .62f; Dt.Col.A = 0; for (int32 k = -9; k <= 9; ++k) for (int32 e = -1; e < 2; e += 2) Dt.Box((O + Q.RotateVector(FVector(k * .62, e * 1.235, 0))) * 100, { 13,2.5,118 }, Q); } SolidBox(Wall, (P + FVector(0, 0, 2)) * 100, { 610,126,200 }, Q); };
	for (int32 k = 0; k < 11; ++k) Box20(FVector(-132 + k * 13.2 + (k > 5 ? 0 : 0), -103, 0), 0, 1 + Rng.RandHelper(4)); for (int32 k = 0; k < 7; ++k) Box20(FVector(143, -80 + k * 13.5, 0), 90, 1 + Rng.RandHelper(4)); Box20({ -72,-20,0 }, 0, 2); Box20({ -72,-17,0 }, 0, 1); Box20({ -62,24,0 }, 90, 2); Box20({ 58,-22,0 }, 25, 2); Box20({ 6,16,0 }, 0, 1);
	// Warehouse with big sign
	Dt.Col = Mat(.30f, .32f, .38f); Dt.Box(FVector(70, 134, 6) * 100, FVector(60, 20, 7) * 100); SolidBox(Wall, FVector(70, 134, 6) * 100, FVector(60, 20, 7) * 100); for (int32 k = -5; k <= 5; ++k) { Dt.Col = Mat(.22f, .24f, .30f); Dt.Box(FVector(70 + k * 10, 113.8, 3) * 100, FVector(3.6, .2, 3) * 100); Dt.Col = FL(1, .75f, .4f, M.Lamps ? .7f : .05f); Dt.Box(FVector(70 + k * 10, 113.6, 7) * 100, FVector(1.2, .3, .15) * 100); } Sign(Sg, FVector(70, 113.3, 10) * 100, FVector(0, -1, 0), 1100, 550, false, 27); Sign(Sg, FVector(40, 113.3, 9.6) * 100, FVector(0, -1, 0), 700, 350, false, 6); Sign(Sg, FVector(100, 113.3, 9.6) * 100, FVector(0, -1, 0), 700, 350, false, 21);
	Spots.Add({ FVector(12.5, 113.2, 8) * 100, FVector(0, -1, 0), 560 }); Spots.Add({ FVector(-72, -21.35, 2.75) * 100, FVector(0, -1, 0), 210 }); Spots.Add({ FVector(6, 14.65, 1.5) * 100, FVector(0, -1, 0), 190 });
	// Mast lights
	for (int32 i = -1; i <= 1; ++i) for (int32 j = -1; j < 2; j += 2) { const FVector B(i * 92 + (j > 0 ? 12 : -12), j * 98, 0); Dt.Col = Mat(.14f, .15f, .19f); Dt.Cyl(B * 100, (B + FVector(0, 0, 18)) * 100, 28, 16, 10); SolidPost(B * 100, 28, 1800); Dt.Col = M.Lamps ? FL(.85f, .93f, 1, 1) : Mat(.8f, .8f, .8f); for (int32 k = -1; k <= 1; ++k) Dt.Box((B + FVector(k * 1.3, -j * .5, 18)) * 100, { 50, 22, 32 }); if (M.Lamps) Lamp((B + FVector(0, -j * 9, 14)) * 100, i ? FL(.80f, .90f, 1) : FL(1, .78f, .55f), 1700, 62); }
	// Painted lane edges and direction arrows, so the course reads at speed
	{ FKit Ln; const int32 Nn = int32(Course.n.size()); auto Pt = [&](int32 i, double l) { const auto& q = Course.n[i % Nn]; return U(q.p + q.right * l) + FVector(0, 0, 1.2); }; for (int32 i = 0; i < Nn; ++i) { Ln.Col = Mat(.70f, .70f, .68f); for (int32 q = -1; q < 2; q += 2) Ln.Quad(Pt(i, q * 7.8), Pt(i, q * 8.0), Pt(i + 1, q * 8.0), Pt(i + 1, q * 7.8), FVector::UpVector); if (i % 9 == 4) { Ln.Col = Mat(.80f, .42f, .06f); const auto& q = Course.n[i]; const FVector C = Pt(i, 0), F = D3(q.dir) * 100, R = D3(q.right) * 100; for (int32 e = -1; e < 2; e += 2) Ln.Quad(C + F * 1.2, C + F * .7, C - F * .5 + R * e * .9, C + R * e * .9, FVector::UpVector); } } Add(Ln, Surf(.8f, .6f), NoCol, false); }
	// Course cones, tyre stacks and clipping points
	TArray<FVector> Cn; for (size_t i = 0; i < Course.n.size(); ++i) { const auto& q = Course.n[i]; if (FMath::Abs(q.k) > .022 && i % 2 == 0) Cn.Add(U(q.p + q.right * (q.k > 0 ? 8.0 : -8.0))); }
	int32 Lc = -99; for (int32 i = 2; i + 2 < int32(Course.n.size()); ++i) { const auto& q = Course.n[i]; const double k = FMath::Abs(q.k); if (k > .024 && k >= FMath::Abs(Course.n[i - 1].k) && k >= FMath::Abs(Course.n[i + 1].k) && i - Lc > 9) { Lc = i; AddClip(U(q.p + q.right * (q.k > 0 ? 4.2 : -4.2)), 330); const drift::V3 T = q.p + q.right * (q.k > 0 ? 10.5 : -10.5); for (int32 a = 0; a < 5; ++a) for (int32 z = 0; z < 3; ++z) { const FVector P = (D3(T) + FVector(cos(a * 1.257) * .62, sin(a * 1.257) * .62, .13 + z * .25)) * 100; Dt.Col = z == 1 ? Mat(.85f, .85f, .83f) : Mat(.04f, .04f, .05f); Dt.Cyl(P - FVector(0, 0, 11), P + FVector(0, 0, 11), 33, 33, 12); } SolidBox(Wall, U(T) + FVector(0, 0, 60), FVector(85, 85, 80)); } }
	Cones(Cn); TArray<FTransform> Cr; for (int32 k = 0; k < 14; ++k) if (k % 5 != 3) Cr.Add(FTransform(FRotator(0, -90 + Rng.FRandRange(-4, 4), 0), FVector(-128 + k * 4.4, 104, 0) * 100)); ParkedCars(Cr);
	// Harbour cranes
	for (int32 k = 0; k < 3; ++k) { const FVector C(-190 - k * 10, -90 + k * 82, 0); Dt.Col = k == 1 ? Mat(.80f, .14f, .06f) : Mat(.55f, .58f, .64f); for (int32 a = -1; a < 2; a += 2) for (int32 b = -1; b < 2; b += 2) { Dt.Beam((C + FVector(a * 9, b * 11, -6)) * 100, (C + FVector(a * 7, b * 9, 44)) * 100, 150, 150); SolidPost((C + FVector(a * 9, b * 11, -6)) * 100, 110, 4000); } Dt.Box((C + FVector(0, 0, 44)) * 100, { 950,1050,130 }); Dt.Beam((C + FVector(-32, 0, 47)) * 100, (C + FVector(52, 0, 47)) * 100, 260, 220); Dt.Beam((C + FVector(0, 0, 47)) * 100, (C + FVector(4, 0, 66)) * 100, 130, 130); Dt.Beam((C + FVector(4, 0, 66)) * 100, (C + FVector(50, 0, 48)) * 100, 40, 40); Dt.Beam((C + FVector(4, 0, 66)) * 100, (C + FVector(-30, 0, 48)) * 100, 40, 40); Dt.Col = FL(1, .06f, .05f, 1); Dt.Box((C + FVector(4, 0, 67)) * 100, FVector(70)); Dt.Box((C + FVector(52, 0, 49)) * 100, FVector(60)); }
	// Suspension bridge over the bay
	{ const FVector A(-900, 620, 0), B(900, 760, 0), D = (B - A).GetSafeNormal(); Dt.Col = Mat(.70f, .72f, .80f); Dt.Beam((A + FVector(0, 0, 42)) * 100, (B + FVector(0, 0, 42)) * 100, 1800, 420); for (int32 k = 0; k < 2; ++k) { const FVector T = A + (B - A) * (k ? .72 : .28); for (int32 e = -1; e < 2; e += 2) Dt.Box((T + FVector(0, e * 9, 60)) * 100, { 260, 200, 7000 }); Dt.Box((T + FVector(0, 0, 112)) * 100, { 220, 1000, 300 }); Dt.Box((T + FVector(0, 0, 78)) * 100, { 200, 1000, 200 }); } FVector Pv; for (int32 s = 0; s <= 60; ++s) { const double t = s / 60.; double z; if (t < .28) z = FMath::Lerp(44., 128., FMath::Square(t / .28)); else if (t > .72) z = FMath::Lerp(44., 128., FMath::Square((1 - t) / .28)); else z = 50 + 78 * FMath::Square((t - .5) / .22); const FVector W = A + (B - A) * t + FVector(0, 0, z); if (s) { Dt.Col = Mat(.7f, .72f, .8f); Dt.Beam(Pv * 100, W * 100, 90, 90); } Dt.Col = Hot(s % 2 ? Neon[1] : FL(.9f, .95f, 1), M.Lamps ? 1 : .05f); Dt.Box(W * 100, FVector(120)); Dt.Box((A + (B - A) * t + FVector(0, 0, 45)) * 100, FVector(90)); Pv = W; } (void)D; }
	Add(Dt, Surf(.45f, .6f, 5)); if (auto* W = Add(Wall, DriftMat(TEXT("M_Surface")), WallCol, false)) W->SetVisibility(false); UMaterialInstanceDynamic* Sm = DriftMID(this, TEXT("M_Sign")); Sm->SetScalarParameterValue(TEXT("Glow"), M.Lamps ? 2.4f : .95f); Add(Sg, Sm, NoCol, false);
	// Ferris wheel
	{ FKit F, S; const double R = 48; for (int32 k = 0; k < 24; ++k) { const double a = 2 * PI * k / 24, b = 2 * PI * (k + 1) / 24; auto P = [&](double t, double r, double x) { return FVector(x, cos(t) * r, sin(t) * r) * 100; }; for (int32 e = -1; e < 2; e += 2) { F.Col = Hot(Neon[k % 4], M.Lamps ? .9f : .08f); F.Beam(P(a, R, e * 3), P(b, R, e * 3), 80, 80); F.Beam(P(a, 4, e * 3), P(a, R, e * 3), 38, 38); F.Col = Hot(Neon[(k / 6) % 4], M.Lamps ? .7f : .06f); F.Beam(P(a, R * .62, e * 3), P(b, R * .62, e * 3), 45, 45); } F.Col = Hot(Mix(Neon[(k + 1) % 4], FL::White, .4f), M.Lamps ? .4f : .03f); F.Blob(P(a, R + 1.5, 0), { 190,170,200 }, 6, 0, 1); } F.Col = FL(1, .95f, .9f, M.Lamps ? 1 : .05f); F.Cyl({ -450,0,0 }, { 450,0,0 }, 420, 420, 24); Ferris = Add(F, Surf(0, .5f, 4), NoCol, false); const FVector C(245, 205, 58); Ferris->SetWorldLocationAndRotation(C * 100, FRotator(0, 35, 0)); S.Col = Mat(.75f, .76f, .82f); for (int32 e = -1; e < 2; e += 2) for (int32 q = -1; q < 2; q += 2) S.Beam(FVector(e * 6, 0, 0) * 100, FVector(e * 9, q * 24, -62) * 100, 190, 190); auto* Sp = Add(S, Surf(.3f), NoCol, false); Sp->SetWorldLocationAndRotation(C * 100, FRotator(0, 35, 0)); }
	{ FKit W; const double R = 9000; W.Quad(FVector(-R, -R, -3) * 100, FVector(R, -R, -3) * 100, FVector(R, R, -3) * 100, FVector(-R, R, -3) * 100, FVector::UpVector); UMaterialInstanceDynamic* Wm = DriftMID(this, TEXT("M_Water")); Wm->SetVectorParameterValue(TEXT("Deep"), Mix(M.Zenith, FL(.01f, .05f, .06f), .6f) * .5f); Wm->SetVectorParameterValue(TEXT("Shallow"), Mix(M.Mid, M.Horizon, .4f) * .7f); Wm->SetVectorParameterValue(TEXT("Glint"), M.Sun * (M.Lamps && Mood != EMood::Sunset ? .5f : 1.2f)); Keep.Add(Wm); Add(W, Wm, NoCol, false); FKit Q; Q.Col = Mat(.28f, .28f, .32f); Q.Box({ 0,0,-300 }, { Hx * 100 + 5500, Hy * 100 + 4500, 290 }); Add(Q, Surf(.7f), NoCol, false); }
	// City skyline across the water
	{ TArray<FTransform> T; for (int32 k = 0; k < 150; ++k) { const double a = Rng.FRandRange(-1.2, .5), r = Rng.FRandRange(720, 1050), h = Rng.FRandRange(18, 75) * (1 + .8 * FMath::Exp(-FMath::Square((a + .3) * 3))); const double Sy = Rng.FRandRange(22, 48), Sx = Rng.FRandRange(22, 48); T.Add(FTransform(FQuat::Identity, FVector(cos(a) * r, sin(a) * r, h - 3) * 100, FVector(Sx, Sy, h * 2))); } UMaterialInstanceDynamic* Bm = DriftMID(this, TEXT("M_Building")); Keep.Add(Bm); Bm->SetScalarParameterValue(TEXT("Lit"), M.Lit * .7f); Bm->SetScalarParameterValue(TEXT("Emis"), M.Lamps ? 2.2f : .3f); if (Mood == EMood::Sunset || !M.Lamps) Bm->SetVectorParameterValue(TEXT("Glass"), Mix(M.Mid, M.Zenith, .5f) * .5f); Inst(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")), T, 0, false, Bm); }
	Mountains(330000, -400, 3, 1.35); Start = U(Course.n[0].p); StartYaw = FMath::Atan2(Course.n[0].dir.y, Course.n[0].dir.x);
}

void ADriftWorld::Build(EPlace P, EMood M)
{
	Place = P; Mood = M; RoadGrip = 1 - .20 * MoodDef(M).Wet * (MoodDef(M).Wet > .9f ? 1 : .15); if (Snowy()) RoadGrip = drift::SnowGrip * (M == EMood::Storm ? .92 : 1); const double T0 = FPlatformTime::Seconds();
	if (auto* Pc = LoadObject<UMaterialParameterCollection>(nullptr, TEXT("/Game/Gen/MPC_World.MPC_World"))) UKismetMaterialLibrary::SetScalarParameterValue(this, Pc, TEXT("Snow"), M == EMood::Snow && P != EPlace::Snow ? 1.f : 0.f); // the snowfield is built white as it is
	if (P == EPlace::Touge) BuildTouge(); else if (P == EPlace::City) BuildCity(); else if (P == EPlace::Docks) BuildDocks(); else if (P == EPlace::Highway) BuildHighway(); else if (P == EPlace::Circuit) BuildCircuit(); else if (P == EPlace::Snow) BuildSnow(); else if (P == EPlace::Airfield) BuildAirfield(); else BuildBiedronka(); Wolves(); Sky();
	if (FParse::Param(FCommandLine::Get(), TEXT("dsolids"))) { double Q[6] = {}; for (size_t i = 0; i < Solids.Count(); ++i) { double z; const drift::Obb& b = Solids.Shape(i, z); Q[0] += b.x; Q[1] += b.y; Q[2] += z; Q[3] += b.hx; Q[4] += b.hy; Q[5] += b.x * b.y * 1e-3; } UE_LOG(LogTemp, Display, TEXT("DRIFTR solids %d: %.3f %.3f %.3f %.3f %.3f %.3f, things %.2f"), int32(Solids.Count()), Q[0], Q[1], Q[2], Q[3], Q[4], Q[5], InstSum); } // the game and the browser have to agree on every wall
	UE_LOG(LogTemp, Display, TEXT("DRIFTR wolves: %d of %d spots, first at %s"), Spots.Num() ? FMath::Clamp(Spots.Num() / 2, 1, 3) : 0, Spots.Num(), Spots.Num() ? *(Spots[0].P * .01).ToCompactString() : TEXT("-")); InstSum = 0; UE_LOG(LogTemp, Display, TEXT("DRIFTR world %d mood %d built in %.2fs, %d lamps, %d clips, %d solids"), int32(P), int32(M), FPlatformTime::Seconds() - T0, NumLamps, Clips.Num(), int32(Solids.Count()));
}
