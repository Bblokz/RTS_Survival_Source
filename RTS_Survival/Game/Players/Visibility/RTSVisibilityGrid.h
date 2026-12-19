// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * @brief One thing that gives a player vision: a circle on the ground. Height plays no part.
 */
struct FRTSVisionSource
{
	FVector2D Location = FVector2D::ZeroVector;
	float Radius = 0.f;
	// Owner index of the player that sees through this source.
	int32 Owner = INDEX_NONE;
};

/**
 * @brief Which players see which part of a square map: one byte per cell, the low bits are the player bits of
 * FRTSPlayers::GetPlayerBit. Knows nothing about the world; whoever owns it stamps the vision circles.
 * Allocates only in Init.
 */
struct FRTSVisibilityGrid
{
	static constexpr int32 DefaultCellsPerSide = 256;

	/**
	 * @brief Sizes the grid for a square map and clears it.
	 * @param Center Middle of the map.
	 * @param HalfExtent Half the side of the map, in cm.
	 * @param CellsPerSide Cells along one side of the map.
	 * @return False when the extent or the cell count is not positive; the grid is then left without cells.
	 */
	bool Init(const FVector2D& Center, float HalfExtent, int32 CellsPerSide = DefaultCellsPerSide);

	/** Nobody sees anything; keeps the cells allocated. */
	void Clear();

	/**
	 * @brief Marks every cell whose centre lies within Radius of Location as seen by the players in PlayerBitMask.
	 * The part of the circle outside the map is left out.
	 */
	void StampCircle(const FVector2D& Location, float Radius, uint8 PlayerBitMask);

	/** @return Bits of the players that see the cell this location lies in; zero outside the map. */
	uint8 GetMaskAtLocation(const FVector2D& Location) const;

	/** @return Whether the location lies in a cell of the map; false before Init. Outside, the grid knows nothing. */
	bool GetIsLocationInside(const FVector2D& Location) const;

	bool GetIsInitialized() const { return M_CellsPerSide > 0; }
	/** @return Side of one cell in cm; zero before Init. */
	float GetCellSize() const { return static_cast<float>(M_CellSize); }
	int32 GetCellsPerSide() const { return M_CellsPerSide; }

private:
	friend struct FRTSVisionBindings;
	TArray<uint8> M_Cells;
	// Corner of the map with the lowest X and Y.
	FVector2D M_MinCorner = FVector2D::ZeroVector;
	double M_CellSize = 0.0;
	int32 M_CellsPerSide = 0;
};
