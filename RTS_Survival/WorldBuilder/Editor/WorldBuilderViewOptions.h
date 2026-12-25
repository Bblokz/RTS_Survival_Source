// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

enum class EWorldBuilderPalette : uint8;
enum class EWorldBuilderTool : uint8;

/** The parts of a map that the player can hide while building. */
enum class EWorldBuilderLayer : uint8
{
	Objects,
	Units,
	Doodads,
	Roads,
	Fog,
	Lights,
	// Points, regions and the forces, which stand on them.
	Points,
	Starts,
	// Keep last: the number of layers.
	Count
};

namespace WorldBuilderLayers
{
	EWorldBuilderLayer Get(EWorldBuilderPalette Palette);
	/** @return The layers that a tool works on; none for a tool that only changes the ground or the settings. */
	TArray<EWorldBuilderLayer> GetOfTool(EWorldBuilderTool Tool);
}

/** How the player looks at the map while building. It is no part of the map: not saved with it and not an undo step. */
struct FWorldBuilderViewOptions
{
	bool bShowsPathing = false;
	bool bShowsGrid = false;
	bool bSnaps = false;
	// Below the names of the regions and points that they use.
	bool bShowsTriggerNames = true;
	int32 GridSizeM = 5;

	bool GetIsShown(const EWorldBuilderLayer Layer) const { return (M_HiddenLayers & GetBit(Layer)) == 0; }
	bool GetShowsAll() const { return M_HiddenLayers == 0; }
	void SetIsShown(EWorldBuilderLayer Layer, bool bIsShown);
	void ShowAll() { M_HiddenLayers = 0; }

	double GetGridSizeCm() const;

private:
	static uint32 GetBit(const EWorldBuilderLayer Layer) { return 1u << static_cast<uint32>(Layer); }

	uint32 M_HiddenLayers = 0;
};

/** The grid lies around the middle of the map, so mirrored copies of what stands on it stand on it too. */
namespace WorldBuilderGrid
{
	TConstArrayView<int32> GetSizesM();

	/**
	 * @brief Finds the crossing of the grid nearest to a place.
	 * @param SizeCm Distance between two lines.
	 * @param LimitCm The crossing lies at most this far from the middle of the map, to the north and to the east.
	 */
	FVector2D Snap(const FVector2D& Place, double SizeCm, double LimitCm);

	/** @return The smallest move of whole cells that is at least this long, the same to both sides. */
	double GetWholeCells(double DistanceCm, double SizeCm);
}
