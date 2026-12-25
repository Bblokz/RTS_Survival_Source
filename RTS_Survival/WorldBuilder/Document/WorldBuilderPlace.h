// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

struct FRandomStream;
struct FWorldBuilderPoint;

enum class EWorldBuilderTriggerSide : uint8;
enum class EWorldBuilderUnitKind : uint8;

/** How an action finds its place. Written into saved maps: add new ones at the end, before Count. */
enum class EWorldBuilderPlaceKind : uint8
{
	// A point or region, or the unit that set the trigger off. The only one of older games.
	Point,
	RandomInRegion,
	RandomBetween,
	ClosestOnLine,
	PlacedUnit,
	FoundUnit,
	// Where the action before it in the same trigger was, so that two actions can share one random place.
	SameAsBefore,
	Count
};

/** What a place on a line is closest to. Written into saved maps, like the next ones. */
enum class EWorldBuilderNearKind : uint8
{
	Point,
	PlacedUnit,
	FoundUnit,
	Count
};

/** Which units a search looks at. */
enum class EWorldBuilderSearchType : uint8
{
	Any,
	Infantry,
	TeamWeapons,
	ArmoredCars,
	LightTanks,
	MediumTanks,
	HeavyTanks,
	Aircraft,
	// One of the catalog's units.
	OneUnit,
	// Everything that drives, also trucks and harvesters.
	Vehicles,
	// Light, medium and heavy ones.
	Tanks,
	Buildings,
	Count
};

enum class EWorldBuilderSearchState : uint8
{
	Any,
	Fighting,
	NotFighting,
	Count
};

/** Which of the units that a search finds it takes. */
enum class EWorldBuilderSearchPick : uint8
{
	Random,
	Nearest,
	MostDamaged,
	LeastDamaged,
	Count
};

/**
 * @brief The place of an action, when that is more than a point. The first point, or the region, is
 * FWorldBuilderStatement::PointKey, as it always was. The kinds use only some of these; the others keep what they have.
 */
struct FWorldBuilderPlace
{
	EWorldBuilderPlaceKind Kind = EWorldBuilderPlaceKind::Point;
	// The other end of a line.
	int32 SecondKey = INDEX_NONE;
	EWorldBuilderNearKind Near = EWorldBuilderNearKind::Point;
	// What a line or a search is close to.
	int32 NearKey = INDEX_NONE;
	// A unit, building or force on the map.
	int32 UnitKey = INDEX_NONE;

	// A search
	EWorldBuilderTriggerSide Side = static_cast<EWorldBuilderTriggerSide>(0);
	EWorldBuilderSearchType Type = EWorldBuilderSearchType::Any;
	// For OneUnit.
	FName UnitId;
	// INDEX_NONE for the whole map.
	int32 RegionKey = INDEX_NONE;
	EWorldBuilderSearchState State = EWorldBuilderSearchState::Any;
	// Units with more health than this are left out.
	int32 MaxHealthPercent = 100;
	EWorldBuilderSearchPick Pick = EWorldBuilderSearchPick::Random;

	bool operator==(const FWorldBuilderPlace& Other) const = default;
};

/** One unit of the wanted side, as a search sees it. */
struct FWorldBuilderFoundUnit
{
	FVector2D Position = FVector2D::ZeroVector;
	// Unset for what is none of the kinds, such as a truck.
	TOptional<EWorldBuilderUnitKind> Kind;
	FName UnitId;
	float HealthPercent = 100.f;
	bool bIsFighting = false;
	bool bIsVehicle = false;
	bool bIsBuilding = false;
};

/** Where the places of actions are; knows nothing of the match, so that the tests can ask it. */
namespace WorldBuilderPlaces
{
	/** @return Whether a search is part of this place. */
	bool GetHasSearch(const FWorldBuilderPlace& Place);
	/** @return A place in the region, every part of it as likely; its middle for a plain point. */
	FVector2D GetRandomIn(const FWorldBuilderPoint& Region, FRandomStream& Random);
	FVector2D GetRandomBetween(const FVector2D& Start, const FVector2D& End, FRandomStream& Random);
	/** @return The place on the line from Start to End, and not beyond its ends, that is closest to Target. */
	FVector2D GetClosestOnLine(const FVector2D& Start, const FVector2D& End, const FVector2D& Target);
	/** @param Region Where the unit has to be, or null for the whole map. */
	bool GetFits(const FWorldBuilderPlace& Search, const FWorldBuilderPoint* Region, const FWorldBuilderFoundUnit& Unit);
	/**
	 * @param Units Only those that fit.
	 * @param Near For Nearest.
	 * @return The index of the unit that the search takes, or INDEX_NONE without units.
	 */
	int32 Pick(const FWorldBuilderPlace& Search, const TArray<FWorldBuilderFoundUnit>& Units, const FVector2D& Near, FRandomStream& Random);
}
