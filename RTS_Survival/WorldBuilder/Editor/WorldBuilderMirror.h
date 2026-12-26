// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"

enum class EWorldBuilderMapType : uint8;
struct FWorldBuilderDocument;
struct FWorldBuilderEdit;
struct FWorldBuilderStart;
struct FWorldBuilderTerrainData;

/** How the rest of the map follows from the part that is copied. */
enum class EWorldBuilderMirrorWay : uint8
{
	// Half of the map, turned by half a circle around the middle.
	Turn,
	// Half of the map, as in a mirror.
	Flip,
	// A quarter of the map, turned three times.
	TurnFour,
	// A quarter of the map, as in two mirrors.
	FlipFour
};

/** The part of the map that is copied, by where it lies from the middle. North is up on the minimap. */
enum class EWorldBuilderMirrorSide : uint8
{
	North,
	NorthEast,
	East,
	SouthEast,
	South,
	SouthWest,
	West,
	NorthWest
};

struct FWorldBuilderMirrorOptions
{
	/** @return The usual options: a skirmish map becomes fair for all sides, the other kinds keep starts and enemies. */
	static FWorldBuilderMirrorOptions MakeFor(EWorldBuilderMapType Type);

	EWorldBuilderMirrorWay Way = EWorldBuilderMirrorWay::Turn;
	EWorldBuilderMirrorSide Side = EWorldBuilderMirrorSide::South;
	bool bHeights = true;
	bool bPaint = true;
	// Objects and roads.
	bool bObjects = true;
	// Squares of local fog.
	bool bFog = true;
	// The lights that the player placed; the sun is the same everywhere.
	bool bLamps = true;
	bool bStarts = true;
	// Enemy forces and points.
	bool bForces = false;
	// Takes away what stands outside the copied part first; only the kinds that are copied.
	bool bClearRest = true;
	// Width of the strip along the seam where both sides blend into each other.
	float SeamM = 6.f;

	bool operator==(const FWorldBuilderMirrorOptions& Other) const = default;
};

/** One copy of the source part: a turn or a flip around the middle of the map. */
struct FWorldBuilderMirrorMap
{
	// Where a step to the north and a step to the east go; X is north, as in the world.
	FIntPoint North = FIntPoint(1, 0);
	FIntPoint East = FIntPoint(0, 1);

	FIntPoint Apply(const FIntPoint& Point) const { return North * Point.X + East * Point.Y; }
	FVector2D Apply(const FVector2D& Point) const { return FVector2D(North) * Point.X + FVector2D(East) * Point.Y; }
	bool GetIsFlip() const { return North.X * East.Y - North.Y * East.X < 0; }
	float ApplyToYaw(float Yaw) const;
};

/** Makes the sides of a map equal by copying one part of it onto the others. */
namespace WorldBuilderMirror
{
	inline constexpr float MaxSeamM = 30.f;

	// Middle of an object's footprint from its pivot, at scale 1 and without rotation.
	using FGetMiddle = TFunctionRef<FVector2D(FName CatalogId)>;

	// Closer than this to the seam counts as on it; two equal things this close are the same one.
	inline constexpr double SamePlaceCm = 10.0;

	// Copies of single things on another part of the map. They have no key of their own yet.

	/** @return The middle of the ground that an object covers; the pivot of some objects lies at their side. */
	FVector2D GetFootMiddle(const FWorldBuilderObject& Object, FGetMiddle GetMiddle);
	/** The copy of a unit belongs to the player that begins where the mirrored start of its owner is. */
	FWorldBuilderObject CopyObject(const FWorldBuilderMapHeader& Header, const FWorldBuilderObject& Source,
	                               const FWorldBuilderMirrorMap& Map, FGetMiddle GetMiddle);
	/** The name stays, so the caller has to give the copy another one. */
	FWorldBuilderPoint CopyPoint(const FWorldBuilderMapHeader& Header, const FWorldBuilderPoint& Source,
	                             const FWorldBuilderMirrorMap& Map);
	/** @param FindPointCopy Gives the key of the point that stands for a point there, or INDEX_NONE. */
	FWorldBuilderGroup CopyGroup(const FWorldBuilderMapHeader& Header, const FWorldBuilderGroup& Source,
	                             const FWorldBuilderMirrorMap& Map, TFunctionRef<int32(int32 PointKey)> FindPointCopy);
	/** @return The parts of a road on the source side and their copies; the first part keeps the key of the road. */
	TArray<FWorldBuilderRoad> MirrorRoad(const FWorldBuilderMirrorOptions& Options, const FWorldBuilderMapHeader& Header,
	                                     const FWorldBuilderRoad& Road, TFunctionRef<int32()> TakeKey);

	/** @return Whether two roads of the same kind run through the same points, in either direction. */
	bool GetIsSameRoad(const FWorldBuilderRoad& One, const FWorldBuilderRoad& Other);
	/** @return How much two points at one place differ, in cm of their size; a point and a region around it differ the most. */
	double GetPointDifference(const FWorldBuilderPoint& One, const FWorldBuilderPoint& Other);
	/** @return Whether two forces do the same at the same places; the direction they look in and their player do not count. */
	bool GetIsSameForce(const FWorldBuilderGroup& One, const FWorldBuilderGroup& Other);
	/** @return Index of the nearest start within this distance, or INDEX_NONE. */
	int32 FindStart(const TArray<FWorldBuilderStart>& Starts, const FVector2D& Position, double WithinCm);

	/** @return All copies; the first one is the source part itself. */
	TArray<FWorldBuilderMirrorMap> GetMaps(const FWorldBuilderMirrorOptions& Options);
	/** @return How far a place is inside the source part; negative outside. */
	double GetDepth(const FWorldBuilderMirrorOptions& Options, const FVector2D& Position);
	/** @return Which part holds a place, among the parts that these options copy onto each other; on a seam the chosen one. */
	EWorldBuilderMirrorSide FindSide(const FWorldBuilderMirrorOptions& Options, const FVector2D& Place);
	/** @return The directions of the lines between the parts; each runs through the middle of the map, both ways. */
	TArray<FVector2D> GetSeams(const FWorldBuilderMirrorOptions& Options);
	/** @return The vertices that a copy puts in the place of these. */
	FIntRect GetMirroredRect(const FWorldBuilderMirrorMap& Map, const FIntRect& Rect, const FIntPoint& VertexCount);
	/** @return The corners of the source part of a map that reaches from -1 to 1. */
	TArray<FVector2D> GetSourceShape(const FWorldBuilderMirrorOptions& Options);

	/** @return Why the map cannot be mirrored like this, for the player; empty when it can. */
	FText FindProblem(const FWorldBuilderDocument& Document, const FWorldBuilderMirrorOptions& Options, FGetMiddle GetMiddle);

	/** @return The start positions that the mirrored map would have. */
	TArray<FWorldBuilderStart> FindStarts(const FWorldBuilderDocument& Document, const FWorldBuilderMirrorOptions& Options);

	void MirrorTerrain(const FWorldBuilderMirrorOptions& Options, float QuadSizeCm, FWorldBuilderTerrainData& Terrain);

	/**
	 * @brief Mirrors the objects, roads, local fog, start positions, enemy forces and points; call FindProblem first.
	 * @param OutEdit Receives the changes for undo.
	 */
	void MirrorContent(const FWorldBuilderMirrorOptions& Options, FGetMiddle GetMiddle, FWorldBuilderDocument& Document,
	                   FWorldBuilderEdit& OutEdit);
}
