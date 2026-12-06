// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

class UStaticMeshComponent;
class ABuildingGridOverlay;
struct FMeshFootprintMask;

/**
 * Helpers to map a preview mesh footprint to grid instance indices.
 * Mapping is computed in the grid actor's local space (world XY minus grid XY),
 * so it remains correct while the grid moves with the preview.
 */
struct FPreviewToGridHelpers
{
	/**
	 * Compute the instance indices on the grid overlay that lie under the
	 * preview mesh projection onto the XY plane. Rounds outward so that any
	 * partial coverage includes the full tile.
	 *
	 * @param Grid Overlay actor containing the instanced grid (attached to preview).
	 * @param PreviewMesh Static mesh component of the construction preview.
	 * @param OutInstanceIndices Resulting instance indices within the overlay ISM.
	 */
	static void ComputeGridIndicesUnderPreview(
		const ABuildingGridOverlay* Grid,
		const UStaticMeshComponent* PreviewMesh,
		TArray<int32>& OutInstanceIndices);



	/**
	 * Field defense footprint: the grid tiles that the preview mesh's top-down silhouette covers at its current
	 * location, yaw and scale. A tile counts once the silhouette covers MinTileCoverage of it, so the green squares
	 * show the mesh's own outline, also for an off-centre pivot or an oblong mesh turned to any yaw.
	 *
	 * @param Grid Overlay actor containing the instanced grid (attached to preview).
	 * @param PreviewMesh Static mesh component of the construction preview.
	 * @param MinTileCoverage Share of a tile (0..1) the silhouette must cover for the tile to be part of the footprint.
	 * @param OutInstanceIndices Resulting instance indices within the overlay ISM, ascending.
	 */
	static void ComputeGridIndicesUnderMeshSilhouette(
		const ABuildingGridOverlay* Grid,
		const UStaticMeshComponent* PreviewMesh,
		float MinTileCoverage,
		TArray<int32>& OutInstanceIndices);

/** Grid-aligned footprint: pick a fixed N×M block of tiles centered on CenterWorld (ignores preview yaw). */
static void ComputeGridIndicesForFootprint_GridAligned(
	const ABuildingGridOverlay* Grid,
	const FVector& CenterWorld,
	float FootprintSizeXUU,
	float FootprintSizeYUU,
	TArray<int32>& OutInstanceIndices);

private:
	/** How a silhouette lies on the grid; equal placements cover the same tiles relative to the mesh origin's tile. */
	struct FSilhouettePlacement
	{
		TSharedPtr<const FMeshFootprintMask> Mask;
		double Yaw = 0.0;
		FVector2D Scale = FVector2D::UnitVector;
		FVector2D Step = FVector2D::ZeroVector;
		// The mesh origin's offset from the centre of the tile it stands on; zero for a preview snapped to the grid.
		FVector2D OriginInTile = FVector2D::ZeroVector;
		float MinTileCoverage = 0.f;

		bool Matches(const FSilhouettePlacement& Other) const;
	};

	/**
	 * @return The footprint tiles as offsets from the tile under the mesh origin; cached for the last placement, so
	 * dragging the preview across the grid does not sample the silhouette again until the yaw changes.
	 */
	static const TArray<FIntPoint>& GetSilhouetteTileOffsets(const FSilhouettePlacement& Placement);

	/**
	 * Adds the free tiles that the footprint fully encloses (no 4-connected path to the outside), such as the sunken
	 * centre of a gun pit whose floor lies below ground: from above it is part of the pit, and nothing may be placed
	 * in it.
	 */
	static void AddEnclosedTiles(TArray<FIntPoint>& InOutTiles);

	/** World centre of tile [0,0] and the centre-to-centre steps along X and Y; false for an empty grid. */
	static bool GetGridAnchor(const ABuildingGridOverlay* Grid, FVector2D& OutTile00, float& OutStepX, float& OutStepY);

	static void GetPreviewAABB2D(const UStaticMeshComponent* PreviewMesh, FBox2D& OutAABB2D);

	/** Convert world AABB to grid-local AABB (XY only). */
	static FBox2D ToGridLocalAABB2D(const ABuildingGridOverlay* Grid, const FBox2D& WorldAABB2D);

	/**
	 * Given a grid-local AABB and grid settings, compute the inclusive index
	 * ranges [MinIx..MaxIx], [MinIy..MaxIy] of tile centers that intersect it,
	 * using outward rounding (± CellSize/2 expansion).
	 */
	static void ComputeIndexRange_Local(
		const ABuildingGridOverlay* Grid,
		const FBox2D& LocalAABB2D,
		int32& OutMinIx, int32& OutMaxIx,
		int32& OutMinIy, int32& OutMaxIy);

	/** Map (Ix,Iy) → instance index (row-major). */
	static bool TryLocalToInstanceIndex(
		const ABuildingGridOverlay* Grid,
		int32 Ix, int32 Iy,
		int32& OutInstanceIdx);
};
