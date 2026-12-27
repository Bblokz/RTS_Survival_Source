// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrainData.h"

class UWorldBuilderCatalog;
struct FWorldBuilderCatalogEntry;
struct FWorldBuilderObject;

/** The round piece of ground that an object covers, at scale 1. */
struct FWorldBuilderFoot
{
	FWorldBuilderFoot(const float InRadiusCm, const FVector2D& InMiddle = FVector2D::ZeroVector)
		: Middle(InMiddle)
		, RadiusCm(InRadiusCm)
	{
	}

	// From the pivot, which can be at one end of the object.
	FVector2D Middle = FVector2D::ZeroVector;
	float RadiusCm = 0.f;
};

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
	 * @brief Finds the objects that vehicles must drive around in a match.
	 * @param GetFoot Of an object of the catalog.
	 * @param WorldToVertex Place in the world to terrain vertices.
	 */
	TArray<FWorldBuilderPathingBlock> FindBlocks(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog,
	                                             TFunctionRef<FWorldBuilderFoot(FName)> GetFoot,
	                                             TFunctionRef<FVector2D(const FVector2D&)> WorldToVertex, float QuadSizeCm);

	/** @return Where the foot of an object is on the map, in cm. */
	FWorldBuilderFoot GetFootOnMap(const FWorldBuilderObject& Object, TFunctionRef<FWorldBuilderFoot(FName)> GetFoot);

	void BlockSteepGround(const FWorldBuilderTerrainData& Terrain, float QuadSizeCm, TArray<EGround>& OutGround);
	void BlockCircle(const FWorldBuilderPathingBlock& Block, const FIntPoint& VertexCount, TArray<EGround>& Ground);
	/** Marks everything that can be reached from a vertex. A wall between two free vertices also stops a vehicle. */
	void Flood(const TArray<EGround>& Ground, const FWorldBuilderTerrainData& Terrain, float QuadSizeCm, int32 First,
	           TBitArray<>& OutReached);
	int32 GetNearestVertex(const FWorldBuilderTerrainData& Terrain, const FVector2D& Vertex);

	/** Works on copies only, so any thread may call it. */
	FWorldBuilderPathingMap MakeMap(const FWorldBuilderPathingInput& Input);
}
