// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

/** Where copies of selected things go, so that they stay on the map and keep their distances. */
namespace WorldBuilderCopyPlace
{
	/**
	 * @param Covered The places of all things that are copied.
	 * @param HalfCm FWorldBuilderHeader::GetHalfExtentCm.
	 * @return The nearest offset with which all of them stay on the map, as far as they fit on it.
	 */
	FVector2D KeepOnMap(const FBox2D& Covered, const FVector2D& Offset, double HalfCm);
	/** @return How far beside the originals the copies go: north-east of them, or the other way where the map ends. */
	FVector2D FindBeside(const FBox2D& Covered, double OffsetCm, double HalfCm);
	/**
	 * @param GetIsTaken Whether a copy at this offset would stand on an equal thing, where nobody sees that there are two.
	 * @param bIsOnGrid Whether the offset is one of whole cells: a copy that the edge of the map moves off the grid is then no free place.
	 * @return The same, or the nearest other place that is free; FindBeside again when none is.
	 */
	FVector2D FindFreeBeside(const FBox2D& Covered, double OffsetCm, double HalfCm, TFunctionRef<bool(const FVector2D& Offset)> GetIsTaken,
	                         bool bIsOnGrid = false);
	// Two equal things closer than this look like one.
	inline constexpr double SeenApartCm = 50.0;
}
