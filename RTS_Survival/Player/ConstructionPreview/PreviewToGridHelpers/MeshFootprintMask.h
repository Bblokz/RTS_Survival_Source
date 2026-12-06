// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "UObject/ObjectKey.h"

class UStaticMesh;
class FStaticMeshRenderData;

/**
 * The top-down silhouette of a static mesh in its own space: the centres of the small square cells on the local XY
 * plane that the mesh's above-ground triangles cover. A field defense footprint counts how many of these cells land in
 * each grid tile, so the tiles follow the mesh's real outline at any yaw and any pivot offset.
 */
struct FMeshFootprintMask
{
	// Edge length of one mask cell in the mesh's local units.
	float CellSize = 0.f;

	// Local XY centres of the covered cells.
	TArray<FVector2f> CoveredCellCenters;

	// False when the mesh had no CPU vertex data (a cooked mesh without Allow CPU Access): the mask is then the filled
	// local bounds, which still turns and shifts with the mesh but covers the corners of a round pit too.
	bool bBuiltFromTriangles = false;
};

/**
 * Builds the footprint mask of a mesh once and keeps it for the session.
 * @note Cooked builds keep the vertex data that the mask is built from only for meshes with Allow CPU Access; the
 * preview meshes of the field defenses have it set.
 */
struct FMeshFootprintMaskCache
{
	/**
	 * @param Mesh The preview mesh whose silhouette is needed.
	 * @return The cached mask of the mesh, built on first use; null for an invalid mesh or one without render data.
	 */
	static TSharedPtr<const FMeshFootprintMask> GetOrBuild(const UStaticMesh* Mesh);

private:
	struct FCachedMask
	{
		TSharedPtr<const FMeshFootprintMask> Mask;
		// A reimport in the editor replaces the render data; the mask is rebuilt then.
		const FStaticMeshRenderData* SourceRenderData = nullptr;
	};

	static TMap<FObjectKey, FCachedMask>& GetCache();

	static bool TryBuildFromTriangles(const UStaticMesh& Mesh, FMeshFootprintMask& OutMask);

	static void BuildFromBounds(const UStaticMesh& Mesh, FMeshFootprintMask& OutMask);

	/** Marks every mask cell whose centre lies inside the XY projection of the triangle. */
	static void RasterizeTriangle(
		const FVector2f& A, const FVector2f& B, const FVector2f& C,
		const FVector2f& MaskOrigin, float CellSize, int32 CellsX, int32 CellsY,
		TBitArray<>& InOutCovered);
};
