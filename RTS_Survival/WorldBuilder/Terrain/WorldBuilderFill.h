// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

struct FWorldBuilderTerrainData;

/** The ground that one click with the bucket covers. */
struct FWorldBuilderFillArea
{
	// Row-major indices.
	TArray<int32> Vertices;
	FIntRect Rect;
	// Whether slopes close the area off on all sides, so that it does not reach the edge of the map.
	bool bIsEnclosed = false;
};

/** The bucket of the paint tool: flat ground up to the ramps and cliffs around it, or one connected slope. */
namespace WorldBuilderFill
{
	inline constexpr float DefaultEdgeDegrees = 12.f;
	inline constexpr float MinEdgeDegrees = 4.f;
	inline constexpr float MaxEdgeDegrees = 45.f;

	/**
	 * @brief Collects the ground around a place that is as flat, or as steep, as the place itself.
	 * @param Terrain Terrain that is searched.
	 * @param Place Where the player clicked, in vertices.
	 * @param QuadSizeCm Side of one quad.
	 * @param EdgeDegrees Ground steeper than this closes a flat area off.
	 */
	FWorldBuilderFillArea FindArea(const FWorldBuilderTerrainData& Terrain, const FVector2D& Place, float QuadSizeCm,
	                               float EdgeDegrees);

	/** Paints the area fully with one layer. */
	void Paint(FWorldBuilderTerrainData& Terrain, const FWorldBuilderFillArea& Area, int32 Layer);
}
