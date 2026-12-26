// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderLampMirror.h"

#include "WorldBuilderKeyedMirror.h"

namespace WorldBuilderLampMirrorPrivate
{
	// Two things closer than this are at one place.
	constexpr double SamePlaceCm = 10.0;
}

FWorldBuilderLamp WorldBuilderLampMirror::CopyLamp(const FWorldBuilderLamp& Source, const FWorldBuilderMirrorMap& Map,
                                                   const double HalfMapCm)
{
	const FVector2D Place = Map.Apply(Source.Position);
	FWorldBuilderLamp Copy = Source;
	Copy.Position = FVector2D(FMath::Clamp(Place.X, -HalfMapCm, HalfMapCm), FMath::Clamp(Place.Y, -HalfMapCm, HalfMapCm));
	Copy.Yaw = Map.ApplyToYaw(Source.Yaw);
	return Copy;
}

TArray<FWorldBuilderLamp> WorldBuilderLampMirror::Copy(const FWorldBuilderMirrorOptions& Options,
                                                       const TArray<FWorldBuilderLamp>& Lamps, const double HalfMapCm,
                                                       const TFunctionRef<int32()> TakeKey)
{
	const auto MakeCopy = [HalfMapCm](const FWorldBuilderLamp& Source, const FWorldBuilderMirrorMap& Map) { return CopyLamp(Source, Map, HalfMapCm); };
	const auto GetIsSame = [](const FWorldBuilderLamp& One, const FWorldBuilderLamp& Other)
	{
		return WorldBuilderLamps::GetIsSame(One, Other, WorldBuilderLampMirrorPrivate::SamePlaceCm);
	};
	return TWorldBuilderKeyedMirror<FWorldBuilderLamp>(Options, Lamps, MakeCopy, GetIsSame).Copy(TakeKey);
}
