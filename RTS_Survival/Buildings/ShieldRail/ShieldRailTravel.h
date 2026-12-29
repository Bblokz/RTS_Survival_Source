// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "ShieldRailTypes.h"

class FShieldRailNetwork;

/** @brief A place on the track. Ids change when the network does: look the place up again from its location then. */
struct FShieldRailSpot
{
	int32 StretchId = INDEX_NONE;
	double Distance = 0.0;

	bool GetIsValid() const { return StretchId != INDEX_NONE; }
	bool operator==(const FShieldRailSpot& Other) const = default;
};

/** @brief The way a car takes, as points about a metre apart with the bends through junctions rounded. */
struct FShieldRailWay
{
	FShieldRailSpot Goal;
	TArray<FVector> Points;
	// Along the way, for each point.
	TArray<double> Distances;
	// Where the car stops and drives back the way it came, to get round a corner that is too sharp.
	TArray<double> Turns;

	double GetLength() const { return Distances.IsEmpty() ? 0.0 : Distances.Last(); }
	FVector GetLocation(double Distance) const;
	/** @return How near the way comes to a point from a distance on. */
	double GetGapTo(const FVector& Point, double FromDistance) const;
	/** @return Where the car next has to stop: where it drives back, or at the end. */
	double GetNextStop(double Distance) const;
	/** @return Two points of the way, for the front and the back wheels, without looking past a place where it drives back. */
	TPair<FVector, FVector> GetWheels(double Distance, double HalfWheelBase) const;
};

/**
 * Finds ways for cranes and guns over built track that is not cut. Cars drive both ways and never turn round on the spot: for a
 * sharp corner, such as out of a siding, they drive on past the switch, stop, and go back.
 */
namespace ShieldRailTravel
{
	/**
	 * @brief Finds the place on built, whole track nearest to a point.
	 * @param Network The track.
	 * @param Point On the ground.
	 * @param bWithExit Also the track in the hall of the HQ, where cars start but never go.
	 * @param KeptFree Areas in which no place is wanted, such as the spurs of the guns.
	 * @return Not valid without any track.
	 */
	FShieldRailSpot FindNearestSpot(const FShieldRailNetwork& Network, const FVector2D& Point, bool bWithExit = true,
		const TArray<FShieldRailObstacle>& KeptFree = {});
	bool GetIsKeptFree(const TArray<FShieldRailObstacle>& Areas, const FVector2D& Point);
	FVector GetLocation(const FShieldRailNetwork& Network, const FShieldRailSpot& Spot);
	/** @return Where a car stands at a valid spot: level, in the direction of the track. */
	FTransform GetPlace(const FShieldRailNetwork& Network, const FShieldRailSpot& Spot);
	/** @return Places along all built track that is not cut, about so far apart, and none close to a junction. */
	TArray<FShieldRailSpot> GetParkingSpots(
		const FShieldRailNetwork& Network, double Spacing, const TArray<FShieldRailObstacle>& KeptFree = {});

	/**
	 * @brief Finds the shortest way between two places.
	 * @param Network The track.
	 * @param From Where the car stands.
	 * @param Goal Where it has to go.
	 * @param OutRoute The way.
	 * @return False when cuts or missing track leave no way.
	 */
	bool FindRoute(
		const FShieldRailNetwork& Network, const FShieldRailSpot& From, const FShieldRailSpot& Goal,
		FShieldRailWay& OutRoute);
}
