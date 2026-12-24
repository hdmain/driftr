#include "Core/MeshKit.h"
#include "ProceduralMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "StaticMeshAttributes.h"
#include "StaticMeshResources.h"
#include "Hash/CityHash.h"
#include "Async/ParallelFor.h"
#include "MeshDescription.h"
#include "Materials/MaterialInstanceDynamic.h"

UMaterialInterface* DriftMat(const TCHAR* Name)
{
	return LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/Gen/%s.%s"), Name, Name));
}
UMaterialInstanceDynamic* DriftMID(UObject* Outer, const TCHAR* Name) { return UMaterialInstanceDynamic::Create(DriftMat(Name), Outer); }

void FKit::Tri(const FVector& A, const FVector& B, const FVector& D, const FVector& Out, FVector2D Ua, FVector2D Ub, FVector2D Uc)
{
	FVector Nn = FVector::CrossProduct(D - A, B - A); if (!Nn.Normalize(1e-12)) return;
	const bool Flip = FVector::DotProduct(Nn, Out) < 0; if (Flip) Nn = -Nn;
	const int32 S = V.Num(); V.Append({ A, B, D }); UV.Append({ Ua, Ub, Uc });
	for (int32 K = 0; K < 3; ++K) { N.Add(Nn); C.Add(Col); UV1.Add(FVector2D::ZeroVector); }
	if (Flip) I.Append({ S, S + 2, S + 1 }); else I.Append({ S, S + 1, S + 2 });
}
void FKit::Quad(const FVector& A, const FVector& B, const FVector& D, const FVector& E, const FVector& Out, FVector2D U0, FVector2D U1)
{
	Tri(A, B, D, Out, U0, FVector2D(U1.X, U0.Y), U1); Tri(A, D, E, Out, U0, U1, FVector2D(U0.X, U1.Y));
}
void FKit::Box(const FVector& O, const FVector& H, const FQuat& R)
{
	FVector P[8]; for (int32 K = 0; K < 8; ++K) P[K] = O + R.RotateVector(FVector(K & 1 ? H.X : -H.X, K & 2 ? H.Y : -H.Y, K & 4 ? H.Z : -H.Z));
	const FVector X = R.GetAxisX(), Y = R.GetAxisY(), Z = R.GetAxisZ();
	const double x = H.X * 2, y = H.Y * 2, z = H.Z * 2;
	Quad(P[1], P[3], P[7], P[5], X, { 0,0 }, { y,z }); Quad(P[2], P[0], P[4], P[6], -X, { 0,0 }, { y,z });
	Quad(P[3], P[2], P[6], P[7], Y, { 0,0 }, { x,z }); Quad(P[0], P[1], P[5], P[4], -Y, { 0,0 }, { x,z });
	Quad(P[4], P[5], P[7], P[6], Z, { 0,0 }, { x,y }); Quad(P[0], P[1], P[3], P[2], -Z, { 0,0 }, { x,y });
}
void FKit::Cyl(const FVector& A, const FVector& B, double Ra, double Rb, int32 S, bool bCaps)
{
	const FVector D = (B - A).GetSafeNormal(); FVector U, W; D.FindBestAxisVectors(U, W);
	for (int32 K = 0; K < S; ++K)
	{
		const double a = 2 * PI * K / S, b = 2 * PI * (K + 1) / S; const FVector e = U * cos(a) + W * sin(a), f = U * cos(b) + W * sin(b);
		if (Rb > 1e-6) Quad(A + e * Ra, A + f * Ra, B + f * Rb, B + e * Rb, e + f); else Tri(A + e * Ra, A + f * Ra, B, e + f + D * 0.1);
		if (bCaps) { if (Ra > 1e-6) Tri(A, A + e * Ra, A + f * Ra, -D); if (Rb > 1e-6) Tri(B, B + e * Rb, B + f * Rb, D); }
	}
}
void FKit::Lathe(const TArray<FVector2D>& P, int32 S)
{
	for (int32 K = 0; K < S; ++K)
	{
		const double a = 2 * PI * K / S, b = 2 * PI * (K + 1) / S; auto At = [](const FVector2D& Q, double t) { return FVector(Q.X * cos(t), Q.Y, Q.X * sin(t)); };
		for (int32 J = 0; J + 1 < P.Num(); ++J)
		{
			const FVector2D E = P[J + 1] - P[J]; const double m = (a + b) / 2; const FVector Out(-E.Y * cos(m) * -1, -E.X, E.Y * sin(m)); // left of travel, so profiles run -y to +y for an outward face
			Quad(At(P[J], a), At(P[J], b), At(P[J + 1], b), At(P[J + 1], a), Out);
		}
	}
}
void FKit::Blob(const FVector& O, const FVector& R, int32 Rings, double Bump, int32 Seed)
{
	const int32 S = Rings * 2; auto P = [&](int32 i, int32 j)
	{
		j %= S; const double t = PI * i / Rings, p = 2 * PI * j / S; const FVector d(sin(t) * cos(p), sin(t) * sin(p), cos(t));
		const double b = 1 + Bump * (sin(d.X * 5.1 + Seed) * cos(d.Y * 4.3 + Seed * 1.7) + 0.5 * sin(d.Z * 7.7 + Seed * 0.6)); return O + d * R * b;
	};
	const int32 S0 = V.Num();
	for (int32 i = 0; i < Rings; ++i) for (int32 j = 0; j < S; ++j)
	{
		const FVector a = P(i, j), b = P(i, j + 1), c = P(i + 1, j + 1), d = P(i + 1, j), out = (a + c) * 0.5 - O;
		if (i > 0) Tri(a, b, c, out); if (i < Rings - 1) Tri(a, c, d, out);
	}
	for (int32 K = S0; K < V.Num(); ++K) N[K] = ((V[K] - O) / R).GetSafeNormal();
}
void FKit::Beam(const FVector& A, const FVector& B, double W, double H)
{
	const FVector D = B - A; Box((A + B) * 0.5, FVector(D.Size() * 0.5, W * 0.5, H * 0.5), FRotationMatrix::MakeFromXZ(D, FMath::Abs(D.GetSafeNormal().Z) > 0.95 ? FVector::ForwardVector : FVector::UpVector).ToQuat());
}
void FKit::Append(const FKit& O, const FTransform& T, const FLinearColor* Rc)
{
	const int32 S = V.Num(); const bool Mirror = T.GetDeterminant() < 0;
	V.Reserve(S + O.V.Num());
	for (const FVector& P : O.V) V.Add(T.TransformPosition(P));
	const FVector Si = T.GetScale3D().Reciprocal(); for (const FVector& Q : O.N) N.Add(T.GetRotation().RotateVector(Q * Si).GetSafeNormal());
	UV.Append(O.UV); UV1.Append(O.UV1); if (Rc) { for (int32 K = 0; K < O.C.Num(); ++K) C.Add(*Rc); } else C.Append(O.C);
	for (int32 K = 0; K < O.I.Num(); K += 3) { I.Add(S + O.I[K]); I.Add(S + O.I[K + (Mirror ? 2 : 1)]); I.Add(S + O.I[K + (Mirror ? 1 : 2)]); }
}
void FKit::Deform(TFunctionRef<FVector(const FVector&)> Fn)
{
	for (FVector& P : V) P = Fn(P);
	for (int32 K = 0; K < I.Num(); K += 3)
	{
		FVector Q = FVector::CrossProduct(V[I[K + 2]] - V[I[K]], V[I[K + 1]] - V[I[K]]).GetSafeNormal(); for (int32 J = 0; J < 3; ++J) N[I[K + J]] = Q;
	}
}
void FKit::Smooth(double Ang)
{
	TMultiMap<FIntVector, int32> M; M.Reserve(V.Num()); double Ext = 1e-3; for (const FVector& P : V) Ext = FMath::Max(Ext, P.GetAbsMax()); const double Q = Ext > 50 ? 5 : 1000;
	auto Key = [Q](const FVector& P) { return FIntVector(FMath::RoundToInt(P.X * Q), FMath::RoundToInt(P.Y * Q), FMath::RoundToInt(P.Z * Q)); };
	for (int32 K = 0; K < V.Num(); ++K) M.Add(Key(V[K]), K);
	const double Cs = cos(FMath::DegreesToRadians(Ang)); TArray<FVector> R; R.SetNum(N.Num()); TArray<int32> L;
	for (int32 K = 0; K < V.Num(); ++K) { L.Reset(); M.MultiFind(Key(V[K]), L); FVector S(0); for (int32 J : L) if (FVector::DotProduct(N[J], N[K]) > Cs) S += N[J]; R[K] = S.GetSafeNormal(1e-9, N[K]); }
	N = MoveTemp(R);
}
void FKit::ToSection(UProceduralMeshComponent* P, int32 S, UMaterialInterface* M, bool bCol) const
{
	if (Empty()) return; P->CreateMeshSection_LinearColor(S, V, I, N, UV, UV1, {}, {}, C, {}, bCol, false); P->SetMaterial(S, M);
}
#ifndef DRIFTR_WEB
UStaticMesh* FKit::ToMeshLods(UObject* Outer, const TArray<UMaterialInterface*>& Mats, const TArray<TArray<const FKit*>>& Lods, const TArray<float>& Size)
{
	UStaticMesh* SM = NewObject<UStaticMesh>(Outer, NAME_None, RF_Transient); TArray<FName> Nm; for (UMaterialInterface* M : Mats) { Nm.Add(*FString::Printf(TEXT("M%d"), Nm.Num())); FStaticMaterial Mt(M, Nm.Last()); Mt.ImportedMaterialSlotName = Nm.Last(); SM->GetStaticMaterials().Add(Mt); }
	TArray<FMeshDescription> Ds; Ds.SetNum(Lods.Num()); TArray<const FMeshDescription*> Dp;
	ParallelFor(Lods.Num(), [&](int32 L)
	{
		FMeshDescription& D = Ds[L]; FStaticMeshAttributes A(D); A.Register(); auto Pos = A.GetVertexPositions(); auto Nor = A.GetVertexInstanceNormals(); auto Tan = A.GetVertexInstanceTangents(); auto Bin = A.GetVertexInstanceBinormalSigns(); auto Uvs = A.GetVertexInstanceUVs(); auto Cols = A.GetVertexInstanceColors(); auto Slot = A.GetPolygonGroupMaterialSlotNames(); Uvs.SetNumChannels(2);
		for (int32 s = 0; s < Lods[L].Num(); ++s)
		{
			const FPolygonGroupID G = D.CreatePolygonGroup(); Slot[G] = Nm[s]; if (!Lods[L][s] || Lods[L][s]->Empty()) continue; const FKit& K = *Lods[L][s]; TMap<uint64, FVertexInstanceID> Seen; TArray<FVertexInstanceID> VI; VI.SetNum(K.V.Num());
			for (int32 J = 0; J < K.V.Num(); ++J)
			{
				// Corners that agree in everything are one corner: a smoothed surface needs only a quarter of them
				const FIntVector4 Qa(FMath::RoundToInt(K.V[J].X * 100), FMath::RoundToInt(K.V[J].Y * 100), FMath::RoundToInt(K.V[J].Z * 100), 0); const FIntVector Qn(FMath::RoundToInt(K.N[J].X * 200), FMath::RoundToInt(K.N[J].Y * 200), FMath::RoundToInt(K.N[J].Z * 200)); const FColor Qc = K.C[J].GetClamped().ToFColor(false); const FLinearColor Cv(Qc); /* the engine writes sRGB, undo that so the material sees the number we meant */ const FVector4f Qu(FVector2f(K.UV[J]), FVector2f(K.UV1[J]));
				uint64 H = CityHash64(reinterpret_cast<const char*>(&Qa), sizeof(Qa)); H = CityHash64WithSeed(reinterpret_cast<const char*>(&Qn), sizeof(Qn), H); H = CityHash64WithSeed(reinterpret_cast<const char*>(&Qc), sizeof(Qc), H); H = CityHash64WithSeed(reinterpret_cast<const char*>(&Qu), sizeof(Qu), H);
				if (const FVertexInstanceID* Old = Seen.Find(H)) { VI[J] = *Old; continue; }
				const FVertexID Vx = D.CreateVertex(); Pos[Vx] = FVector3f(K.V[J]); const FVertexInstanceID W = D.CreateVertexInstance(Vx); VI[J] = W; Seen.Add(H, W); FVector T, B; K.N[J].FindBestAxisVectors(T, B); Nor[W] = FVector3f(K.N[J]); Tan[W] = FVector3f(T); Bin[W] = 1; Uvs.Set(W, 0, FVector2f(K.UV[J])); Uvs.Set(W, 1, FVector2f(K.UV1[J])); Cols[W] = FVector4f(Cv.R, Cv.G, Cv.B, Cv.A);
			}
			for (int32 J = 0; J < K.I.Num(); J += 3) { const auto a = VI[K.I[J]], b = VI[K.I[J + 1]], c = VI[K.I[J + 2]]; if (a != b && b != c && a != c) D.CreateTriangle(G, { a, b, c }); }
		}
	}, EParallelForFlags::Unbalanced);
	const double Ta = FPlatformTime::Seconds();
	for (const FMeshDescription& D : Ds) Dp.Add(&D); UStaticMesh::FBuildMeshDescriptionsParams Pr; Pr.bFastBuild = true; Pr.bMarkPackageDirty = false; Pr.bCommitMeshDescription = false; Pr.bBuildSimpleCollision = false;
	SM->BuildFromMeshDescriptions(Dp, Pr);
	for (int32 L = 0; L < Lods.Num(); ++L) { auto& Se = SM->GetRenderData()->LODResources[L].Sections; int32 q = 0; for (int32 s = 0; s < Lods[L].Num(); ++s) if (Lods[L][s] && !Lods[L][s]->Empty() && q < Se.Num()) Se[q++].MaterialIndex = s; } // empty kits leave no section behind, so say which material each one is
	for (int32 L = 0; L < Size.Num() && L < Lods.Num(); ++L) SM->GetRenderData()->ScreenSize[L].Default = Size[L]; UE_LOG(LogTemp, Verbose, TEXT("DRIFTR lods built in %.3f s"), FPlatformTime::Seconds() - Ta); return SM;
}
UStaticMesh* FKit::ToMesh(UObject* Outer, const TArray<TPair<const FKit*, UMaterialInterface*>>& Parts)
{
	UStaticMesh* SM = NewObject<UStaticMesh>(Outer, NAME_None, RF_Transient); FMeshDescription D; FStaticMeshAttributes A(D); A.Register();
	auto Pos = A.GetVertexPositions(); auto Nor = A.GetVertexInstanceNormals(); auto Tan = A.GetVertexInstanceTangents(); auto Bin = A.GetVertexInstanceBinormalSigns(); auto Uvs = A.GetVertexInstanceUVs(); auto Cols = A.GetVertexInstanceColors(); auto Slot = A.GetPolygonGroupMaterialSlotNames(); Uvs.SetNumChannels(2);
	int32 Idx = 0;
	for (const auto& P : Parts)
	{
		const FKit& K = *P.Key; if (K.Empty()) continue; const FName Nm(*FString::Printf(TEXT("M%d"), Idx++)); FStaticMaterial Mt(P.Value, Nm); Mt.ImportedMaterialSlotName = Nm; SM->GetStaticMaterials().Add(Mt);
		const FPolygonGroupID G = D.CreatePolygonGroup(); Slot[G] = Nm; TArray<FVertexInstanceID> VI; VI.SetNum(K.V.Num());
		for (int32 J = 0; J < K.V.Num(); ++J)
		{
			const FVertexID Vx = D.CreateVertex(); Pos[Vx] = FVector3f(K.V[J]); const FVertexInstanceID W = D.CreateVertexInstance(Vx); VI[J] = W;
			FVector T, B; K.N[J].FindBestAxisVectors(T, B); Nor[W] = FVector3f(K.N[J]); Tan[W] = FVector3f(T); Bin[W] = 1; Uvs.Set(W, 0, FVector2f(K.UV[J])); Uvs.Set(W, 1, FVector2f(K.UV1[J])); Cols[W] = FVector4f(K.C[J].R, K.C[J].G, K.C[J].B, K.C[J].A);
		}
		for (int32 J = 0; J < K.I.Num(); J += 3) D.CreateTriangle(G, { VI[K.I[J]], VI[K.I[J + 1]], VI[K.I[J + 2]] });
	}
	UStaticMesh::FBuildMeshDescriptionsParams Pr; Pr.bFastBuild = true; Pr.bMarkPackageDirty = false; Pr.bCommitMeshDescription = false; Pr.bBuildSimpleCollision = false;
	SM->BuildFromMeshDescriptions({ &D }, Pr); return SM;
}
#else // the browser build keeps the mesh as plain vertex data, see Web/core
UStaticMesh* FKit::ToMeshLods(UObject* Outer, const TArray<UMaterialInterface*>& Mats, const TArray<TArray<const FKit*>>& Lods, const TArray<float>& Size)
{
	UStaticMesh* SM = NewObject<UStaticMesh>(Outer); SM->Mats = Mats; SM->Lods.SetNum(Lods.Num()); FVector Lo(1e30), Hi(-1e30);
	for (int32 L = 0; L < Lods.Num(); ++L) { SM->Lods[L].Size = L < Size.Num() ? Size[L] : 0; for (int32 s = 0; s < Lods[L].Num(); ++s) { const FKit* K = Lods[L][s]; if (!K || K->Empty()) continue; UStaticMesh::FPart P; P.Mat = s; ShimUpload(P.S, K->V, K->I, K->N, K->UV, K->UV1, K->C, false, true, false); for (int32 a = 0; a < 3; ++a) { Lo[a] = FMath::Min(Lo[a], P.S.lo[a]); Hi[a] = FMath::Max(Hi[a], P.S.hi[a]); } SM->Lods[L].P.Add(P); } }
	SM->C = (Lo + Hi) / 2; SM->R = ((Hi - Lo) / 2).Size(); return SM;
}
UStaticMesh* FKit::ToMesh(UObject* Outer, const TArray<TPair<const FKit*, UMaterialInterface*>>& Parts)
{
	UStaticMesh* SM = NewObject<UStaticMesh>(Outer); SM->Lods.SetNum(1); FVector Lo(1e30), Hi(-1e30); // the engine writes these colours as sRGB and the materials were tuned to that
	for (const auto& Q : Parts) { const FKit* K = Q.Key; if (K->Empty()) continue; UStaticMesh::FPart P; P.Mat = SM->Mats.Num(); SM->Mats.Add(Q.Value); ShimUpload(P.S, K->V, K->I, K->N, K->UV, K->UV1, K->C, true, true, false); for (int32 a = 0; a < 3; ++a) { Lo[a] = FMath::Min(Lo[a], P.S.lo[a]); Hi[a] = FMath::Max(Hi[a], P.S.hi[a]); } SM->Lods[0].P.Add(P); }
	SM->C = (Lo + Hi) / 2; SM->R = ((Hi - Lo) / 2).Size(); return SM;
}
#endif
