// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

struct FWorldBuilderTerrainData;

/** How a road looks. The numbers are in the map files, so new kinds go before Count. */
enum class EWorldBuilderRoadKind : uint8
{
	Asphalt,
	WornAsphalt,
	Cobbles,
	Gravel,
	CartTrack,
	Footpath,
	Count
};

namespace WorldBuilderRoadLimits
{
	inline constexpr int32 MaxRoads = 60;
	inline constexpr int32 MaxPoints = 64;
	inline constexpr float MinWidthCm = 150.f;
	inline constexpr float MaxWidthCm = 1500.f;
}

/** A road that lies on the ground. It is only a look: units drive over it as over the ground under it. */
struct FWorldBuilderRoad
{
	int32 Key = INDEX_NONE;
	EWorldBuilderRoadKind Kind = EWorldBuilderRoadKind::Asphalt;
	float WidthCm = 900.f;
	// The road runs through these in a smooth line; at least two.
	TArray<FVector2D> Points;

	bool operator==(const FWorldBuilderRoad& Other) const = default;
};

/** The smooth line through the points of a road, in short straight pieces. */
class FWorldBuilderRoadCurve
{
public:
	explicit FWorldBuilderRoadCurve(const TArray<FVector2D>& Points);

	double GetLength() const { return M_Distances.IsEmpty() ? 0.0 : M_Distances.Last(); }
	FVector2D GetPosition(double Distance) const;
	/** @return How far along the road one of its points lies. */
	double GetDistanceOfPoint(int32 Point) const;
	/** @return Where the road goes at this distance from its start; soft in sharp corners. */
	FVector2D GetDirection(double Distance) const;
	/**
	 * @param OutPosition Receives the nearest place on the line.
	 * @param OutPoint Receives the number of the road point before that place.
	 * @return Distance to the middle of the road; very large for a road without a line.
	 */
	double FindNearest(const FVector2D& Place, FVector2D& OutPosition, int32& OutPoint) const;

private:
	void AddPiece(const TArray<FVector2D>& Points, int32 First);

	TArray<FVector2D> M_Positions;
	// From the start of the road to each position.
	TArray<double> M_Distances;
	// The road point before each position.
	TArray<int32> M_PointBefore;
};

namespace WorldBuilderRoads
{
	const FWorldBuilderRoad* Find(const TArray<FWorldBuilderRoad>& Roads, int32 Key);
	float GetDefaultWidthCm(EWorldBuilderRoadKind Kind);
	/** @return After how many widths the picture of the road repeats. */
	float GetRepeatInWidths(EWorldBuilderRoadKind Kind);

	/**
	 * @brief Makes the ground flat across a road and even along it, with soft banks on both sides.
	 * @param FirstVertexCm Where the first vertex of the terrain lies in the world.
	 * @param QuadSizeCm Distance between two vertices.
	 */
	void LevelGround(FWorldBuilderTerrainData& Terrain, const FWorldBuilderRoad& Road, const FVector2D& FirstVertexCm,
	                 double QuadSizeCm);
}
