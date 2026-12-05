// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTSVehicleNavFootprintGeometry.generated.h"

class UPrimitiveComponent;

/**
 * @brief A strip that a footprint leaves open so vehicles can drive out of (or into) a building: from a trained unit's
 * spawn point to its rally point, or from a harvester drop-off to the building's edge. World space, ground plane.
 */
USTRUCT()
struct FRTSNavKeepClearLane
{
	GENERATED_BODY()

	UPROPERTY()
	FVector2D Start = FVector2D::ZeroVector;

	UPROPERTY()
	FVector2D End = FVector2D::ZeroVector;

	// Half the open width. The vehicle navmeshes grow each blocked side by their agent radius (up to 200 cm), so the
	// lane must be wider than that for the heaviest vehicle to keep a corridor.
	UPROPERTY()
	float HalfWidth = 0.f;

	bool GetIsValid() const { return HalfWidth > 0.f && FVector2D::DistSquared(Start, End) > 1.f; }
};

/** One convex ground-plane polygon of a footprint with the height range it blocks. */
struct FRTSNavFootprintPiece
{
	TArray<FVector2D> Polygon;
	float MinZ = 0.f;
	float MaxZ = 0.f;
};

/** Settings for turning collision into footprint pieces. */
struct FRTSNavFootprintBuildSettings
{
	// Ground height under the owner; pieces always reach below it so they mark the navmesh surface.
	float GroundZ = 0.f;
	// Collision elements that start higher than this above the ground (overhangs, crane arms) are left out.
	float MaxBottomAboveGround = 300.f;
	// Grows every piece on the ground plane; vehicles steer at corners and their hulls are wider than their agent.
	float Padding = 0.f;
};

/**
 * @brief Pure ground-plane geometry for vehicle navigation footprints: collision to convex pieces, lanes cut out.
 * Shared by URTSVehicleNavFootprintComponent and its map test.
 */
namespace RTSVehicleNavFootprintGeometry
{
	/** @return Convex hull (counter-clockwise) of the points; fewer than 3 points when they are degenerate. */
	TArray<FVector2D> ComputeConvexHull(TArray<FVector2D> Points);

	/**
	 * @brief Keeps the part of a convex polygon on the side Dot(Normal, P) >= Offset.
	 * @param Polygon Convex polygon.
	 * @param Normal Normal of the dividing line, pointing into the kept side.
	 * @param Offset Dot(Normal, P) on the line.
	 * @return The clipped convex polygon; empty when nothing is kept.
	 */
	TArray<FVector2D> ClipToHalfPlane(const TArray<FVector2D>& Polygon, const FVector2D& Normal, double Offset);

	/**
	 * @brief Removes a lane from a piece; what is left is up to four convex pieces (both sides, behind, beyond).
	 * @param Piece Piece to cut.
	 * @param Lane Strip to leave open.
	 * @param OutPieces Receives the remaining pieces.
	 */
	void SubtractLane(const FRTSNavFootprintPiece& Piece, const FRTSNavKeepClearLane& Lane,
	                  TArray<FRTSNavFootprintPiece>& OutPieces);

	/**
	 * @brief Turns the simple collision of a component into convex pieces, one per element near the ground.
	 * Falls back to the component's local bounds when it has no simple collision.
	 * @param Component Collision source.
	 * @param Settings Ground height, height filter and padding.
	 * @param OutPieces Receives the pieces.
	 */
	void AppendComponentPieces(const UPrimitiveComponent& Component, const FRTSNavFootprintBuildSettings& Settings,
	                           TArray<FRTSNavFootprintPiece>& OutPieces);

	bool GetIsPointInsideConvexPolygon(const TArray<FVector2D>& Polygon, const FVector2D& Point);

	double GetPolygonArea(const TArray<FVector2D>& Polygon);
}
