// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

class FShieldRailNetwork;
struct FShieldRailOre;
struct FShieldRailSpot;

/** @brief What the preview of a bucket wheel cart shows: where it may stand on the track, and the ore that it can dig from there. */
struct FShieldRailWheelReachView
{
	TArray<FTransform> Places;
	TArray<FVector> Ore;
};

/**
 * Where a bucket wheel cart can dig, for the preview while track is laid. A cart does not dig from all of the track: it stops
 * only at the places that the traffic picks, and never near a junction or on a passing track.
 */
namespace ShieldRailWheelReach
{
	// As many as the material has parameters for; see Source/Tools/ShieldRail/build_wheel_reach_material.py.
	constexpr int32 MostPlaces = 32;
	constexpr int32 MostOre = 16;
	// Of the fan of ground on each side of the track, in degrees: as far as the house turns, less its swing while it digs.
	constexpr double HalfAngle = 39.0;

	/**
	 * @param Side 1 for the +Y side of the car, -1 for the other. They are no mirror images: the wheel hangs beside its boom.
	 * @return The middle of the fan there, in degrees from the direction of the car.
	 */
	double GetFanYaw(double Side);
	double GetNearest();
	double GetFarthest();
	/** @return The point that the house of a cart turns about. */
	FVector2D GetPivot(const FTransform& Place);

	/**
	 * @brief The shape of the reach from one place, the same as in the material of the preview.
	 * @return Negative inside the two fans beside the track.
	 */
	double GetDistance(const FTransform& Place, const FVector2D& Point);

	/** @return The track as it will be: what is planned or under construction counts as built. Cuts stay. */
	FShieldRailNetwork MakeFinished(const FShieldRailNetwork& Network);

	/**
	 * @brief Picks the places to show: only those on the new track, so that the player sees what it adds; without new track those
	 * near a point.
	 * @param Spots Of the network.
	 * @param NewTrackId INDEX_NONE without new track.
	 * @param Near Where the player looks.
	 */
	TArray<FTransform> PickPlaces(
		const FShieldRailNetwork& Network, const TArray<FShieldRailSpot>& Spots, int32 NewTrackId, const FVector2D& Near);

	/** @return The ore that a cart can dig at from any of the places, the nearest to a point first. */
	TArray<FVector> FindOre(
		const TArray<FTransform>& Places, const TArray<FShieldRailOre>& Ore, const FVector2D& Near);
}
