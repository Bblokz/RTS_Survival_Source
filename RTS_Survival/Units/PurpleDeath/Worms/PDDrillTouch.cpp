// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDDrillTouch.h"

namespace PDDrillTouchStatics
{
	// A little more than one turn of the drilling body.
	constexpr float TurnSeconds = 1.2f;
}

float FPDDrillTouch::GetGapToSoldier(const FVector& Neck, const FVector& Mouth, const FVector& Middle, const float HalfHeightCm,
                                     const float RadiusCm)
{
	const FVector Up = FVector::UpVector * FMath::Max(HalfHeightCm - RadiusCm, 0.f);
	FVector OnHead = Neck;
	FVector OnSoldier = Middle;
	FMath::SegmentDistToSegmentSafe(Neck, Mouth, Middle - Up, Middle + Up, OnHead, OnSoldier);
	return FMath::Max(FVector::Dist(OnHead, OnSoldier) - RadiusCm, 0.0);
}

void FPDDrillTouch::Restart()
{
	bM_Touches = false;
	M_SecondsAway = 0.f;
}

void FPDDrillTouch::Update(const float GapCm, const float Seconds)
{
	if (GapCm <= TouchCm)
	{
		bM_Touches = true;
		M_SecondsAway = 0.f;
		return;
	}
	M_SecondsAway += Seconds;
	bM_Touches = bM_Touches && GapCm <= FarthestCm && M_SecondsAway <= PDDrillTouchStatics::TurnSeconds;
}
