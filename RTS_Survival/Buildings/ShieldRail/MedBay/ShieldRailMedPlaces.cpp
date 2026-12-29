// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailMedPlaces.h"

namespace ShieldRailMedPlacesPrivate
{
	// Soldiers stop up to 75 cm in front of their place, and the canvas comes down further forward still.
	constexpr double RowX[] = {140.0, 40.0, -60.0};
	// The middle ones first, so that a small squad stands together.
	constexpr double ColumnY[] = {-55.0, 55.0, -160.0, 160.0};
	constexpr double FileY[] = {545.0, 655.0};
	constexpr double FileStep = 110.0;
	constexpr double FileFrontX = 330.0;
}

TArray<FVector> ShieldRailMedPlaces::GetInside(const int32 Count)
{
	using namespace ShieldRailMedPlacesPrivate;
	static_assert(UE_ARRAY_COUNT(RowX) * UE_ARRAY_COUNT(ColumnY) == PlaceCount);
	TArray<FVector> Places;
	// Two columns of up to six men, then the two outer ones.
	for (int32 Pair = 0; Pair < UE_ARRAY_COUNT(ColumnY); Pair += 2)
	{
		for (int32 Row = UE_ARRAY_COUNT(RowX) - 1; Row >= 0; --Row)
		{
			Places.Add(FVector(RowX[Row], ColumnY[Pair], 0.0));
			Places.Add(FVector(RowX[Row], ColumnY[Pair + 1], 0.0));
		}
	}
	Places.SetNum(FMath::Clamp(Count, 0, PlaceCount));
	return Places;
}

TArray<FVector> ShieldRailMedPlaces::GetBeside(const int32 Count, const int32 Side)
{
	using namespace ShieldRailMedPlacesPrivate;
	TArray<FVector> Places;
	for (int32 Man = 0; Man < Count; ++Man)
	{
		Places.Add(FVector(FileFrontX - (Man / 2) * FileStep, Side * FileY[Man % 2], 0.0));
	}
	return Places;
}

FVector ShieldRailMedPlaces::GetMiddleBeside(const int32 Side)
{
	using namespace ShieldRailMedPlacesPrivate;
	return FVector(FileFrontX - FileStep, Side * (FileY[0] + FileY[1]) * 0.5, 0.0);
}

TArray<int32> ShieldRailMedPlaces::Assign(const TArray<FVector>& Men, const TArray<FVector>& Places)
{
	TArray<int32> Result;
	Result.Init(INDEX_NONE, Men.Num());
	TArray<int32> Left;
	for (int32 Place = 0; Place < Places.Num(); ++Place)
	{
		Left.Add(Place);
	}
	// The deepest places first, each for the nearest man who has none.
	Left.StableSort([&Places](const int32 A, const int32 B) { return Places[A].X < Places[B].X; });
	for (const int32 Place : Left)
	{
		int32 Nearest = INDEX_NONE;
		for (int32 Man = 0; Man < Men.Num(); ++Man)
		{
			const bool bIsNearer = Result[Man] == INDEX_NONE && (Nearest == INDEX_NONE ||
				FVector::DistSquared2D(Men[Man], Places[Place]) < FVector::DistSquared2D(Men[Nearest], Places[Place]));
			Nearest = bIsNearer ? Man : Nearest;
		}
		if (Nearest != INDEX_NONE)
		{
			Result[Nearest] = Place;
		}
	}
	return Result;
}
