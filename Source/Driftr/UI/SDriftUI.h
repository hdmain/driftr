#pragma once
#include "World/DriftWorld.h"
#include "CoreMinimal.h"
#include "Widgets/SLeafWidget.h"
class ADriftPC;
/** The whole interface, painted by hand: slanted ink panels, brush numerals and manga lettering. */
class SDriftUI : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SDriftUI) {} SLATE_ARGUMENT(TWeakObjectPtr<ADriftPC>, PC) SLATE_END_ARGS()
	void Construct(const FArguments& A) { PC = A._PC; SetVisibility(EVisibility::HitTestInvisible); SetCanTick(false); ForceVolatile(true); }
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(1920, 1080); }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& G, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& St, bool bEn) const override;
	int32 RowAt(const FVector2D& ViewportPx, double& Side) const; int32 MapAt(const FVector2D& ViewportPx) const; bool LinkAt(const FVector2D& ViewportPx) const { return Link.ContainsPoint(FVector2f(ViewportPx * PxScale)); }
private:
	TWeakObjectPtr<ADriftPC> PC; mutable TArray<TPair<int32, FSlateRect>> Hits; mutable TArray<TPair<int32, FSlateRect>> MapHits; mutable FSlateBrush MapBrush[NumPlaces * NumMoods]; mutable FSlateRect Link = FSlateRect(0, 0, 0, 0); mutable float PxScale = 1; mutable double RaceShown = -99; mutable double FpsAt = 0; mutable uint64 FpsFrom = 0; mutable int32 FpsShown = 0;
};
