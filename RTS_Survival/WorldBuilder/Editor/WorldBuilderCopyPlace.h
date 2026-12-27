// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

struct FWorldBuilderObject;

/** Where copies of selected things go, so that they stay on the map and keep their distances. */
namespace WorldBuilderCopyPlace
{
	/**
	 * @param Covered The places of all things that are copied.
	 * @param HalfCm FWorldBuilderHeader::GetHalfExtentCm.
	 * @return The nearest offset with which all of them stay on the map, as far as they fit on it.
	 */
	FVector2D KeepOnMap(const FBox2D& Covered, const FVector2D& Offset, double HalfCm);
	/** @return The nearest move to the wanted one that is shorter by whole cells and not past the possible one. */
	FVector2D StepBackInCells(const FVector2D& Wanted, const FVector2D& Possible, double CellCm);
	/** @return The same offset, moved back by whole cells until all of them are on the map; KeepOnMap when no such one is. */
	FVector2D KeepOnMapInCells(const FBox2D& Covered, const FVector2D& Offset, double HalfCm, double CellCm);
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

/** Finds equal objects at a place fast, also among all that a map can have. */
class FWorldBuilderCopyFinder
{
public:
	explicit FWorldBuilderCopyFinder(const TArray<FWorldBuilderObject>& Objects);
	/** @return Whether an object of the same kind as this one stands at a place, at the same height above the ground. */
	bool GetHasEqualAt(const FWorldBuilderObject& Like, const FVector2D& Place) const;

private:
	using FCell = TPair<FName, FIntPoint>;

	static FIntPoint GetCell(const FVector2D& Place);

	const TArray<FWorldBuilderObject>& M_Objects;
	TMultiMap<FCell, int32> M_Cells;
};
