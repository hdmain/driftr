#include "Car/DriftCar.h"
#include "Audio/CarAudio.h"
#include "Camera/CameraComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Components/SpotLightComponent.h"
#include "Engine/World.h"
#include "FX/DriftFX.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include "World/DriftWorld.h"

static FVector UU(const drift::V3& P) { return FVector(P.x, P.y, P.z) * 100; }
static drift::V3 MM(const FVector& P) { return drift::V3(P.X * .01, P.Y * .01, P.Z * .01); }
static FQuat QQ(const drift::Q4& Q) { return FQuat(Q.x, Q.y, Q.z, Q.w); }

ADriftCar::ADriftCar()
{
	PrimaryActorTick.bCanEverTick = true; RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Body = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Body")); Body->SetupAttachment(RootComponent); Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	for (int32 i = 0; i < 4; ++i) { Wheels[i] = CreateDefaultSubobject<UProceduralMeshComponent>(*FString::Printf(TEXT("Wheel%d"), i)); Wheels[i]->SetupAttachment(RootComponent); Wheels[i]->SetCollisionEnabled(ECollisionEnabled::NoCollision); Tyres[i] = CreateDefaultSubobject<UProceduralMeshComponent>(*FString::Printf(TEXT("Tyre%d"), i)); Tyres[i]->SetupAttachment(RootComponent); Tyres[i]->SetCollisionEnabled(ECollisionEnabled::NoCollision); }
	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera")); Camera->SetupAttachment(RootComponent); Camera->SetUsingAbsoluteLocation(true); Camera->SetUsingAbsoluteRotation(true); Camera->bConstrainAspectRatio = false;
	Head = CreateDefaultSubobject<USpotLightComponent>(TEXT("Head")); Head->SetupAttachment(RootComponent); Head->SetIntensityUnits(ELightUnits::Candelas); Head->SetIntensity(260); Head->SetAttenuationRadius(6500); Head->SetOuterConeAngle(36); Head->SetInnerConeAngle(12); Head->SetLightColor(FLinearColor(1, .90f, .72f)); Head->SetRelativeRotation(FRotator(-4, 0, 0));
	auto Pt = [&](const TCHAR* N, FLinearColor C, float R) { auto* L = CreateDefaultSubobject<UPointLightComponent>(N); L->SetupAttachment(RootComponent); L->SetIntensityUnits(ELightUnits::Candelas); L->SetIntensity(0); L->SetAttenuationRadius(R); L->SetLightColor(C); L->SetCastShadows(false); return L; };
	Tail = Pt(TEXT("Tail"), FLinearColor(1, .03f, .04f), 700); Flash = Pt(TEXT("Flash"), FLinearColor(1, .45f, .12f), 900); { auto* L = CreateDefaultSubobject<USpotLightComponent>(TEXT("Glow")); L->SetupAttachment(RootComponent); L->SetIntensityUnits(ELightUnits::Candelas); L->SetIntensity(0); L->SetAttenuationRadius(330); L->SetOuterConeAngle(80); L->SetInnerConeAngle(35); L->SetCastShadows(false); L->SetRelativeRotation(FRotator(-90, 0, 0)); L->SetSpecularScale(.3f); Glow = L; } // points at the road, so it never lights the cabin
	auto Pm = [&](const TCHAR* N, USceneComponent* Pa) { auto* M = CreateDefaultSubobject<UProceduralMeshComponent>(N); M->SetupAttachment(Pa); M->SetCollisionEnabled(ECollisionEnabled::NoCollision); M->SetVisibility(false); return M; }; Cabin = Pm(TEXT("Cabin"), Body); SteerW = Pm(TEXT("SteerW"), Cabin); Needles[0] = Pm(TEXT("Needle0"), Cabin); Needles[1] = Pm(TEXT("Needle1"), Cabin); for (int32 i = 0; i < 6; ++i) { Arm[i] = Pm(*FString::Printf(TEXT("Arm%d"), i), Cabin); Arm[i]->SetVisibility(true); } for (auto* M : { Cabin.Get(), SteerW.Get(), Needles[0].Get(), Needles[1].Get() }) M->SetVisibility(true); for (int32 i = 0; i < 4; ++i) { Caliper[i] = Pm(*FString::Printf(TEXT("Caliper%d"), i), RootComponent); Caliper[i]->SetVisibility(true); }
	for (int32 i = 0; i < 3; ++i)
	{
		// What the mirrors see. Drawn by hand in Mirrors(), one at a time, so a frame never pays for all of them
		auto* R = CreateDefaultSubobject<USceneCaptureComponent2D>(*FString::Printf(TEXT("Rear%d"), i)); R->SetupAttachment(Body); R->bCaptureEveryFrame = false; R->bCaptureOnMovement = false; R->bAlwaysPersistRenderingState = true; R->CaptureSource = ESceneCaptureSource::SCS_SceneColorHDRNoAlpha; R->FOVAngle = i ? 44 : 38; R->MaxViewDistanceOverride = 60000; auto& F = R->ShowFlags; F.SetMotionBlur(false); F.SetBloom(false); F.SetDynamicShadows(false); F.SetAmbientOcclusion(false); F.SetScreenSpaceReflections(false); F.SetVolumetricFog(false); F.SetAntiAliasing(false); F.SetTemporalAA(false); F.SetLensFlares(false); Rear[i] = R;
	} Dome = Pt(TEXT("Dome"), FLinearColor(.80f, .88f, 1), 170); Dome->SetupAttachment(Body); Dome->SetVisibility(false);
	Audio = CreateDefaultSubobject<UCarAudio>(TEXT("Audio")); Audio->SetupAttachment(RootComponent); Audio->bAllowSpatialization = false; Audio->bAutoActivate = false;
}
void ADriftCar::Init(ADriftWorld* W, ADriftFX* F) { World = W; FX = F; if (Peer < 0) Audio->Start(); }

