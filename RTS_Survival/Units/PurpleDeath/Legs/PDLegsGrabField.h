// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "PDLegsGrabField.generated.h"

/**
 * The shape of one part of a vehicle, seen from above: the height of its surface on a grid, in the space of its mesh.
 * The collision of a hull leaves out its fenders, so claws that trust it end up inside the metal.
 */
USTRUCT()
struct RTS_SURVIVAL_API FPDGrabField
{
	GENERATED_BODY()

	static constexpr double CellSize = 6.0;
	// Height where there is no surface.
	static constexpr double Nothing = -100000.0;

	/**
	 * @brief Lays the grid over triangles. Rods and tools thinner than two cells are left out: nothing holds on to those.
	 * @param Points Corners of the triangles.
	 * @param Indices Three for each triangle.
	 * @return An empty field when there is nothing to lay it over.
	 */
	static FPDGrabField Build(TConstArrayView<FVector> Points, TConstArrayView<uint32> Indices);

	bool GetIsValid() const { return NumX > 0 && NumY > 0 && Heights.Num() == NumX * NumY; }

	/** @return Height of the surface at this place, or Nothing beside the part. */
	double GetHeight(double X, double Y) const;
	const FBox& GetBox() const { return Box; }
	/** @return Height of the highest place that is wide enough to stand on. */
	double GetHighest() const { return Highest; }

private:
	UPROPERTY()
	int32 NumX = 0;

	UPROPERTY()
	int32 NumY = 0;

	UPROPERTY()
	FBox Box = FBox(ForceInit);

	UPROPERTY()
	double Highest = 0.0;

	// Height above the bottom of the box, from 1 to 65535 for its top; 0 is a hole.
	UPROPERTY()
	TArray<uint16> Heights;

	uint16 GetCell(int32 X, int32 Y) const { return X >= 0 && Y >= 0 && X < NumX && Y < NumY ? Heights[Y * NumX + X] : 0; }
	void AddTriangle(const FVector& First, const FVector& Second, const FVector& Third);
	/** Takes away what is thinner than the kernel and leaves the rest as it is. */
	void RemoveThinParts();
	TArray<uint16> Filter(const TArray<uint16>& From, bool bLowest) const;
	void MeasureHighest();
	double GetHeightOf(uint16 Cell) const;
};
