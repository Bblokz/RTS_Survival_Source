// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderFogMirror.h"

#include "WorldBuilderKeyedMirror.h"

namespace WorldBuilderFogMirrorPrivate
{
	// Two things closer than this are at one place.
	constexpr double SamePlaceCm = 10.0;
}

FWorldBuilderFog WorldBuilderFogMirror::CopySquare(const FWorldBuilderFog& Source, const FWorldBuilderMirrorMap& Map,
                                                   const double HalfMapCm)
{
	const FVector2D Place = Map.Apply(Source.Position);
	FWorldBuilderFog Copy = Source;
	Copy.Position = FVector2D(FMath::Clamp(Place.X, -HalfMapCm, HalfMapCm), FMath::Clamp(Place.Y, -HalfMapCm, HalfMapCm));
	Copy.Yaw = Map.ApplyToYaw(Source.Yaw);
	return Copy;
}

TArray<FWorldBuilderFog> WorldBuilderFogMirror::Copy(const FWorldBuilderMirrorOptions& Options,
                                                     const TArray<FWorldBuilderFog>& Squares, const double HalfMapCm,
                                                     const TFunctionRef<int32()> TakeKey)
{
	const auto MakeCopy = [HalfMapCm](const FWorldBuilderFog& Source, const FWorldBuilderMirrorMap& Map) { return CopySquare(Source, Map, HalfMapCm); };
	const auto GetIsSame = [](const FWorldBuilderFog& One, const FWorldBuilderFog& Other)
	{
		return WorldBuilderFogs::GetIsSame(One, Other, WorldBuilderFogMirrorPrivate::SamePlaceCm);
	};
	return TWorldBuilderKeyedMirror<FWorldBuilderFog>(Options, Squares, MakeCopy, GetIsSame).Copy(TakeKey);
}
