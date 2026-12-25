// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderPlace.h"

#include "Algo/MinElement.h"
#include "Math/RandomStream.h"
#include "WorldBuilderMission.h"

namespace WorldBuilderPlacesPrivate
{
	/** @return The kind of unit that a search asks for; unset when it asks for no kind. */
	TOptional<EWorldBuilderUnitKind> GetWantedKind(const EWorldBuilderSearchType Type)
	{
		switch (Type)
		{
		case EWorldBuilderSearchType::Infantry: return EWorldBuilderUnitKind::Infantry;
		case EWorldBuilderSearchType::TeamWeapons: return EWorldBuilderUnitKind::TeamWeapons;
		case EWorldBuilderSearchType::ArmoredCars: return EWorldBuilderUnitKind::ArmoredCars;
		case EWorldBuilderSearchType::LightTanks: return EWorldBuilderUnitKind::LightTanks;
		case EWorldBuilderSearchType::MediumTanks: return EWorldBuilderUnitKind::MediumTanks;
		case EWorldBuilderSearchType::HeavyTanks: return EWorldBuilderUnitKind::HeavyTanks;
		case EWorldBuilderSearchType::Aircraft: return EWorldBuilderUnitKind::Aircraft;
		default: return {};
		}
	}

	bool GetHasType(const FWorldBuilderPlace& Search, const FWorldBuilderFoundUnit& Unit)
	{
		if (Search.Type == EWorldBuilderSearchType::Any)
		{
			return true;
		}
		if (Search.Type == EWorldBuilderSearchType::OneUnit)
		{
			return not Unit.UnitId.IsNone() && Unit.UnitId == Search.UnitId;
		}
		if (Search.Type == EWorldBuilderSearchType::Buildings)
		{
			return Unit.bIsBuilding;
		}
		if (Search.Type == EWorldBuilderSearchType::Vehicles)
		{
			return Unit.bIsVehicle;
		}
		if (Search.Type == EWorldBuilderSearchType::Tanks)
		{
			return Unit.Kind == EWorldBuilderUnitKind::LightTanks || Unit.Kind == EWorldBuilderUnitKind::MediumTanks
				|| Unit.Kind == EWorldBuilderUnitKind::HeavyTanks;
		}
		const TOptional<EWorldBuilderUnitKind> Wanted = GetWantedKind(Search.Type);
		return Wanted.IsSet() && Unit.Kind == Wanted;
	}
}

bool WorldBuilderPlaces::GetHasSearch(const FWorldBuilderPlace& Place)
{
	return Place.Kind == EWorldBuilderPlaceKind::FoundUnit
		|| (Place.Kind == EWorldBuilderPlaceKind::ClosestOnLine && Place.Near == EWorldBuilderNearKind::FoundUnit);
}

FVector2D WorldBuilderPlaces::GetRandomIn(const FWorldBuilderPoint& Region, FRandomStream& Random)
{
	const double North = Random.FRandRange(-1.f, 1.f);
	const double East = Random.FRandRange(-1.f, 1.f);
	if (Region.Shape != EWorldBuilderRegionShape::Circle)
	{
		return Region.Position + FVector2D(North, East) * Region.HalfSize;
	}
	// The root keeps the middle from getting more than its share.
	const double Distance = FMath::Sqrt(Random.FRand());
	const double Angle = North * UE_DOUBLE_PI;
	return Region.Position + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Distance * Region.HalfSize;
}

FVector2D WorldBuilderPlaces::GetRandomBetween(const FVector2D& Start, const FVector2D& End, FRandomStream& Random)
{
	return FMath::Lerp(Start, End, static_cast<double>(Random.FRand()));
}

FVector2D WorldBuilderPlaces::GetClosestOnLine(const FVector2D& Start, const FVector2D& End, const FVector2D& Target)
{
	const FVector2D Way = End - Start;
	const double SquaredLength = Way.SizeSquared();
	if (SquaredLength <= UE_DOUBLE_SMALL_NUMBER)
	{
		return Start;
	}
	return Start + Way * FMath::Clamp(FVector2D::DotProduct(Target - Start, Way) / SquaredLength, 0.0, 1.0);
}

bool WorldBuilderPlaces::GetFits(const FWorldBuilderPlace& Search, const FWorldBuilderPoint* const Region,
                                 const FWorldBuilderFoundUnit& Unit)
{
	const bool bHasState = Search.State == EWorldBuilderSearchState::Any
		|| Unit.bIsFighting == (Search.State == EWorldBuilderSearchState::Fighting);
	const bool bIsThere = not Region || Region->GetContains(Unit.Position);
	return bHasState && bIsThere && Unit.HealthPercent <= static_cast<float>(Search.MaxHealthPercent)
		&& WorldBuilderPlacesPrivate::GetHasType(Search, Unit);
}

int32 WorldBuilderPlaces::Pick(const FWorldBuilderPlace& Search, const TArray<FWorldBuilderFoundUnit>& Units,
                               const FVector2D& Near, FRandomStream& Random)
{
	if (Units.IsEmpty())
	{
		return INDEX_NONE;
	}
	if (Search.Pick == EWorldBuilderSearchPick::Random)
	{
		return Random.RandRange(0, Units.Num() - 1);
	}
	const FWorldBuilderFoundUnit* const Best = Algo::MinElementBy(Units, [&Search, &Near](const FWorldBuilderFoundUnit& Unit) -> double
	{
		switch (Search.Pick)
		{
		case EWorldBuilderSearchPick::MostDamaged: return Unit.HealthPercent;
		case EWorldBuilderSearchPick::LeastDamaged: return -Unit.HealthPercent;
		default: return FVector2D::DistSquared(Unit.Position, Near);
		}
	});
	return static_cast<int32>(Best - Units.GetData());
}
