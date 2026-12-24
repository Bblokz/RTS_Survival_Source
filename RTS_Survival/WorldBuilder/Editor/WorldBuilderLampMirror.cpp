// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderLampMirror.h"

#include "WorldBuilderMirror.h"

namespace WorldBuilderLampMirrorPrivate
{
	// As for the other things of a map: closer than this to the seam counts as on it.
	constexpr double SamePlaceCm = 10.0;

	const FWorldBuilderLamp* FindSame(const TArray<FWorldBuilderLamp>& Lamps, const FWorldBuilderLamp& Wanted)
	{
		return Lamps.FindByPredicate([&Wanted](const FWorldBuilderLamp& Lamp)
		{
			return WorldBuilderLamps::GetIsSame(Lamp, Wanted, SamePlaceCm);
		});
	}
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
	using namespace WorldBuilderLampMirrorPrivate;
	const auto GetIsSource = [&Options](const FWorldBuilderLamp& Lamp)
	{
		return WorldBuilderMirror::GetDepth(Options, Lamp.Position) >= -SamePlaceCm;
	};
	const TArray<FWorldBuilderLamp> Sources = Lamps.FilterByPredicate(GetIsSource);
	const TArray<FWorldBuilderMirrorMap> Maps = WorldBuilderMirror::GetMaps(Options);
	TSet<int32> Fitting;
	TArray<FWorldBuilderLamp> Missing;
	// The first map is the source part itself.
	for (int32 Index = Sources.Num(); Index < Sources.Num() * Maps.Num(); ++Index)
	{
		FWorldBuilderLamp Wanted = CopyLamp(Sources[Index % Sources.Num()], Maps[Index / Sources.Num()], HalfMapCm);
		if (const FWorldBuilderLamp* const Same = FindSame(Lamps, Wanted))
		{
			Fitting.Add(Same->Key);
		}
		else if (not FindSame(Missing, Wanted))
		{
			Wanted.Key = TakeKey();
			Missing.Add(Wanted);
		}
	}
	TArray<FWorldBuilderLamp> Result = Lamps.FilterByPredicate([&](const FWorldBuilderLamp& Lamp)
	{
		return not Options.bClearRest || GetIsSource(Lamp) || Fitting.Contains(Lamp.Key);
	});
	Result.Append(Missing);
	return Result;
}
