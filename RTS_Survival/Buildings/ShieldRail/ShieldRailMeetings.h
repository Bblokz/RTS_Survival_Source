// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "ShieldRailTravel.h"

/** @brief A car as the traffic sees it: where it is and how it goes on. */
struct FShieldRailMover
{
	FVector Location = FVector::ZeroVector;
	// Only of use while it drives.
	FShieldRailWay Way;
	double Distance = 0.0;
	double Speed = 500.0;
	bool bIsDriving = false;
	// From its middle to its back end; for the armoured train from its front.
	double LengthBehind = 500.0;

	double GetLeft() const { return bIsDriving ? FMath::Max(0.0, Way.GetLength() - Distance) : 0.0; }
	FVector GetLocationAfter(double Seconds) const;
	/** @return Where it stops, when that is within this time; unset for a car that stands or has farther to go. */
	TOptional<FVector> GetStopWithin(double Seconds) const;
};

/** @brief A place off the way of another car, and how to get there. */
struct FShieldRailWaitingPlace
{
	FVector Location = FVector::ZeroVector;
	FShieldRailWay Way;
	double Seconds = 0.0;
};

/**
 * Lets cars that would meet head-on pass each other: one waits on a passing bay, or on any other track that is off the way of
 * the other, and that one lets it in first. Plain functions, so that tests can drive cars without a world.
 */
namespace ShieldRailMeetings
{
	// Middle to middle, on the same track.
	constexpr double SafeDistance = 1050.0;

	/**
	 * @return Whether two cars get in each other's way for good: they come towards each other on the same track, or one
	 * stands on track that the other has to go over. Cars that follow each other do not.
	 */
	bool GetWillMeet(const FShieldRailMover& First, const FShieldRailMover& Second);

	/** So many ways a car tries that sees another one come. */
	inline constexpr int32 DefaultRouteCount = 8;

	/**
	 * @brief Finds the nearest place where a car can let another one by.
	 * @param Network The track.
	 * @param Waiter The car that gets out of the way.
	 * @param Passer The car that drives on.
	 * @param Taken Where other cars stand or are going to wait.
	 * @param OutPlace The place.
	 * @param UnderWay Cars that are on their way to a waiting place themselves: the way to the place does not cross theirs.
	 * @param LargestRouteCount How many ways it tries, the nearest places first.
	 * @return False when every place is out of reach, taken or too near to the way of the passer.
	 */
	bool FindWaitingPlace(
		const FShieldRailNetwork& Network, const FShieldRailMover& Waiter, const FShieldRailMover& Passer,
		const TArray<FVector>& Taken, FShieldRailWaitingPlace& OutPlace, const TArray<FShieldRailMover>& UnderWay = {},
		int32 LargestRouteCount = DefaultRouteCount);

	/** @return Whether a whole car at a place is clear of the way that another one still has to go. */
	bool GetIsClearOf(const FShieldRailNetwork& Network, const FVector& Place, const FShieldRailMover& Passer);

	/** @return Whether a car has to stop now, because the one that makes way for it is not in yet and needs the room. */
	bool GetMustLetIn(const FShieldRailMover& Passer, const FShieldRailMover& Waiter);

	/**
	 * @brief Finds where a car goes that stands in the way and has no waiting place, also on the other side of the passer.
	 * @param Network The track.
	 * @param Spots Places to choose from.
	 * @param From Where the car stands.
	 * @param Passer The car that has to get by.
	 * @return The nearest place off the whole way of the passer, or else off the rest of its way; unset without one.
	 */
	TOptional<FVector> FindRefuge(
		const FShieldRailNetwork& Network, const TArray<FShieldRailSpot>& Spots, const FVector& From,
		const FShieldRailMover& Passer);

	/** @return Whether a car that made way can go back to its place: the other one is past it, or has arrived. */
	bool GetIsPast(const FShieldRailMover& Passer, const FVector& Place);

	/** @return Whether a car that waits can go on along this way without meeting the other one. */
	bool GetCanGoOn(const FShieldRailMover& Onward, const FShieldRailMover& Passer);
}