void ADriftCar::Configure(const drift::CarSpec& S, const drift::Tune& T, const FCarLook& L, bool bRe)
{
	const drift::V3 P = Sim.pos; const drift::Q4 R = Sim.rot; const bool Had = Sim.spec.id.size() > 0; const drift::Assists As = Sim.assists; Sim.Setup(S, T); Sim.assists = As; Look = L; if (Had) { Sim.pos = P; Sim.rot = R; }
	Audio->Cyl = S.cylinders; Audio->Redline = float(Sim.Redline()); if (!bRe) return;
	Kits = FCarKits(); BuildCarBody(S, L, Kits); Mids.Reset(); Body->ClearAllMeshSections(); const FMood& Md = MoodDef(World ? World->Mood : EMood::Sunset);
	auto Mk = [&](const TCHAR* N) { auto* M = DriftMID(this, N); Mids.Add(M); return M; }; auto Sf = [&](float Ro, float Me, float Em) { auto* M = Mk(TEXT("M_Surface")); M->SetScalarParameterValue(TEXT("Grain"), 0); M->SetScalarParameterValue(TEXT("Rough"), Ro); M->SetScalarParameterValue(TEXT("Metal"), Me); M->SetScalarParameterValue(TEXT("Emis"), Em); M->SetScalarParameterValue(TEXT("RandomTint"), 0); M->SetScalarParameterValue(TEXT("Own"), 0); return M; };
	auto* Pa = Mk(L.Finish == 2 ? TEXT("M_PaintMatte") : TEXT("M_Paint")); const FLinearColor C1 = PaintColors()[L.Paint].C, C2 = PaintColors()[L.Paint2].C; Pa->SetVectorParameterValue(TEXT("C1"), C1); Pa->SetVectorParameterValue(TEXT("C2"), C2); Pa->SetScalarParameterValue(TEXT("Pattern"), L.Livery); static const float Ro[5] = { .42f, .38f, .62f, .36f, .10f }, Me[5] = { .0f, .72f, 0, .45f, 1 }; Pa->SetScalarParameterValue(TEXT("Rough"), Ro[L.Finish]); Pa->SetScalarParameterValue(TEXT("Metal"), Me[L.Finish]); Pa->SetScalarParameterValue(TEXT("Gloss"), L.Finish == 2 ? 0.f : 1.f); Pa->SetScalarParameterValue(TEXT("PearlAmt"), L.Finish == 3 ? 1.f : 0.f); Pa->SetVectorParameterValue(TEXT("Pearl"), FLinearColor(C1.B * .6f + .25f, C1.R * .5f + .2f, C1.G * .5f + .7f)); 
	auto* Gl = Mk(TEXT("M_GlassClear")); Gl->SetVectorParameterValue(TEXT("Sky"), FMath::Lerp(Md.Mid, Md.Horizon, .5f)); TailM = Sf(.3f, 0, 2); auto* Sg = Mk(TEXT("M_Sign")); Sg->SetScalarParameterValue(TEXT("Glow"), Md.Lamps ? .45f : .85f);
	auto* Dk = Sf(.65f, 0, 0); SnowM = { Pa, Gl, Dk }; SnowSet = -1; if (SnowOn <= 0 && World && World->Snowing()) SnowOn = .45; UMaterialInterface* Ms[CP_Num] = { Pa, Dk, Gl, Sf(.2f, 0, Md.Lamps ? 5.f : .5f), TailM, Sf(.28f, .7f, 0), Sg }; for (int32 i = 0; i < CP_Num; ++i) { FKit K = Kits.P[i]; K.Scale(100); K.ToSection(Body, i, Ms[i]); } { FKit Wf; BuildSticker(Kits, L.Sticker, Wf); if (!Wf.Empty()) { Wf.Scale(100); auto* Wm = Mk(TEXT("M_Wolf")); Wm->SetScalarParameterValue(TEXT("Glow"), Md.Lamps ? (World && World->Mood == EMood::Snow ? .45f : .9f) : .30f); Wf.ToSection(Body, CP_Num + 3, Wm); } } Body->SetRelativeLocation(FVector(0, 0, -S.cgH * 100));
	// Seen from the seat the painted cabin gives way to a modelled interior
	{
		FKit Cut = Kits.P[CP_Paint]; Cut.I.SetNum(Kits.BodyIndices); Cut.Scale(100); Cut.ToSection(Body, CP_Num, Pa); FKit Mf = Kits.MirrorFace, Li = Kits.Lining; Mf.Scale(100); Li.Scale(100); Mf.ToSection(Body, CP_Num + 1, Sf(.12f, 0, 0)); Li.ToSection(Body, CP_Num + 2, Sf(.8f, 0, 0));
		Kits.PaintCol = FLinearColor(C1.R, C1.G, C1.B, 0); Inside = FInterior(); BuildInterior(Kits, Inside); auto* Dm = Sf(.62f, 0, 0); auto* Gm = Sf(.4f, 0, Md.Lamps ? 1.6f : 1.1f); Cabin->ClearAllMeshSections(); FKit A = Inside.Dark, B = Inside.Glow, St = Inside.Steer, Ne = Inside.Needle; for (FKit* k : { &A, &B, &St, &Ne }) k->Scale(100); A.ToSection(Cabin, 0, Dm); B.ToSection(Cabin, 1, Gm); { FKit Dr = Inside.Door, Dv = Inside.Driver; Dr.Scale(100); Dv.Scale(100); Dr.ToSection(Cabin, 2, Sf(.35f, 0, 0)); auto* Dw = Sf(.55f, 0, 0); Dv.ToSection(Cabin, 3, Dw); FKit Lp = Inside.Lap, Vz = Inside.Visor; Lp.Scale(100); Vz.Scale(100); Lp.ToSection(Cabin, 8, Dw); Vz.ToSection(Cabin, 9, Sf(.07f, 0, 0)); for (int32 i = 0; i < 6; ++i) { FKit Ak = i % 3 == 0 ? Inside.Upper : (i % 3 == 1 ? Inside.Fore : Inside.Hand[i / 3]); Ak.Scale(100); Arm[i]->ClearAllMeshSections(); Ak.ToSection(Arm[i], 0, Dw); } FKit Sl = Inside.Shell; Sl.Scale(100); Sl.ToSection(Cabin, 7, Dm); }
		for (int32 q = 0; q < 3 && Peer < 0; ++q) { if (!RearTex[q]) { RearTex[q] = NewObject<UTextureRenderTarget2D>(this); RearTex[q]->ClearColor = FLinearColor(.02f, .02f, .025f); RearTex[q]->InitCustomFormat(q ? 384 : 768, q ? 218 : 186, PF_FloatRGBA, true); Rear[q]->TextureTarget = RearTex[q]; Rear[q]->HiddenComponents.Reset(); if (q == 0) Rear[q]->HiddenActors.Add(this); } auto* Mm = Mk(TEXT("M_Mirror")); Mm->SetTextureParameterValue(TEXT("Tex"), RearTex[q]); FKit Mr = Inside.Mirror[q]; Mr.Scale(100); Mr.ToSection(Cabin, 4 + q, Mm); Rear[q]->SetRelativeLocationAndRotation(Inside.MirrorP[q] * 100, FRotator(q ? -3 : -2, 180 + (q == 1 ? 13 : (q == 2 ? -13 : 0)), 0)); } SteerW->ClearAllMeshSections(); St.ToSection(SteerW, 0, Dm); SteerW->SetRelativeLocation(Inside.WheelP * 100);
		for (int32 q = 0; q < 2; ++q) { Needles[q]->ClearAllMeshSections(); Ne.ToSection(Needles[q], 0, Gm); Needles[q]->SetRelativeLocation(Inside.Dial[q] * 100); } Dome->SetRelativeLocation((Inside.Eye + FVector(.10, .30, .06)) * 100); Dome->SetIntensity(Md.Lamps ? .10f : .35f); Dome->SetSpecularScale(0); ShowCabin(bCabin);
	}
	auto* Rm = Sf(L.Finish == 2 ? .5f : .25f, .55f, 0); Rm->SetVectorParameterValue(TEXT("Tint"), L.Rim == 0 ? FLinearColor(.75f, .77f, .82f) : PaintColors()[(L.Rim - 1) % PaintColors().Num()].C); auto* Rb = Sf(.9f, 0, 0);
	for (int32 i = 0; i < 4; ++i) { FKit A, B, Lt, Bl; BuildWheel(i < 2 ? S.radiusF : S.radiusR, i < 2 ? S.widthF : S.widthR, L.Wheel, A, Lt, B); BuildRimBlur(B, Bl); Lt.Scale(100); Bl.Scale(100); A.Scale(100); B.Scale(100); { FKit Cp; BuildCaliper(i < 2 ? S.radiusF : S.radiusR, i < 2 ? S.widthF : S.widthR, i > 1, Cp); Cp.Scale(100); auto* Cm = Sf(.35f, 0, 0); Cm->SetVectorParameterValue(TEXT("Tint"), FLinearColor(.55f, .03f, .02f)); Cp.ToSection(Caliper[i], 0, Cm); } Wheels[i]->ClearAllMeshSections(); Lt.ToSection(Wheels[i], 0, Rb); B.ToSection(Wheels[i], 1, Rm);
		auto* Bm = Mk(TEXT("M_RimBlur")); FLinearColor Tn; Rm->GetVectorParameterValue(FMaterialParameterInfo(TEXT("Tint")), Tn); Bm->SetVectorParameterValue(TEXT("Tint"), Tn); Bm->SetScalarParameterValue(TEXT("Rough"), L.Finish == 2 ? .55f : .38f); Bm->SetScalarParameterValue(TEXT("Metal"), .5f); BlurM[i] = Bm; RimFade[i] = -1; Tyres[i]->ClearAllMeshSections(); A.ToSection(Tyres[i], 0, Rb); Bl.ToSection(Tyres[i], 1, Bm); }
	Head->SetVisibility(Md.Lamps); if (World && World->Place == EPlace::Highway) { Head->SetAttenuationRadius(15000); Head->SetIntensity(480); Head->SetRelativeRotation(FRotator(-2, 0, 0)); } Head->SetRelativeLocation(FVector(Kits.NoseX * 100 + 12, 0, 18)); Tail->SetSpecularScale(0); Flash->SetSpecularScale(0); Tail->SetRelativeLocation(FVector(Kits.TailX * 100 - 70, 0, 15)); Flash->SetRelativeLocation(FVector(Kits.TailX * 100 - 60, 0, -10)); const FLinearColor Ug = UnderColors()[L.Under].C; Glow->SetLightColor(Ug); Glow->SetIntensity(L.Under ? (Md.Lamps ? 110.f : 55.f) : 0.f); Glow->SetRelativeLocation(FVector(0, 0, -S.cgH * 100 + 42)); Audio->Cyl = S.cylinders;
}
void ADriftCar::ShowCabin(bool bOn)
{
	bCabin = bOn; MirrorTick = -1; Body->SetMeshSectionVisible(CP_Paint, !bOn); Body->SetMeshSectionVisible(CP_Num, bOn); Body->SetMeshSectionVisible(CP_Glass, !bOn); Body->SetMeshSectionVisible(CP_Sign, !bOn); Body->SetMeshSectionVisible(CP_Num + 1, !bOn); Body->SetMeshSectionVisible(CP_Num + 2, !bOn); for (int32 q = 2; q < 8; ++q) Cabin->SetMeshSectionVisible(q, q == 3 ? !bOn : bOn); Cabin->SetMeshSectionVisible(9, !bOn); Cabin->SetRelativeScale3D(FVector(1, bOn ? 1. : .84, 1)); Cabin->SetRelativeLocation(FVector(0, 0, bOn ? 0. : -1.5)); // seen from outside the lining tucks in behind the painted pillars
	 Dome->SetVisibility(bOn);
}
drift::Player ADriftCar::AsPlayer() const
{
	drift::Player P; const FVector F = QQ(Sim.rot).GetAxisX(); const double Off = (Kits.NoseX + Kits.TailX) / 2; P.yaw = FMath::Atan2(F.Y, F.X); P.pos = Sim.pos + drift::V3(F.X * Off, F.Y * Off, 0); P.vel = Sim.vel; P.hx = (Kits.NoseX - Kits.TailX) / 2; P.hy = Kits.HalfW;
	const auto& N = World->Course.n[World->Course.Nearest(P.pos, CourseHint, 30)]; const drift::V3 R = P.pos - N.p; P.s = FMath::Fmod(N.s + R.Dot(N.dir) + World->Course.length, World->Course.length); const drift::Node M = World->Course.At(P.s); P.lat = (P.pos - M.p).Dot(M.right); P.v = Sim.vel.Dot(M.dir); return P;
}
void ADriftCar::Snap() { bSnap = true; Visuals(0); }
void ADriftCar::Place(const FVector& P, double Yaw) { ++Moved; Ghost = 2; Sim.Reset(MM(P), Yaw); CourseHint = World->Course.Nearest(Sim.pos, -1, 0); AI = drift::DriftAI(); StuckT = 0; MouseLook = FVector2D(0); if (World->Place == EPlace::Highway) { const drift::Player Pl = AsPlayer(); static double LastS = -1e9; if (World->Net) World->StartTraffic(Pl); else if (World->Traffic.cars.empty() || FMath::Abs(World->Traffic.Wrap(Pl.s - LastS)) > 150) World->StartTraffic(Pl); else World->Traffic.Clear(Pl.s, Pl.lat, 70, 50); LastS = Pl.s; } Snap(); }
void ADriftCar::ResetToCourse()
{
	++NumResets;
	const int32 i = World->Course.Nearest(Sim.pos, -1, 0); const auto& N = World->Course.n[i]; FHitResult H; FVector P = UU(N.p + N.right * (World->Place == EPlace::Highway ? drift::Highway::Shoulder : 0.)); if (GetWorld()->LineTraceSingleByChannel(H, P + FVector(0, 0, 200), P - FVector(0, 0, 400), ECC_Visibility)) P = H.ImpactPoint; Score.BankNow(); Place(P + FVector(0, 0, 5), FMath::Atan2(N.dir.y, N.dir.x));
}
double ADriftCar::CourseProgress() const { return CourseHint < 0 ? 0 : World->Course.n[CourseHint].s / FMath::Max(1., World->Course.length); }

