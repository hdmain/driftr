// Small geometry toolkit. Everything visible in DRIFTR is modelled in code with this.
#pragma once
#include "CoreMinimal.h"
class UStaticMesh; class UProceduralMeshComponent; class UMaterialInterface; class UMaterialInstanceDynamic;

struct FKit
{
	TArray<FVector> V, N; TArray<int32> I; TArray<FVector2D> UV, UV1; TArray<FLinearColor> C;
	FLinearColor Col = FLinearColor(1, 1, 1, 0); // alpha is the emissive mask in M_Surface

	bool Empty() const { return I.Num() == 0; }
	void Tri(const FVector& A, const FVector& B, const FVector& D, const FVector& Out, FVector2D Ua = FVector2D(0, 0), FVector2D Ub = FVector2D(1, 0), FVector2D Uc = FVector2D(1, 1));
	void Quad(const FVector& A, const FVector& B, const FVector& D, const FVector& E, const FVector& Out, FVector2D U0 = FVector2D(0, 0), FVector2D U1 = FVector2D(1, 1)); // UV runs A(u0,v0) B(u1,v0) D(u1,v1) E(u0,v1)
	void Box(const FVector& Center, const FVector& Half, const FQuat& R = FQuat::Identity);
	void Cyl(const FVector& A, const FVector& B, double Ra, double Rb, int32 Sides, bool bCaps = true);
	void Lathe(const TArray<FVector2D>& Profile, int32 Sides);            // profile is (radius, y), spun round Y
	void Blob(const FVector& Center, const FVector& Radii, int32 Rings, double Bump, int32 Seed);
	void Beam(const FVector& A, const FVector& B, double W, double H);    // box between two points
	void Append(const FKit& O, const FTransform& T = FTransform::Identity, const FLinearColor* Recolor = nullptr);
	void Deform(TFunctionRef<FVector(const FVector&)> Fn);
	void Smooth(double AngleDeg);
	void Scale(double S) { for (FVector& P : V) P *= S; }

	void ToSection(UProceduralMeshComponent* C, int32 Section, UMaterialInterface* M, bool bCollide = false) const;
	static UStaticMesh* ToMesh(UObject* Outer, const TArray<TPair<const FKit*, UMaterialInterface*>>& Parts);
	/** Several levels of detail, the finest first. Every level has one kit per material; empty ones keep their slot. Size is how much of the screen the model fills when a level takes over. */
	static UStaticMesh* ToMeshLods(UObject* Outer, const TArray<UMaterialInterface*>& Mats, const TArray<TArray<const FKit*>>& Lods, const TArray<float>& Size);
};
UMaterialInterface* DriftMat(const TCHAR* Name);
UMaterialInstanceDynamic* DriftMID(UObject* Outer, const TCHAR* Name);
