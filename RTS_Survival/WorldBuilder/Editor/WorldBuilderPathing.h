// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrainData.h"

class UWorldBuilderCatalog;
struct FWorldBuilderCatalogEntry;
struct FWorldBuilderObject;

/** What the pathing overlay shows at a vertex of the terrain. */
enum class EWorldBuilderPathing : uint8
{
	Free,
	// Too steep, or an object stands there.
	Blocked,
	// Free, but no vehicle gets there from the first start position.
	CutOff
};

/** Ground that an object keeps vehicles out of, in terrain vertices. */
struct FWorldBuilderPathingBlock
{
	FVector2D Center = FVector2D::ZeroVector;
	double Radius = 0.0;
};

/** A copy of everything that decides where vehicles can drive, so the answer can be worked out on another thread. */
struct FWorldBuilderPathingInput
{
	// Only its heights count.
	FWorldBuilderTerrainData Terrain;
	float QuadSizeCm = 100.f;
	TArray<FWorldBuilderPathingBlock> Blocks;
	// The first start position, in terrain vertices; unset on a map without one, where nothing is cut off.
	TOptional<FVector2D> FirstStart;
};

/** Where vehicles can drive, for every vertex of the terrain. */
struct FWorldBuilderPathingMap
{
	FIntPoint VertexCount = FIntPoint::ZeroValue;
	TArray<EWorldBuilderPathing> Ground;
	int32 BlockedCount = 0;
	int32 CutOffCount = 0;

	EWorldBuilderPathing Get(const int32 X, const int32 Y) const { return Ground[Y * VertexCount.X + X]; }
};

/** Where vehicles can drive. The map check and the pathing overlay both use this, so they always agree. */
namespace WorldBuilderPathing
{
	// Just under the 44 degrees of the project's navmesh.
	constexpr float MaxDriveSlope = 42.f;
	// Free space that a heavy tank needs on each side of its centre.
	constexpr double VehicleRadiusCm = 300.0;

	enum class EGround : uint8
	{
		Free,
		Blocked
	};

	bool GetBlocksVehicles(const FWorldBuilderCatalogEntry& Entry);

	/**
	 * @brief Finds the objects that vehicles must drive around.
	 * @param GetRadiusCm Distance from an object's pivot to its farthest side, at scale 1.
	 * @param WorldToVertex Place in the world to terrain vertices.
	 */
	TArray<FWorldBuilderPathingBlock> FindBlocks(const TArray<FWorldBuilderObject>& Objects, const UWorldBuilderCatalog& Catalog,
	                                             TFunctionRef<float(FName)> GetRadiusCm,
	                                             TFunctionRef<FVector2D(const FVector2D&)> WorldToVertex, float QuadSizeCm);

	void BlockSteepGround(const FWorldBuilderTerrainData& Terrain, float QuadSizeCm, TArray<EGround>& OutGround);
	void BlockCircle(const FWorldBuilderPathingBlock& Block, const FIntPoint& VertexCount, TArray<EGround>& Ground);
	/** Marks everything that can be reached from a vertex. */
	void Flood(const TArray<EGround>& Ground, const FIntPoint& VertexCount, int32 First, TBitArray<>& OutReached);
	int32 GetNearestVertex(const FWorldBuilderTerrainData& Terrain, const FVector2D& Vertex);

	/** Works on copies only, so any thread may call it. */
	FWorldBuilderPathingMap MakeMap(const FWorldBuilderPathingInput& Input);
}
