// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

struct FEnemyPlacementUnit;
struct FVelbertFighterNumbers;
struct FVelbertState;
struct FVelbertUnits;
enum class EVelbertPlace : uint8;
enum class EVelbertPostFit : uint8;

/** How far one marching unit got. */
struct FVelbertProgress
{
	// Shortest way that was ever left; negative = not measured yet.
	double BestRemaining = -1.0;
	float SecondsWithout = 0.f;
	int32 OrdersWithout = 0;
};

enum class EVelbertStuckAction : uint8
{
	None,
	OrderAgain,
	Remove
};

/**
 * @brief Decisions of Shield without a world, so tests can run them: how many units come, where they go next and when a
 * unit is stuck.
 */
namespace VelbertEnemyRules
{
	/**
	 * @brief Times the units of a list. The whole list is rounded, not each entry, so six single units times 1.5 are nine.
	 * @return The scaled list in the same order; every kind of unit of the base keeps at least one.
	 */
	RTS_SURVIVAL_API TArray<FEnemyPlacementUnit> ScaleUnits(const TArray<FEnemyPlacementUnit>& Units, float Factor);

	/** @return Every Parts-th unit of the list from Part on, so each part gets some of every kind. */
	RTS_SURVIVAL_API TArray<FEnemyPlacementUnit> TakePart(const TArray<FEnemyPlacementUnit>& Units, int32 Part, int32 Parts);

	/**
	 * @brief The unit list of one attack on a lie.
	 * @param Number 1 = the main attack, every later one is small.
	 * @return Null when the data has no such list.
	 */
	RTS_SURVIVAL_API const FVelbertUnits* FindAttack(const TArray<FVelbertUnits>& Attacks, const TArray<FVelbertUnits>& SmallAttacks,
	                                                 int32 Lie, int32 Number);

	/** @return Where attackers go whose lie fell: the lie of the new stage, the workshop, or None = off the map. */
	RTS_SURVIVAL_API EVelbertPlace GetNextGoal(const FVelbertState& State);

	/** @return How many reserves of the division must have been sent by now; none once the time is over. */
	RTS_SURVIVAL_API int32 CountReservesDue(float HoldSeconds, float HoldLeft, float AgainSeconds);

	/**
	 * @brief Where a force can come onto the map unseen. The fog hides it from a camera, so only units rule a start out; of
	 * two hidden starts the one without the camera is better.
	 * @return The start, or INDEX_NONE when units of the player are near all of them.
	 */
	RTS_SURVIVAL_API int32 FindHiddenStart(const TArray<FVector>& Starts, const TArray<FVector>& Units, const TArray<FVector>& Cameras,
	                                       double HiddenCm);

	/** @return The start whose nearest unit of the player is farthest away. */
	RTS_SURVIVAL_API int32 FindFarthestStart(const TArray<FVector>& Starts, const TArray<FVector>& Units);

	/**
	 * @brief Cuts the part off a path that a force has already driven, for a checkpoint in the middle of an attack.
	 * @param LeastLeft This much of the way stays, so that nobody appears in front of the player's guns.
	 */
	RTS_SURVIVAL_API TArray<FVector> CutPath(const TArray<FVector>& Path, double DrivenCm, double LeastLeft);

	/**
	 * @brief Watches one marching unit. Call it once per step while the unit is on its way.
	 * @param InOutProgress Memory of the unit.
	 * @param Remaining Way that is left in cm.
	 * @param Seconds Since the last call.
	 * @param bIsBusy True while the unit fights: standing still is no fault then.
	 */
	RTS_SURVIVAL_API EVelbertStuckAction WatchProgress(FVelbertProgress& InOutProgress, double Remaining, float Seconds,
	                                                   bool bIsBusy, const FVelbertFighterNumbers& Numbers);

	/** @return The way in cm from a place over the path points from Next to the end. */
	RTS_SURVIVAL_API double GetRemaining(const FVector& From, const TArray<FVector>& Path, int32 Next);

	/**
	 * @return Index of the place that is nearest to all the others together, INDEX_NONE without places. One soldier far away
	 * moves the average of a squad to a place where nobody stands; he does not move this.
	 */
	RTS_SURVIVAL_API int32 FindMostCentral(const TArray<FVector>& Places);

	/** @return Offset of unit Index of Count in a circle; no two units share a place. */
	RTS_SURVIVAL_API FVector GetSpread(int32 Index, int32 Count, double Radius);

	/** @return Which kind of post a unit needs. */
	RTS_SURVIVAL_API EVelbertPostFit GetFit(const FEnemyPlacementUnit& Unit);

	/**
	 * @brief Every unit takes the first free post of its kind.
	 * @return Per unit the index of its post, INDEX_NONE when no post of its kind is left.
	 */
	RTS_SURVIVAL_API TArray<int32> TakePosts(const TArray<EVelbertPostFit>& Posts, const TArray<EVelbertPostFit>& Units);
}
