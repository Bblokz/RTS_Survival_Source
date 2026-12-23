// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ForgeMeltCurve.h"

#include "RTS_Survival/Buildings/ShieldRail/ShieldRailPaths.h"

bool ForgeMeltCurve::MakeSmooth(
	const TArray<FVector2D>& Points, const TOptional<double>& StartYaw, FForgeMeltCurve& OutCurve,
	TArray<FVector2D>& OutTightParts)
{
	OutTightParts.Reset();
	FShieldRailSmoothing Smoothing;
	Smoothing.StartYaw = StartYaw;
	Smoothing.PreferredRadius = 1600.0;
	TArray<FShieldRailFailure> Failures;
	const bool bHasCurve = ShieldRailPaths::MakeSmoothCurve(Points, Smoothing, OutCurve, Failures);
	for (const FShieldRailFailure& Failure : Failures)
	{
		if (Failure.Reason == EShieldRailRefusal::TooTight)
		{
			OutTightParts.Add(FVector2D(Failure.StartDistance, Failure.EndDistance));
		}
	}
	return bHasCurve;
}
