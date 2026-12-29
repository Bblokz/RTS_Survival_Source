// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

struct FVelbertState;

/**
 * @brief The road of the inspection column. Only its first vehicle climbs the lie: the way up is also the way down, so a
 * whole file would meet itself on the ramp. The others wait on the road before the junction and follow when it is back.
 */
struct RTS_SURVIVAL_API FVelbertColumnPlan
{
	// With the climb: for the first vehicle.
	TArray<FVector> Long;
	// Without it: for all others.
	TArray<FVector> Short;
	// Points of the long way: where it looks, and the first one back on the road.
	int32 Look = INDEX_NONE;
	int32 Rejoin = INDEX_NONE;
	// Point of both ways where the others wait.
	int32 Wait = INDEX_NONE;
	// Last point that both ways share; the climb begins behind it. The wait can lie before it.
	int32 Junction = INDEX_NONE;

	bool GetHasClimb() const { return Look != INDEX_NONE; }
};

/** Where one vehicle of the column is on its way. */
struct FVelbertColumnWay
{
	bool bIsLong = false;
	int32 Next = 0;
};

/** @brief Decisions of the inspection column without a world, so tests can run them. */
namespace VelbertColumnRules
{
	/**
	 * @brief Finds in the road of the layout where the column looks and where the others wait.
	 * @param LieMiddle The look point is the point of the road nearest to it.
	 */
	RTS_SURVIVAL_API FVelbertColumnPlan MakePlan(const TArray<FVector>& Road, const FVector& LieMiddle);

	/**
	 * @brief Puts the wait farther back along the road, so that the column does not stand beside a fight for the howitzers.
	 * @param Guns Place of the howitzers. @param FromGunsCm The least distance of the wait from it.
	 */
	RTS_SURVIVAL_API void MoveWaitBack(FVelbertColumnPlan& Plan, const FVector& Guns, double FromGunsCm);

	/**
	 * @return True when a place that the player chose for his guns or grenades lies at a vehicle of the column, so that a hit there was his act.
	 * @param SplashCm How far the shells of the unit reach from where they burst; 0 for weapons without a blast.
	 */
	RTS_SURVIVAL_API bool GetIsAimedAtColumn(const FVector& Place, const TArray<FVector>& Vehicles, double SplashCm);

	/** @return True when a strike that the player aimed along this line comes down on the road or beside it. */
	RTS_SURVIVAL_API bool GetIsStrikeOnRoad(const FVector& LineStart, const FVector& LineEnd, const TArray<FVector>& Road, double ReachCm);

	/** @return The shortest way out: nobody climbs any more, who is up there turns round. */
	RTS_SURVIVAL_API FVelbertColumnWay GetFleeWay(const FVelbertColumnPlan& Plan, const FVelbertColumnWay& Way);

	/** @return True while the first vehicle is between the junction and the lie: it is not in front of the others then. */
	RTS_SURVIVAL_API bool GetIsUp(const FVelbertColumnPlan& Plan, const FVelbertColumnWay& Way);

	/** @return Distance on the ground to the nearest piece of the road. */
	RTS_SURVIVAL_API double GetDistanceToRoad(const FVector& Place, const TArray<FVector>& Road);

	/**
	 * @brief The strip along the road that is drawn for the player.
	 * @param StripCm A unit this close to the road can be seen.
	 * @param LookCm But only from a vehicle that is this near.
	 */
	RTS_SURVIVAL_API bool GetIsInSight(const FVector& Unit, const TArray<FVector>& Road, const FVector& Vehicle,
	                                   double StripCm, double LookCm);

	/**
	 * @brief The strip lies on the ground from the announcement on: the only way down from the third hill is the road of the column, so an army up there
	 * needs the whole warning to step aside. The film of the arrival lights it up at its own second.
	 * @param Film The film that runs now, or none.
	 */
	RTS_SURVIVAL_API bool GetIsStripShown(const FVelbertState& State, FName Film, float FilmSeconds);

	/** @return True when a vehicle must stand behind the one in front; it starts later than it stops, so it does not jerk. */
	RTS_SURVIVAL_API bool GetMustStand(bool bStandsNow, double ToNextVehicle, double GapCm);

	/** @return The place this far before the end of a way. @param OutNext The point it drives to from there. */
	RTS_SURVIVAL_API FVector GetPlaceBeforeEnd(const TArray<FVector>& Way, double Cm, int32& OutNext);
}
