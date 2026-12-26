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

FVector2D WorldBuilderCopyPlace::FindFreeBeside(const FBox2D& Covered, const double OffsetCm, const double HalfCm,
                                                const TFunctionRef<bool(const FVector2D& Offset)> GetIsTaken, const bool bIsOnGrid)
{
	constexpr int32 MostSteps = 32;
	const FVector2D First = FindBeside(Covered, OffsetCm, HalfCm);
	const FVector2D Way(Covered.Max.X + OffsetCm > HalfCm ? -OffsetCm : OffsetCm,
	                    Covered.Max.Y + OffsetCm > HalfCm ? -OffsetCm : OffsetCm);
	for (int32 Step = 1; Step <= MostSteps; ++Step)
	{
		// On in the same direction comes first, so that copies near a corner make a row.
		for (const FVector2D& Turned : {Way, -Way, FVector2D(-Way.X, Way.Y), FVector2D(Way.X, -Way.Y)})
		{
			const FVector2D Offset = KeepOnMap(Covered, Turned * Step, HalfCm);
			const bool bIsOffGrid = bIsOnGrid && not Offset.Equals(Turned * Step);
			if (not bIsOffGrid && not GetIsTaken(Offset))
			{
				return Offset;
			}
		}
	}
	return First;
}
