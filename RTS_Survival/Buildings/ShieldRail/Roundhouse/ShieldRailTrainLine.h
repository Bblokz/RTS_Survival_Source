// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailTravel.h"

/** @brief The line an armoured train drives along: points on the rails themselves, also in the bends of the junctions. */
struct FShieldRailTrainLine
{
	TArray<FVector> Points;
	// Along the line, for each point.
	TArray<double> Distances;
	// Where it runs over the bend of a junction; a new way can only start behind one.
	TArray<FVector2D> Bends;

	double GetLength() const { return Distances.IsEmpty() ? 0.0 : Distances.Last(); }
	FVector GetLocation(double Distance) const;
	FVector2D GetDirection(double Distance) const;
	/** @return The distance itself, or the end of the junction bend it lies in. */
	double GetPlanStart(double Distance) const;
	/** @return The distance itself, or the start of the junction bend it lies in. */
	double GetBendStart(double Distance) const;
	/** @return Whether the line comes this near to a point between two distances. */
	bool GetPassesNear(const FVector2D& Point, double Reach, double From, double To) const;

	void AddPoint(const FVector& Point);
	/** Adds a line that starts where this one ends. */
	void Append(const FShieldRailTrainLine& Next);
	void CutAfter(double Distance);
	/** Everything behind is forgotten and the distances start again at zero. */
	void CutBefore(double Distance);
	FShieldRailTrainLine GetReversed() const;
};

/** @brief A place on the track and the way a train faces there. */
struct FShieldRailHeading
{
	FShieldRailSpot Spot;
	// Towards the end of the stretch.
	bool bForward = true;

	bool GetIsValid() const { return Spot.GetIsValid(); }
};

/** @brief What a patrol found: a round trip, or as far as the track goes. */
struct FShieldRailLap
{
	FShieldRailTrainLine Line;
	// Length of one round; zero when the track does not close.
	double LapLength = 0.0;
	bool bIsStoppedByCut = false;

	bool GetIsClosed() const { return LapLength > 0.0; }
};

/** @brief Which track a train may use besides loops, links and track that was laid by hand. */
struct FShieldRailTrainAccess
{
	// The two ways into its own roundhouse.
	TArray<int32> OwnTrackIds;
};

/**
 * Ways for a train. It keeps its direction on a way: it never turns round and never goes back over a switch by itself. Unlike
 * the single cars it follows the drawn rails exactly, because its wagons would show every difference.
 */
namespace ShieldRailTrainRoutes
{
	/** @return The open track under a point that runs in a direction; not valid when there is none near. */
	FShieldRailHeading FindHeading(
		const FShieldRailNetwork& Network, const FVector2D& Point, const FVector2D& Direction,
		const FShieldRailTrainAccess& Access);

	/**
	 * @brief Finds the shortest way that goes on in the direction the train faces.
	 * @param Network The track.
	 * @param From The front of the train and where it faces.
	 * @param Goal Where the front has to stop.
	 * @param Access Which track it may use.
	 * @param OutLine The way.
	 * @return False when there is none without turning round.
	 */
	bool FindWay(
		const FShieldRailNetwork& Network, const FShieldRailHeading& From, const FShieldRailSpot& Goal,
		const FShieldRailTrainAccess& Access, FShieldRailTrainLine& OutLine);

	/**
	 * @brief Follows the outside of the loop from a place on, once round or up to where the track ends or is cut.
	 * Where the loop has a gap it takes other track too.
	 * @param Network The track.
	 * @param From The front of the train and where it faces.
	 * @param Access Which track it may use.
	 * @param StopBeforeCut How far before a cut the line ends.
	 */
	FShieldRailLap FindLap(
		const FShieldRailNetwork& Network, const FShieldRailHeading& From, const FShieldRailTrainAccess& Access,
		double StopBeforeCut);

	/** @return False where the track under a point is cut; true where there is no track at all. */
	bool GetIsWhole(const FShieldRailNetwork& Network, const FVector2D& Point);
}