// Body against an exact solid (TrafficIndex < 0) or another car
void ADriftCar::Strike(const drift::Contact& C, int32 T)
{
	const drift::V3 n(C.nx, C.ny, 0), at(C.px, C.py, Sim.pos.z); auto& Tr = World->Traffic; const double Mo = T < 0 ? 0 : Tr.InvMass(T, C.px, C.py, C.nx, C.ny), Mm = 1 / Sim.mass; Sim.pos += n * ((C.depth + .004) * Mm / (Mm + Mo)); if (T >= 0) Tr.cars[T].pos += n * (-(C.depth + .004) * Mo / (Mm + Mo));
	const drift::V3 p = Sim.pos + (at - Sim.pos) * (T < 0 ? .35 : .45), v = Sim.PointVel(p) - (T < 0 ? drift::V3() : Tr.VelAt(T, C.px, C.py)), vh(v.x, v.y, 0); const double vn = vh.Dot(n); if (vn >= 0) return; const double j = -1.15 * vn / (Sim.InvMassAt(p, n) + Mo); drift::V3 J = n * j, t = vh - n * vn; const double tl = t.Len(); if (tl > .1) J += t * (-FMath::Min(j * .10, tl / (Sim.InvMassAt(p, t * (1 / tl)) + Mo) * .5) / tl);
	const double Om0 = Sim.om.z, Sp = Sim.Speed(); Sim.ApplyImpulse(p, J); if (-vn < Sp * .6) { const double Mx = FMath::Max(.7, FMath::Abs(Om0)); Sim.om.z = FMath::Clamp(Sim.om.z, -Mx, Mx); } if (T >= 0) Tr.Push(T, C.px, C.py, -J.x, -J.y);
	if (T >= 0 && World->Net) { World->Traffic.Mine(T); World->Net->Push(T, C.px, C.py, -J.x, -J.y); } Crunch(at, n, vn, tl);
}
void ADriftCar::Crunch(const drift::V3& At, const drift::V3& N, double Vn, double Tl)
{
	if (-Vn > .4 || Tl > 6) FX->Spark(UU(At), UU(Sim.vel) * .5 + UU(N) * 1.2, FMath::Clamp(int32(-Vn * 4 + Tl * .3), 2, 24)); if (-Vn > .8) { Shake = FMath::Max(Shake, float(FMath::Min(1.8, -Vn * .2))); ++Audio->Bump; } Score.Crash(-Vn); ++NumHits;
}
drift::Obb ADriftCar::Box() const { const FVector X = QQ(Sim.rot).GetAxisX(); const double Of = (Kits.NoseX + Kits.TailX) / 2; return drift::Obb(Sim.pos.x + X.X * Of, Sim.pos.y + X.Y * Of, FMath::Atan2(X.Y, X.X), (Kits.NoseX - Kits.TailX) / 2 - .03, Kits.HalfW - .02); }
// ---------------------------------------------------------------- Other players
void ADriftCar::InitPeer(int32 Id)
{
	Peer = Id; for (auto& R : Rear) if (R) { R->DestroyComponent(); R = nullptr; } Head->SetCastShadows(false); // mirrors and long shadows are for the driver in this seat
	Audio->bAllowSpatialization = true; Audio->bOverrideAttenuation = true; Audio->AttenuationOverrides.bAttenuate = false; Audio->AttenuationOverrides.bSpatialize = true; Audio->Gain = 0; SetActorHiddenInGame(true);
}
void ADriftCar::Report(drift::net::CarState& O) const
{
	O.pos = Sim.pos; O.vel = Sim.vel; O.om = Sim.om; O.rot = Sim.rot; O.steer = Sim.w[0].steer; O.wf = (Sim.w[0].omega + Sim.w[1].omega) / 2; O.wr = (Sim.w[2].omega + Sim.w[3].omega) / 2; for (int32 i = 0; i < 4; ++i) { const auto& W = Sim.w[i]; O.s[i] = W.s; O.slip[i] = W.load > 60 && (W.g.surface != 1 || World->Snowy()) ? W.slipSpeed : 0; O.sat[i] = W.sat; }
	O.rpm = Sim.Rpm(); O.thr = Sim.limiterHit ? .1 : Sim.throttleEff; O.boost = Sim.BoostMax() > .05 ? Sim.boostNow / Sim.BoostMax() : 0; O.gear = Sim.gear; O.brake = In.brake > .05; O.ghost = Ghost > 0; O.moved = Moved; O.pops = uint8(Audio->Pops.load()); O.blow = uint8(Audio->Blow.load()); O.score = uint32(FMath::Clamp(Score.total, 0., 4e9));
}
// Starting places two abreast, eight metres apart
void ADriftCar::PlaceGrid(int32 k)
{
	const auto& C = World->Course; const double S0 = C.n[C.Nearest(MM(World->Start), -1, 0)].s; const auto N = C.At(S0 + 2 + (k / 2) * 8.); FHitResult H; FVector P = UU(N.p + N.right * ((k & 1 ? 1 : -1) * (World->Place == EPlace::Touge ? 3.2 : (World->Place == EPlace::Airfield ? 2.6 : 1.8)))); if (GetWorld()->LineTraceSingleByChannel(H, P + FVector(0, 0, 200), P - FVector(0, 0, 400), ECC_Visibility)) P = H.ImpactPoint; Place(P + FVector(0, 0, 5), FMath::Atan2(N.dir.y, N.dir.x));
}
void ADriftCar::FollowPeer(float Dt)
{
	drift::net::CarState S; const double Now = drift::net::Now(); const bool On = World->Net && World->Net->Predict(Peer, Now, S); if (On != bSeen) { bSeen = On; SetActorHiddenInGame(!On); SeenMoved = -1; } if (!On) { Audio->Gain = 0; if (bHeard) { bHeard = false; Audio->Stop(); } return; }
	// Carry on as before and let the difference to the news melt away
	const drift::V3 Was = Sim.pos + Sim.vel * Dt; Err = Was - S.pos; ErrV = ErrV * FMath::Exp(-Dt * 4); if (SeenMoved != S.moved || Err.Len() > 9) { const bool First = SeenMoved < 0; SeenMoved = S.moved; Err = ErrV = drift::V3(); Sim.rot = S.rot; for (int32 i = 0; i < 4; ++i) FX->Skid(4 * (Peer + 1) + i, false, FVector(0), FVector(0), FVector(0), 0, 0, false); if (First) { SeenPops = S.pops; SeenBlow = S.blow; } }
	Err = Err * FMath::Exp(-Dt * 8); Sim.pos = S.pos + Err; Sim.vel = S.vel + ErrV; Sim.om = S.om; Sim.rot.Integrate(S.om, Dt); const FQuat Q = FQuat::Slerp(QQ(Sim.rot), QQ(S.rot), 1 - FMath::Exp(-Dt * 12)).GetNormalized(); Sim.rot.x = Q.X; Sim.rot.y = Q.Y; Sim.rot.z = Q.Z; Sim.rot.w = Q.W; Ghost = S.ghost ? 1 : 0;
	for (int32 i = 0; i < 4; ++i) { auto& W = Sim.w[i]; W.steer = i < 2 ? S.steer : 0; W.omega = i < 2 ? S.wf : S.wr; W.angle = FMath::Fmod(W.angle + W.omega * Dt, 2 * PI); W.s += (S.s[i] - W.s) * FMath::Min(1.f, Dt * 15); W.slipSpeed = S.slip[i]; W.sat = S.sat[i]; W.load = 3000; W.temp = 95; W.g.surface = World->Snowy(); W.g.n = Sim.rot.Rot(drift::V3(0, 0, 1)); W.contact = Sim.pos + Sim.rot.Rot(drift::V3(W.mount.x, W.mount.y, W.mount.z + W.s - W.radius)); }
	Sim.engOmega = S.rpm * 2 * PI / 60; Sim.throttleEff = S.thr; Sim.boostNow = S.boost * Sim.BoostMax(); Sim.gear = S.gear; In.brake = S.brake ? 1 : 0; PrevBack = PrevBlow = 0; Sim.backfire = SeenPops != S.pops ? 1 : 0; Sim.blowoff = SeenBlow != S.blow ? 1 : 0; SeenPops = S.pops; SeenBlow = S.blow;
	Drive(Dt); Visuals(Dt); Effects(Dt); Audio->Speed = 0; const FVector V = UU(Sim.vel); World->HitCones(UU(Sim.pos) + GetActorForwardVector() * 130, V, 125); World->HitCones(UU(Sim.pos) - GetActorForwardVector() * 130, V, 125);
	// Engines carry about 160 m. Silent ones cost nothing
	double D = 1e9; if (const APlayerController* C = GetWorld()->GetFirstPlayerController(); C && C->PlayerCameraManager) D = FVector::Dist(C->PlayerCameraManager->GetCameraLocation(), GetActorLocation()) * .01; const bool Hr = D < (bHeard ? 175 : 160); if (Hr != bHeard) { bHeard = Hr; if (Hr) Audio->Start(); else Audio->Stop(); } Audio->Gain = Hr ? float(Volume * FMath::Min(1., 9 / FMath::Max(1., D)) * FMath::Clamp((165 - D) / 60, 0., 1.)) : 0.f;
}
void ADriftCar::StrikeCar(const drift::Contact& C, ADriftCar& O)
{
	const double Now = drift::net::Now(); const drift::V3 n(C.nx, C.ny, 0), at(C.px, C.py, Sim.pos.z); const double Mm = 1 / Sim.mass, Mo = 1 / O.Sim.mass; Sim.pos += n * ((C.depth + .004) * Mm / (Mm + Mo)); O.Sim.pos += n * (-(C.depth + .004) * Mo / (Mm + Mo));
	const drift::V3 p = Sim.pos + (at - Sim.pos) * .45, po = O.Sim.pos + (at - O.Sim.pos) * .45, v = Sim.PointVel(p) - O.Sim.PointVel(po), vh(v.x, v.y, 0); const double vn = vh.Dot(n); O.HitAt = Now; if (vn >= 0) return; const double j = -1.15 * vn / (Sim.InvMassAt(p, n) + O.Sim.InvMassAt(po, n)); drift::V3 J = n * j, t = vh - n * vn; const double tl = t.Len(); if (tl > .1) J += t * (-FMath::Min(j * .10, tl * .25 * Sim.mass) / tl);
	const double Om0 = Sim.om.z, Sp = Sim.Speed(); Sim.ApplyImpulse(p, J); if (-vn < Sp * .6) { const double Mx = FMath::Max(.7, FMath::Abs(Om0)); Sim.om.z = FMath::Clamp(Sim.om.z, -Mx, Mx); }
	// Until word comes back, show the other car reacting too, and tell its driver
	const drift::V3 Dv = J * -Mo; O.ErrV += Dv; O.Sim.vel += Dv; if (-vn > .3) World->Net->Bump(O.Peer, at, Dv); Crunch(at, n, vn, tl);
}
// Another player's game says it hit us. If ours saw it as well, it has been dealt with
void ADriftCar::Knocked(const drift::net::News& N)
{
	const double Now = drift::net::Now(); if (Ghost > 0 || bFrozen) return; for (ADriftCar* O : World->Others) if (O && O->Peer == N.id) { if (Now - O->HitAt < .4) return; O->HitAt = Now; }
	drift::V3 Dv(N.push.x, N.push.y, 0); const double L = Dv.Len(); if (L < .05) return; if (L > 25) Dv = Dv * (25 / L); drift::V3 at = N.at - Sim.pos; at.z = 0; if (at.Len() > 2.5) at = at * (2.5 / at.Len()); const double Om0 = Sim.om.z; Sim.ApplyImpulse(Sim.pos + at * .45, Dv * Sim.mass); const double Mx = FMath::Max(1.2, FMath::Abs(Om0)); Sim.om.z = FMath::Clamp(Sim.om.z, -Mx, Mx); Crunch(Sim.pos + at, Dv.Unit(), -FMath::Min(L, 25.), 0);
}
void ADriftCar::Collide(float Dt)
{
	const double F = Kits.NoseX - .04, B = Kits.TailX + .04, W = Kits.HalfW; const FVector2D Pt[12] = { {F,0},{F,W * .85},{F,-W * .85},{F * .6,W},{F * .6,-W},{0,W},{0,-W},{B * .6,W},{B * .6,-W},{B,W * .9},{B,-W * .9},{B,0} };
	const double Om0 = Sim.om.z, Sp0 = FMath::Max(1., Sim.vel.Len()); double Hit = 0;
	for (int32 It = 0; It < 2; ++It) for (const FVector2D& Q : Pt)
	{
		const FVector C = UU(Sim.pos) + QQ(Sim.rot).RotateVector(FVector(Q.X * .55, 0, .10) * 100), E = UU(Sim.pos) + QQ(Sim.rot).RotateVector(FVector(Q.X, Q.Y, .10) * 100); FHitResult H; if (!World->WallRay(C, E, H)) continue;
		FVector N = H.ImpactNormal; if (FVector::DotProduct(N, C - E) < 0) N = -N; N.Z = 0; if (!N.Normalize()) continue; const double Dp = FVector::DotProduct(H.ImpactPoint - E, N); if (Dp <= 0) continue; Sim.pos += drift::V3(N.X, N.Y, 0) * ((Dp + .4) * .01);
		const drift::V3 p = Sim.pos + (MM(H.ImpactPoint) - Sim.pos) * .35, n(N.X, N.Y, N.Z), v = Sim.PointVel(p); const double vn = v.Dot(n); if (vn >= 0) continue; ++NumHits; Hit = FMath::Max(Hit, -vn); const double j = -(1.18) * vn / Sim.InvMassAt(p, n); drift::V3 t = v - n * vn; const double tl = t.Len(); drift::V3 J = n * j; if (tl > .1) { const drift::V3 th = t * (1 / tl); J += th * -FMath::Min(j * .07, tl / Sim.InvMassAt(p, th) * .5); } Sim.ApplyImpulse(p, J);
		if (-vn > .25 || tl > 5) FX->Spark(H.ImpactPoint, UU(v) * .55 + N * 120, FMath::Clamp(int32(-vn * 5 + tl * .25), 1, 22)); if (-vn > 1.2) { Shake = FMath::Max(Shake, float(FMath::Min(1.6, -vn * .22))); ++Audio->Bump; } Score.Crash(-vn);
	}
	// Brushing along a wall costs speed but must not throw the car into a spin
	if (Hit > 0 && Hit < Sp0 * .6) { const double Mx = FMath::Max(.55, FMath::Abs(Om0)); Sim.om.z = FMath::Clamp(Sim.om.z, -Mx, Mx); }
	{ auto Me = [&] { return Box(); }; TArray<drift::Contact, TInlineAllocator<8>> Cs; World->Solids.Touch(Me(), Sim.pos.z - .15, Sim.pos.z + .6, [&](const drift::Contact& c) { Cs.Add(c); }); for (const auto& c : Cs) Strike(c, -1); drift::Contact c; for (size_t i = 0; i < World->Traffic.cars.size(); ++i) if (World->Traffic.Hit(i, Me(), Sim.pos.z, c)) Strike(c, int32(i));
		// Players pass through each other for a moment after a reset, until they are clear
		if (World->Net) { bool In1 = false; for (ADriftCar* O : World->Others) if (O && O->bSeen && FMath::Abs(O->Sim.pos.z - Sim.pos.z) < 1.5 && (O->Sim.pos - Sim.pos).Len() < 9 && drift::Overlap(Me(), O->Box(), c)) { In1 = true; if (Ghost <= 0 && O->Ghost <= 0 && World->Net->collide) StrikeCar(c, *O); } if (Ghost > 0) { Ghost -= Dt; if (Ghost <= 0 && In1) Ghost = .3f; } } else Ghost = 0; }
	WallDist = 9; for (int32 s = -1; s < 2; s += 2) for (int32 e = 0; e < 2; ++e) { const FVector A = UU(Sim.pos) + QQ(Sim.rot).RotateVector(FVector(e ? B : F, s * W, .10) * 100), D = QQ(Sim.rot).RotateVector(FVector(e ? -.5 : .3, s, 0)).GetSafeNormal2D(); FHitResult H; if (World->WallRay(A - D * 20, A + D * 280, H)) WallDist = FMath::Min(WallDist, FMath::Max(0., H.Distance - 20) * .01); }
}
FLinearColor ADriftCar::SmokeTint() const { return SmokeColors()[Look.Smoke].C; }
void ADriftCar::Effects(float Dt)
{
	const FLinearColor Tint = SmokeTint(); double Sq = 0; const FVector Rt = GetActorRightVector(); const bool Snow = World->Snowy(); Snowfall(Dt);
	for (int32 i = 0; i < 4; ++i)
	{
		const drift::Wheel& W = Sim.w[i]; const bool Gr = W.load > 60; const double Sl = Gr ? W.slipSpeed : 0, Hv = FMath::Clamp((W.sat - .85) / 1.5, 0., 1.) * FMath::Clamp(Sl / 4.5, 0., 1.4); const bool Dirt = W.g.surface == 1; if (!Dirt) Sq = FMath::Max(Sq, Hv * FMath::Clamp(W.load / 2600, .35, 1.));
		const FVector P = UU(W.contact), N(W.g.n.x, W.g.n.y, W.g.n.z); const FVector Sr = QQ(Sim.rot).RotateVector(FVector(-FMath::Sin(W.steer), FMath::Cos(W.steer), 0)); if (Snow) FX->Skid(4 * (Peer + 1) + i, Gr && Sim.Speed() > .5, P, N, Sr, W.width * .125, float(FMath::Clamp(Hv * 1.4, 0., 1.)), 2); else FX->Skid(4 * (Peer + 1) + i, Gr && Hv > .10, P, N, Sr, W.width * .1, float(FMath::Clamp(Hv * .85, 0., .85)) * (MoodDef(World->Mood).Wet > .9f ? .35f : 1), Dirt);
		if (Snow && Gr && i > 1 && Sim.Speed() > 9 && FMath::FRand() < Dt * FMath::Min(14., Sim.Speed() * .5)) FX->Smoke(P + Rt * FMath::FRandRange(-9.f, 9.f), UU(Sim.vel) * .35 + FVector(0, 0, 50) + FMath::VRand() * 40, FMath::FRandRange(.35f, .7f), FLinearColor(.80f, .85f, .93f), FMath::FRandRange(.5f, 1.f)); // loose snow behind the wheels
		if (Hv > .16) { const double Tf = Dirt ? .8 : FMath::Clamp((W.temp - 45) / 60, .3, 1.5); SmokeAcc[i] += Dt * Hv * (Dirt ? 16 : 34) * Tf; while (SmokeAcc[i] > 1) { SmokeAcc[i] -= 1; const FVector V = UU(Sim.PointVel(W.contact)) * .22 - GetActorForwardVector() * FMath::Clamp((W.omega * W.radius) * 9, -60., 260.) + FMath::VRand() * 65 + FVector(0, 0, 45); FX->Smoke(P + FMath::VRand() * 14 + Rt * FMath::FRandRange(-9.f, 9.f), V, FMath::FRandRange(.8f, 1.6f) * float(.55 + .65 * FMath::Min(1.3, Hv * Tf)), Snow ? FLinearColor(.80f, .85f, .93f) : (Dirt ? FLinearColor(.62f, .47f, .34f) : Tint), FMath::FRandRange(.9f, 1.9f) * float(.7 + .5 * Tf)); } }
	}
	if (Sim.backfire > PrevBack + .3) { for (int32 e = 0; e < Kits.NumExhaust; ++e) FX->Flame(Body->GetComponentTransform().TransformPosition(Kits.Exhaust[e] * 100), -GetActorForwardVector()); Flash->SetIntensity(7); ++Audio->Pops; } PrevBack = Sim.backfire; if (Sim.blowoff > PrevBlow + .3) ++Audio->Blow; PrevBlow = Sim.blowoff; Flash->SetIntensity(Flash->Intensity * FMath::Exp(-Dt * 16));
	const double Bot = Sim.w[0].s + Sim.w[1].s; if (Bot > .15 && Sim.Speed() > 12 && FMath::FRand() < .4f) FX->Spark(GetActorLocation() - GetActorUpVector() * 38 + GetActorForwardVector() * 120, UU(Sim.vel) * .5, 3);
	Audio->Rpm = float(Sim.Rpm()); Audio->Load = float(Sim.limiterHit ? .1 : Sim.throttleEff); Audio->Boost = float(Sim.BoostMax() > .05 ? Sim.boostNow / Sim.BoostMax() : 0); Audio->Slip = float(FMath::Min(1.15, Sq)); Audio->Speed = float(Sim.Speed()); TailM->SetScalarParameterValue(TEXT("Emis"), In.brake > .05 ? 6.f : (MoodDef(World->Mood).Lamps ? 1.6f : .35f)); Tail->SetIntensity(MoodDef(World->Mood).Lamps ? (In.brake > .05 ? 4.5f : .8f) : 0);
	const double A = FMath::Abs(Score.angle); const float Lt = Score.active ? float(FMath::Clamp((Sim.Speed() - 13) / 16, 0., 1.) * FMath::Clamp((A - 22) / 26, 0., 1.)) : 0; Lines += (Lt - Lines) * FMath::Min(1.f, Dt * 4); if (Score.active && A > 25 && PrevAng <= 25 && Sim.Speed() > 15 && Score.driftTime < .9) Impact = 1; PrevAng = Score.active ? A : 0; Impact = FMath::Max(0.f, Impact - Dt * 9);
}
void ADriftCar::Snowfall(float Dt)
{
	// It settles while the car is slow and blows off in clouds at speed, all but the last of it
	if (!World->Snowing()) return; const double Sp = Sim.Speed(), Was = SnowOn; if (Sp < 11) SnowOn = FMath::Min(1., SnowOn + Dt / 70); else SnowOn = FMath::Max(.18, SnowOn - Dt * (Sp - 11) / 420);
	if (SnowOn < Was && SnowOn > .2 && FMath::FRand() < Dt * 16 * SnowOn) FX->Smoke(GetActorLocation() + GetActorUpVector() * 75 - GetActorForwardVector() * FMath::FRandRange(20.f, 170.f) + GetActorRightVector() * FMath::FRandRange(-55.f, 55.f), UU(Sim.vel) * .45 + FVector(0, 0, 60), FMath::FRandRange(.25f, .6f), FLinearColor(.86f, .90f, .96f), FMath::FRandRange(.5f, 1.f));
	if (FMath::Abs(SnowOn - SnowSet) > .004) { SnowSet = SnowOn; for (auto& M : SnowM) if (M) M->SetScalarParameterValue(TEXT("Own"), float(SnowOn)); }
}
void ADriftCar::Drive(float Dt)
{
	{ const double Lk0 = Sim.assists.direct ? Hands * 7.85 : FMath::Clamp((Peer < 0 ? Sim.steerAngle : Sim.w[0].steer) * 9.5, -9., 9.); /* the driver's own hands, 900 degrees from end to end */ SteerVis += (Lk0 - SteerVis) * FMath::Min(1., Dt * 18.); SteerW->SetRelativeRotation(FRotator(Inside.WheelTilt, 0, 0).Quaternion() * FQuat(FVector::ForwardVector, -SteerVis)); const double Va[2] = { Sim.Rpm() / Sim.Redline() * .85, Sim.Speed() * 3.6 / 320 }; for (int32 q = 0; q < 2; ++q) Needles[q]->SetRelativeRotation(FQuat(FVector::ForwardVector, -FMath::DegreesToRadians(-130 + 260 * FMath::Clamp(Va[q], 0., 1.04)))); }
	// Hands stay on the rim up to a point, then let it run through them. The arms follow, elbows down and out
	const double Af = FMath::Abs(SteerVis), Soft = .55, Hn = FMath::Sign(SteerVis) * (Af < Soft ? Af : Soft + (HandTurn - Soft) * (1 - FMath::Exp(-(Af - Soft) / (HandTurn - Soft)))); const FQuat Q = FRotator(Inside.WheelTilt, 0, 0).Quaternion() * FQuat(FVector::ForwardVector, -Hn); // clockwise, as the driver sees it, for a right turn
	for (int32 q = 0; q < 2; ++q)
	{
		const FVector S = Inside.Shoulder[q], W = Inside.WheelP + Q.RotateVector(Inside.Wrist[q]), D = W - S; const double L = Inside.ArmL, d = FMath::Clamp(D.Size(), .05, 2 * L - .001); const FVector U = D.GetSafeNormal(); FVector Po(-.15, q ? .55 : -.55, -1); Po = (Po - U * Po.Dot(U)).GetSafeNormal(); const FVector E = S + U * (d / 2) + Po * FMath::Sqrt(FMath::Max(0., L * L - d * d / 4));
		Arm[q * 3]->SetRelativeLocationAndRotation(S * 100, FRotationMatrix::MakeFromXZ(E - S, FVector::UpVector).ToQuat()); Arm[q * 3 + 1]->SetRelativeLocationAndRotation(E * 100, FRotationMatrix::MakeFromXZ(W - E, FVector::UpVector).ToQuat()); Arm[q * 3 + 2]->SetRelativeLocationAndRotation(Inside.WheelP * 100, Q);
	}
}
void ADriftCar::Visuals(float Dt)
{
	SetActorLocationAndRotation(UU(Sim.pos), QQ(Sim.rot)); const double Ex = Look.Kit == 2 ? .055 : (Look.Kit == 1 ? .018 : 0);
	for (int32 i = 0; i < 4; ++i) { const auto& W = Sim.w[i]; const double S = i & 1 ? 1 : -1; const bool F = i < 2; const double Cb = FMath::DegreesToRadians(F ? Sim.tune.camberF : Sim.tune.camberR) * S + (F ? FMath::Sin(FMath::DegreesToRadians(Sim.tune.caster)) * FMath::Sin(W.steer) : 0); const FQuat Q0 = FQuat(FVector::UpVector, W.steer) * FQuat(FVector::ForwardVector, -Cb), Q = Q0 * FQuat(FVector::RightVector, W.angle) * (S > 0 ? FQuat::Identity : FQuat(FVector::UpVector, PI)); const FVector At = FVector(W.mount.x, W.mount.y + S * Ex, W.mount.z + W.s) * 100; Wheels[i]->SetRelativeLocationAndRotation(At, Q); Tyres[i]->SetRelativeLocationAndRotation(At, Q0 * (S > 0 ? FQuat::Identity : FQuat(FVector::UpVector, PI)));
		{ // The engine smears whatever turns, right past the edge of the tyre. So nothing round turns, and the spokes give way to their own blur
			const float To = float(drift::Smooth(3.5, 9, FMath::Abs(W.omega) * W.radius)), Was = RimFade[i]; float& Fd = RimFade[i]; Fd = Fd < 0 ? To : FMath::FInterpConstantTo(Fd, To, Dt, 7.f); if (Fd != Was && BlurM[i]) { BlurM[i]->SetScalarParameterValue(TEXT("Fade"), Fd); Tyres[i]->SetMeshSectionVisible(1, Fd > .004f); Wheels[i]->SetVisibility(Fd < .996f); }
		}
		 Caliper[i]->SetRelativeLocationAndRotation(At, Q0); Caliper[i]->SetRelativeScale3D(FVector(1, S, 1)); }
}
void ADriftCar::UpdateCamera(float Dt)
{
	if ((Cam == ECam::Cockpit) != bCabin) { ShowCabin(Cam == ECam::Cockpit); bSnap = true; }
	Drive(Dt);
	const FVector P = UU(Sim.pos), V = UU(Sim.vel), Fw = QQ(Sim.rot).GetAxisX(), Up(0, 0, 1); const double Sp = Sim.Speed(), Be = Sim.DriftAngle(); FVector Lk, Ps; double Fov = 82, Roll = 0; Shake = FMath::Max(0.f, Shake - Dt * 2.6f); const bool Cut = bSnap;
	if (Cam == ECam::Orbit) { const FRotator R(OrbitPitch, OrbitYaw, 0); Lk = P + FVector(0, 0, 8); Ps = Lk + R.Vector() * OrbitDist; Ps.Z = FMath::Max(Ps.Z, P.Z - 20); Lk += FVector::CrossProduct(Up, (Lk - Ps).GetSafeNormal()) * OrbitSide; Fov = 48; if (!bSnap) { Ps = FMath::VInterpTo(CamP, Ps, Dt, 7); Lk = FMath::VInterpTo(CamL, Lk, Dt, 7); } CamP = Ps; }
	else if (Cam == ECam::Cockpit)
	{
		// The head leans against the forces and glances the way the car is travelling
		const FVector G(FMath::Clamp(-Sim.accelBody.x * .0035, -.045, .045), FMath::Clamp(-Sim.accelBody.y * .0040, -.045, .045), 0); HeadG = bSnap ? G : FMath::VInterpTo(HeadG, G, Dt, 5); Ps = Body->GetComponentTransform().TransformPosition((Inside.Eye + HeadG) * 100); const double Gl = Sp > 4 ? FMath::Clamp(-FMath::RadiansToDegrees(Be) * .35, -18., 18.) : 0; HeadYaw += (Gl - HeadYaw) * (bSnap ? 1. : FMath::Min(1., Dt * 5.));
		const double Yw = HeadYaw + (bLookBack ? 180 : 0) + FMath::Clamp(MouseLook.X + LookStick.X * 110, -140., 140.), Pt = -4.5 + FMath::Clamp(MouseLook.Y + LookStick.Y * 30, -45., 40.); const FQuat Q = GetActorQuat() * FRotator(Pt, Yw, 0).Quaternion(); Lk = Ps + Q.GetAxisX() * 1000; Roll = Q.Rotator().Roll; Fov = 80 + FMath::Clamp(Sp * .12, 0., 9.);
	}
	else if (Cam == ECam::Hood) { Ps = Body->GetComponentTransform().TransformPosition(FVector(Kits.NoseX * 45, 0, Kits.RoofZ * 100 - 18)); Lk = Ps + (Fw * 1000 + GetActorRightVector() * FMath::Sin(-Be) * 340 * -1 * -1).GetSafeNormal() * 1000 - Up * 60; Fov = 92 + FMath::Min(16., Sp * .25); Roll = GetActorRotation().Roll; const double Hy = MouseLook.X + LookStick.X * 110 + (bLookBack ? 180 : 0); if (FMath::Abs(Hy) > .1 || FMath::Abs(MouseLook.Y) > .1) { FRotator Hr = (Lk - Ps).Rotation(); Hr.Yaw += Hy; Hr.Pitch = FMath::Clamp(Hr.Pitch + MouseLook.Y, -40., 60.); Lk = Ps + Hr.Vector() * 1000; if (FMath::Abs(Hy) > 60) { Ps.Z += 45; Lk.Z += 45; } } }
	else if (Cam == ECam::Director)
	{
		ShotT -= Dt; if (ShotT <= 0 || (Shot == 0 && FVector::Dist(ShotP, P) > 6500) || (Shot == 0 && FVector::DotProduct(P - ShotP, V) > 0 && FVector::Dist(ShotP, P) > 3000)) { const int32 Seq[6] = { 0, 3, 1, 4, 0, 2 }; static int32 K = 0; Shot = Seq[++K % 6]; ShotT = Shot == 0 ? 6 : FMath::FRandRange(3.2f, 5.0f); ShotSide = FMath::FRand() < .5f ? -1 : 1; bSnap = true; if (Shot == 0) { const int32 H = World->Course.Nearest(Sim.pos, CourseHint, 24); const auto N = World->Course.At(World->Course.n[H].s + 26 + Sp * 1.5); const double Sd = N.k > .004 ? -1 : (N.k < -.004 ? 1 : ShotSide); ShotP = UU(N.p + N.right * (World->Place == EPlace::Highway ? 9.9 : Sd * (N.half - .9))) + FVector(0, 0, FMath::FRandRange(45.f, 170.f)); } }
		const FVector Sd = FVector::CrossProduct(Up, Fw).GetSafeNormal() * ShotSide; const double T = Time;
		switch (Shot) { case 0: { Ps = ShotP; Lk = P + V * .05; const double D = FVector::Dist(Ps, Lk); Fov = FMath::Clamp(FMath::RadiansToDegrees(2 * FMath::Atan(430 / D)), 14., 78.); break; } case 1: Ps = P - Fw * 560 + Sd * 330 + Up * 70; Lk = P + Fw * 60; Fov = 58; break; case 2: { const double a = T * .35 * ShotSide; Ps = P + FVector(FMath::Cos(a), FMath::Sin(a), 0) * 820 + Up * 470; Lk = P + V * .12; Fov = 62; break; } case 3: Ps = P + V.GetSafeNormal2D() * 640 + Sd * 210 + Up * 45; Lk = P; Fov = 58; break; default: Ps = P + Sd * 600 + V.GetSafeNormal2D() * 330 + Up * 45; Lk = P + Up * 5; Fov = 56; break; }
		if (Shot != 0) { if (!bSnap) Ps = P + FMath::VInterpTo(CamP - CamV, Ps - P, Dt, 5.5f); CamV = P; } CamP = Ps;
	}
	else
	{
		// The camera follows where the car is going, not where it points, so angle reads on screen
		const bool Lw = Cam == ECam::Low; const FVector Vd = Sp > 2.5 && FVector::DotProduct(V, Fw) > -300 ? V.GetSafeNormal2D() : Fw.GetSafeNormal2D(); const FVector Dir = FMath::Lerp(Fw.GetSafeNormal2D(), Vd, FMath::Clamp((Sp - 2.5) / 7, 0., 1.) * (Lw ? .80 : .62)).GetSafeNormal(); const double Ty = Dir.Rotation().Yaw; if (bSnap) CamYaw = Ty; CamYaw += FMath::FindDeltaAngleDegrees(CamYaw, Ty) * (1 - FMath::Exp(-Dt * (Lw ? 4.6 : 6.2)));
		const double Yw = CamYaw + MouseLook.X + LookStick.X * 130 + (bLookBack ? 180 : 0); const FVector D = FRotator(0, Yw, 0).Vector(), S = FVector::CrossProduct(Up, D); const double Dst0 = (Lw ? 455 : 590) + FMath::Min(Sp, 60.) * (Lw ? 2.2 : 3.2), El = FMath::DegreesToRadians(FMath::Clamp(-MouseLook.Y, -14., 62.)), Ht = (Lw ? 72 : 178) + LookStick.Y * 120 + Dst0 * FMath::Sin(El), Dst = Dst0 * FMath::Cos(El), Sh = FMath::Clamp(Be, -.9, .9) * (Lw ? 95 : 60); const double Sl = FMath::Clamp(V.Z / FMath::Max(300., V.Size2D()), -.25, .25) * (bLookBack ? -1 : 1);
		Ps = P - D * Dst + Up * (Ht - Sl * Dst * .8) + S * Sh; Lk = P + D * 230 + Up * ((Lw ? 30 : 22) + Sl * 200) - S * Sh * .5; if (!bSnap) { const FVector Rel = FMath::VInterpTo(CamP - CamV, Ps - P, Dt, 13); Ps = P + Rel; } CamV = P;
		FHitResult H; if (World->WallRay(P + Up * 60, Ps, H)) Ps = H.ImpactPoint + (P - Ps).GetSafeNormal() * 25; CamP = Ps; Fov = (Lw ? 84 : 76) + FMath::Clamp(Sp * .42, 0., 20.) + FMath::Abs(Be) * 7; Roll = FMath::Clamp(Be * (Lw ? 7.5 : 4.0), -6., 6.) * FMath::Clamp(Sp / 15, 0., 1.);
	}
	FHitResult G; if (Cam != ECam::Hood && Cam != ECam::Cockpit && GetWorld()->LineTraceSingleByChannel(G, FVector(Ps.X, Ps.Y, FMath::Max(Ps.Z, P.Z) + 150), Ps - FVector(0, 0, 40), ECC_Visibility)) Ps.Z = FMath::Max(Ps.Z, G.ImpactPoint.Z + 32);
	if (Cut || bSnap) { CamFov = Fov; CamRoll = Roll; CamL = Lk; } CamFov += (Fov - CamFov) * FMath::Min(1.f, Dt * 5); CamRoll += (Roll - CamRoll) * FMath::Min(1.f, Dt * 4); CamL = Lk; bSnap = false; FRotator R = (Lk - Ps).Rotation(); const double Rb = Shake + (Cam == ECam::Orbit ? 0 : FMath::Clamp((Sp - 35) / 90, 0., .12));
	R.Pitch += Rb * .9 * FMath::PerlinNoise1D(Time * 13); R.Yaw += Rb * .9 * FMath::PerlinNoise1D(Time * 11 + 40); R.Roll = (Cam == ECam::Cockpit ? Roll : CamRoll) + Rb * 1.2 * FMath::PerlinNoise1D(Time * 9 + 90); Camera->SetWorldLocationAndRotation(Ps, R); Camera->SetFieldOfView(float(CamFov));
}
void ADriftCar::Advance(float Dt)
{
	// At expressway speed a car covers more than a metre a frame, so move and collide in shorter steps
	Score.highway = World->Place == EPlace::Highway; const int32 Ns = FMath::Clamp(FMath::CeilToInt32(Sim.Speed() * Dt / .6), 1, 8); const float Ds = Dt / Ns;
	for (int32 k = 0; k < Ns; ++k) { Sim.Step(Ds, In, [this](const drift::V3& A, const drift::V3& B, double L) { return World->QueryGround(A, B, L); }); In.shiftUp = In.shiftDown = false; CourseHint = World->Course.Nearest(Sim.pos, CourseHint, 30); if (Score.highway) World->StepTraffic(Ds, AsPlayer()); Collide(Ds); }
}
// -dhit: throws the car at a sample of everything solid on the map, from random directions, and checks that nothing lets it through
void ADriftCar::HitTest()
{
	FRandomStream R(7); const size_t N = World->Solids.Count(); int32 Runs = 0, Touched = 0, Through = 0, Past = 0; double Deep = 0; const double Hx = (Kits.NoseX - Kits.TailX) / 2 - .05, Hy = Kits.HalfW - .05;
	auto Deepest = [&] { const FVector X = QQ(Sim.rot).GetAxisX(); double D = 0; World->Solids.Touch(drift::Obb(Sim.pos.x + X.X * (Kits.NoseX + Kits.TailX) / 2, Sim.pos.y + X.Y * (Kits.NoseX + Kits.TailX) / 2, FMath::Atan2(X.Y, X.X), Hx, Hy), Sim.pos.z - .1, Sim.pos.z + .5, [&](const drift::Contact& c) { D = FMath::Max(D, c.depth); }); return D; };
	for (int32 i = 0; i < 300 && N; ++i)
	{
		double z; const drift::Obb B = World->Solids.Shape(size_t(R.FRand() * .9999 * N), z); const double a = R.FRand() * 2 * PI, Rr = FMath::Sqrt(B.hx * B.hx + B.hy * B.hy), Ds = Rr + 5; const FVector From((B.x - FMath::Cos(a) * Ds) * 100, (B.y - FMath::Sin(a) * Ds) * 100, z * 100 + 150); FHitResult H; if (!GetWorld()->LineTraceSingleByChannel(H, From + FVector(0, 0, 400), From - FVector(0, 0, 900), ECC_Visibility)) continue;
		Sim.Reset(MM(H.ImpactPoint), a); if (Deepest() > 0) continue; const double V = R.FRandRange(12, 45); Sim.vel = drift::V3(FMath::Cos(a) * V, FMath::Sin(a) * V, 0); const int32 H0 = NumHits; double Dp = 0, Far = -1e9, Best = 1e9, BestZ = 0; CourseHint = World->Course.Nearest(Sim.pos, -1, 0); bool Any = false;
		for (int32 k = 0; k < 45; ++k) { const drift::V3 v0 = Sim.vel; Advance(1 / 60.f); Dp = FMath::Max(Dp, Deepest()); Any |= (Sim.vel - v0).Len() > 2; const double Dc = FMath::Square(Sim.pos.x - B.x) + FMath::Square(Sim.pos.y - B.y); if (Dc < Best) { Best = Dc; BestZ = Sim.pos.z; } Far = FMath::Max(Far, (Sim.pos.x - B.x) * FMath::Cos(a) + (Sim.pos.y - B.y) * FMath::Sin(a)); } ++Runs; const bool Hit = NumHits > H0 || Any; Touched += Hit; if (!Hit && Far > Rr) { if (BestZ > z - .3 && BestZ < z + 5 && Best < FMath::Square(Kits.HalfW + FMath::Max(B.hx, B.hy))) { ++Through; UE_LOG(LogTemp, Display, TEXT("DRIFTR through: solid %.1f %.1f half %.2f %.2f z %.1f, closest %.2f m at z %.1f, speed %.0f heading %.2f"), B.x, B.y, B.hx, B.hy, z, FMath::Sqrt(Best), BestZ, V, a); } else ++Past; } Deep = FMath::Max(Deep, Dp);
	}
	UE_LOG(LogTemp, Display, TEXT("DRIFTR hit test place %d: %d solids, %d runs, %d stopped or deflected, %d went through, %d flew past above or below, deepest overlap %.2f m"), int32(World->Place), int32(N), Runs, Touched, Through, Past, Deep);
	if (World->Place == EPlace::Highway)
	{
		int32 Out = 0; double Lo = 99, Hi = -99; for (int32 i = 0; i < 80; ++i) { const auto& n = World->Course.n[R.RandHelper(int32(World->Course.n.size()))]; const double Sd = i & 1 ? 1 : -1, a = FMath::Atan2(n.dir.y, n.dir.x) + Sd * R.FRandRange(.08, .6), V = R.FRandRange(40, 85); Place(UU(n.p + n.right * (Sd * 4)), a); Sim.vel = drift::V3(FMath::Cos(a) * V, FMath::Sin(a) * V, 0); for (int32 k = 0; k < 90; ++k) { Advance(1 / 60.f); const double L = AsPlayer().lat; Lo = FMath::Min(Lo, L); Hi = FMath::Max(Hi, L); } if (AsPlayer().lat < drift::Highway::Left || AsPlayer().lat > drift::Highway::Right) ++Out; }
		UE_LOG(LogTemp, Display, TEXT("DRIFTR hit test barriers: 80 runs at 144-306 km/h, %d left the road, centre of the car stayed between %.1f and %.1f m (barriers at -8.2 and 10.8)"), Out, Lo, Hi);
		int32 Tn = 0, Th = 0, Sunk = 0; double Mv = 0; for (int32 i = 0; i < 60; ++i) { World->StartTraffic(AsPlayer()); const auto& Cs = World->Traffic.cars; int32 q = -1; for (int32 t = 0; t < 40 && q < 0; ++t) { const int32 c = R.RandHelper(int32(Cs.size())); if (Cs[c].on && Cs[c].dir > 0) q = c; } if (q < 0) continue; const auto n = World->Course.At(Cs[q].s - World->Traffic.types[Cs[q].type].hx - 7); const double a = FMath::Atan2(n.dir.y, n.dir.x), V = Cs[q].v + R.FRandRange(6, 50); Sim.Reset(n.p + n.right * (Cs[q].lat + R.FRandRange(-1.2, 1.2)), a); Sim.vel = drift::V3(FMath::Cos(a) * V, FMath::Sin(a) * V, 0); CourseHint = -1; const int32 H0 = NumHits; double Dp = 0; for (int32 k = 0; k < 60; ++k) { Advance(1 / 60.f); const FVector X = QQ(Sim.rot).GetAxisX(); drift::Contact c; for (size_t j = 0; j < Cs.size(); ++j) if (World->Traffic.Hit(j, drift::Obb(Sim.pos.x + X.X * (Kits.NoseX + Kits.TailX) / 2, Sim.pos.y + X.Y * (Kits.NoseX + Kits.TailX) / 2, FMath::Atan2(X.Y, X.X), Hx, Hy), Sim.pos.z, c)) Dp = FMath::Max(Dp, c.depth); Mv = FMath::Max(Mv, FMath::Abs(Sim.pos.z - World->Course.n[CourseHint].p.z)); } ++Tn; Th += NumHits > H0; Sunk += Dp > .5; }
		UE_LOG(LogTemp, Display, TEXT("DRIFTR hit test traffic: %d rear-end runs, %d hit, %d sank more than half a metre in, highest jump %.1f m"), Tn, Th, Sunk, Mv);
	}
	World->Traffic.nearMiss.clear(); Score.Reset(); Place(World->Start, World->StartYaw);
}
void ADriftCar::SetQuality(int32 Q)
{
	MirrorRate = Q == 0 ? 30 : (Q == 1 ? 60 : 100); Head->SetCastShadows(Q == 2 || (Q == 1 && World && World->Place != EPlace::Highway)); // the long expressway beam makes these the dearest shadows in the game
}
void ADriftCar::Mirrors(float Dt)
{
	if (!bCabin || bLookBack) return; const double Y = MouseLook.X + LookStick.X * 110; const int32 Seq[4] = { 0, 1, 0, Y > 12 ? 2 : 1 }; // the far mirror only matters when the driver looks that way
	if (++MirrorTick < 4) { if (MirrorTick < 3) Rear[MirrorTick]->CaptureSceneDeferred(); return; } MirrorWait -= Dt; if (MirrorWait > 0) { --MirrorTick; return; } MirrorWait = FMath::Max(0.f, MirrorWait + 1 / MirrorRate); Rear[Seq[MirrorTick & 3]]->CaptureSceneDeferred();
}
void ADriftCar::Tick(float Dt)
{
	Super::Tick(Dt); if (!World || Sim.spec.id.empty()) return; if (Peer >= 0) { FollowPeer(FMath::Min(Dt, .1f)); return; } Dt = FMath::Min(Dt, .05f); Time += Dt;
	if (!bFrozen)
	{
		if (bAI) { static const bool bGrip = FParse::Param(FCommandLine::Get(), TEXT("dgrip")); const bool Hw = World->Place == EPlace::Highway, bKeys = bGrip || Hw; AI.grip = bKeys; if (bGrip) AI.aggression = .8; if (Hw) { AI.aggression = 1; World->Traffic.Pilot(AsPlayer(), 58, AI.offset, AI.vmax); } In = AI.Drive(Sim, World->Course, Dt); if (bKeys) { Sim.assists.feather = 1; GripKeys.Update(Dt, In.steer, In.throttle, In.brake, Sim); In.steer = GripKeys.steer; In.throttle = GripKeys.throttle; In.brake = GripKeys.brake; } if (bGrip || (Hw && FParse::Param(FCommandLine::Get(), TEXT("dai")))) { static float Tt = 0; static double Ms = 0, Mw = 9; Ms = FMath::Max(Ms, FMath::Abs(drift::Deg(Sim.RearSlip()))); Mw = FMath::Min(Mw, WallDist); if ((Tt += Dt) > 5) { Tt = 0; UE_LOG(LogTemp, Display, TEXT("DRIFTR grip s=%.0f/%.0f kmh=%.0f worst slip=%.1f closest wall=%.1f resets=%d hits=%d"), CourseHint >= 0 ? World->Course.n[CourseHint].s : 0, World->Course.length, Sim.Speed() * 3.6, Ms, Mw, NumResets, NumHits); } }  if (Sim.Speed() < 1.2) StuckT += Dt; else StuckT = 0; const bool End = !World->Course.loop && World->Course.n[AI.hint].s > World->Course.length - 25; if (End) Place(World->Start, World->StartYaw); else if (StuckT > 3.5) ResetToCourse(); }
		Advance(Dt);
		if (Score.highway) { for (double g : World->Traffic.nearMiss) if (Sim.Speed() > 25) { Score.Near(g); Shake = FMath::Max(Shake, .22f); } World->Traffic.nearMiss.clear(); } Score.Update(Dt, Sim, WallDist);
		if (Sim.pos.z < World->Course.n[CourseHint].p.z - 12 || Sim.pos.z < -20) ResetToCourse();
		for (FClipZone& Z : World->Clips) if (Z.Cool <= 0 && Score.active && FVector::DistSquared(Z.P, UU(Sim.w[2].contact)) < FMath::Square(Z.R + 60)) { Z.Cool = 6; Z.Flash = 1; Score.Clip(); } const FVector V = UU(Sim.vel); World->HitCones(UU(Sim.pos) + GetActorForwardVector() * 130, V, 125); World->HitCones(UU(Sim.pos) - GetActorForwardVector() * 130, V, 125);
	}
	else if (Cam == ECam::Orbit && World->Place == EPlace::Highway) { drift::Player Pl = AsPlayer(); World->StepTraffic(Dt, Pl); World->Traffic.nearMiss.clear(); }
	if (World->Net) { drift::net::CarState O; Report(O); World->Net->SetCar(O); }
	Visuals(Dt); Effects(Dt); UpdateCamera(Dt); Mirrors(Dt);
	if (World->PPInk) { World->PPInk->SetScalarParameterValue(TEXT("Lines"), Cam == ECam::Orbit ? 0 : Lines * .85f); World->PPInk->SetScalarParameterValue(TEXT("Impact"), Impact > .35f ? 1.f : 0.f); World->PPInk->SetVectorParameterValue(TEXT("Focus"), FLinearColor(0, .15f, 0)); }
}
