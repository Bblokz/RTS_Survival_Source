// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * The heights of the ground round something that moves, one a cell. The cells lie fixed in the world and are kept wrapped
 * round, so that moving on only makes the cells new that it comes to; the cloud shaders read them the same way.
 */
class RTS_SURVIVAL_API FPDHeightCells
{
public:
	/** @brief Forgets everything. @param InNumCells To each side. @param InCellCm Size of one. */
	void Setup(int32 InNumCells, float InCellCm);

	/**
	 * @brief Puts the middle somewhere else.
	 * @return Whether there are cells of which the height is not known.
	 */
	bool MoveTo(const FVector2D& Middle);

	/**
	 * @brief Takes the next unknown cell, the nearest to the middle first.
	 * @param OutCell The cell in the world; set it with SetHeight.
	 * @return False when every height is known.
	 */
	bool TakeUnknown(FIntPoint& OutCell);
	bool GetHasUnknown() const { return not M_Unknown.IsEmpty(); }

	void SetHeight(const FIntPoint& Cell, float Height);
	/** @return Height of a cell that lies round the middle and is known; unset otherwise. */
	TOptional<float> FindHeight(const FIntPoint& Cell) const;
	/** @return Height of the neighbour towards the middle; unset at the middle and when it is not known. */
	TOptional<float> FindHeightTowardsMiddle(const FIntPoint& Cell) const;

	/** @return Middle of a cell in the world. */
	FVector2D GetPlace(const FIntPoint& Cell) const;
	int32 GetNumCells() const { return M_NumCells; }
	float GetCellCm() const { return M_CellCm; }
	/** One height a texel, wrapped round as the shaders want it. */
	const TArray<float>& GetHeights() const { return M_Heights; }

private:
	int32 M_NumCells = 0;
	float M_CellCm = 1.f;
	bool bM_HasMiddle = false;
	FIntPoint M_Middle = FIntPoint::ZeroValue;
	TArray<float> M_Heights;
	// Which cell of the world each texel holds.
	TArray<TOptional<FIntPoint>> M_Known;
	// The furthest first, so that the nearest is taken from the end.
	TArray<FIntPoint> M_Unknown;

	int32 GetIndex(const FIntPoint& Cell) const;
};
