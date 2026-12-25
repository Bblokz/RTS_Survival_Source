// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderCopyPlace.h"

FVector2D WorldBuilderCopyPlace::KeepOnMap(const FBox2D& Covered, const FVector2D& Offset, const double HalfCm)
{
	const FVector2D Least = FVector2D(-HalfCm) - Covered.Min;
	const FVector2D Most = FVector2D(HalfCm) - Covered.Max;
	// What is wider than the map cannot be kept on it.
	return FVector2D(Least.X <= Most.X ? FMath::Clamp(Offset.X, Least.X, Most.X) : Offset.X,
	                 Least.Y <= Most.Y ? FMath::Clamp(Offset.Y, Least.Y, Most.Y) : Offset.Y);
}

FVector2D WorldBuilderCopyPlace::FindBeside(const FBox2D& Covered, const double OffsetCm, const double HalfCm)
{
	const FVector2D Offset(Covered.Max.X + OffsetCm > HalfCm ? -OffsetCm : OffsetCm,
	                       Covered.Max.Y + OffsetCm > HalfCm ? -OffsetCm : OffsetCm);
	return KeepOnMap(Covered, Offset, HalfCm);
}
