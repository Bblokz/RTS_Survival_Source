// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

struct FWorldBuilderUnitEntry;

/** Which units a list for choosing one shows. */
enum class EWorldBuilderUnitFilter : uint8
{
	// Also the units that belong to none of the others, such as trucks.
	All,
	Tanks,
	ArmoredCars,
	Infantry,
	TeamWeapons,
	Aircraft,
	// Keep last: the number of filters.
	Count
};

/** Shared by the forces panel and the unit window of the trigger screen. */
namespace WorldBuilderUnitFilters
{
	FText GetName(EWorldBuilderUnitFilter Filter);
	/** @return The one filter besides All that shows the unit, or All when there is none. */
	EWorldBuilderUnitFilter GetOf(const FWorldBuilderUnitEntry& Unit);
	/** @return Whether a list with this filter shows a unit that belongs to the other one. */
	bool GetShows(EWorldBuilderUnitFilter Filter, EWorldBuilderUnitFilter OfUnit);
	/**
	 * @param OfUnits What each unit of the list belongs to.
	 * @return All, and after it the filters that show something, in their fixed order.
	 */
	TArray<EWorldBuilderUnitFilter> ListUseful(const TArray<EWorldBuilderUnitFilter>& OfUnits);
}
