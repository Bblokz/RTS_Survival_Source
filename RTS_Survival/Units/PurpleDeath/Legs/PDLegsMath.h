// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

/** Small helpers that the files of the legs share. */
namespace PDLegsMath
{
	inline FVector GetFlat(const FVector& Vector)
	{
		return FVector(Vector.X, Vector.Y, 0.0);
	}

	/** @return How far the value is on its way from low to high, from 0 to 1. */
	inline double Get01(const double Low, const double High, const double Value)
	{
		return FMath::Clamp((Value - Low) / (High - Low), 0.0, 1.0);
	}
}
