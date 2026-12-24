// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderFogMirror.h"

#include "WorldBuilderMirror.h"

namespace WorldBuilderFogMirrorPrivate
{
	// As for the other things of a map: closer than this to the seam counts as on it.
	constexpr double SamePlaceCm = 10.0;

	const FWorldBuilderFog* FindSame(const TArray<FWorldBuilderFog>& Squares, const FWorldBuilderFog& Wanted)
	{
		return Squares.FindByPredicate([&Wanted](const FWorldBuilderFog& Square)
		{
			return WorldBuilderFogs::GetIsSame(Square, Wanted, SamePlaceCm);
		});
	}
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
	using namespace WorldBuilderFogMirrorPrivate;
	const auto GetIsSource = [&Options](const FWorldBuilderFog& Square)
	{
		return WorldBuilderMirror::GetDepth(Options, Square.Position) >= -SamePlaceCm;
	};
	const TArray<FWorldBuilderFog> Sources = Squares.FilterByPredicate(GetIsSource);
	const TArray<FWorldBuilderMirrorMap> Maps = WorldBuilderMirror::GetMaps(Options);
	TSet<int32> Fitting;
	TArray<FWorldBuilderFog> Missing;
	// The first map is the source part itself.
	for (int32 Index = Sources.Num(); Index < Sources.Num() * Maps.Num(); ++Index)
	{
		FWorldBuilderFog Wanted = CopySquare(Sources[Index % Sources.Num()], Maps[Index / Sources.Num()], HalfMapCm);
		if (const FWorldBuilderFog* const Same = FindSame(Squares, Wanted))
		{
			Fitting.Add(Same->Key);
		}
		else if (not FindSame(Missing, Wanted))
		{
			Wanted.Key = TakeKey();
			Missing.Add(Wanted);
		}
	}
	TArray<FWorldBuilderFog> Result = Squares.FilterByPredicate([&](const FWorldBuilderFog& Square)
	{
		return not Options.bClearRest || GetIsSource(Square) || Fitting.Contains(Square.Key);
	});
	Result.Append(Missing);
	return Result;
}
