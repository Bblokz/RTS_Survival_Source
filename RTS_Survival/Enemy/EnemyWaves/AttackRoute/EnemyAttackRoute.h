// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

class AActor;

namespace EnemyAttackRouteConstants
{
	// Path queries over about 600 m fail on the navmesh search-node limit on the big mission maps: go in legs.
	constexpr float DefaultMaxLegLength = 25000.f;
	// Mission attack groups regroup this far short of the target before the last push.
	constexpr float DefaultStagingDistance = 7000.f;
}

/**
 * @brief Builds attack-move routes for mission waves that must cross a whole map (alarm responses, Reichstag waves,
 * air-landed patrols) and finds the player HQ they go for. Each leg point is projected onto the navmesh and checked
 * for a full (non-partial) path from the previous point; a point on a nav island is nudged sideways first.
 */
class FEnemyAttackRoute
{
public:
	/**
	 * @brief Splits From -> To into legs so no single move needs a path longer than the navmesh search limit.
	 * @param WorldContext Any object in the mission world.
	 * @param From Where the group stands now.
	 * @param To The target (the player HQ); always the last point.
	 * @param MaxLegLength Longest straight leg (cm).
	 * @param StagingDistanceBeforeTarget Adds a regroup point this far short of the target; 0 adds none.
	 * @return The waypoints, To included; never empty.
	 */
	static TArray<FVector> BuildLeggedRoute(const UObject* WorldContext, const FVector& From, const FVector& To,
	                                        const float MaxLegLength = EnemyAttackRouteConstants::DefaultMaxLegLength,
	                                        const float StagingDistanceBeforeTarget =
		                                        EnemyAttackRouteConstants::DefaultStagingDistance);

	/**
	 * @brief Use a hostile base in matches and retain the controller and world fallback in solo.
	 * @param Wave Sequence number for alternating bases.
	 * @param Attacker Requesting AI, or the mission enemy by default.
	 * @param WorldContext Any object in the mission world.
	 * @param OutLocation Set to the HQ's location when found.
	 * @return False when the player has no HQ.
	 */
	static bool FindPlayerHQLocation(const UObject* WorldContext, FVector& OutLocation,
		int32 Wave = 0, int32 Attacker = INDEX_NONE);

	/** @brief Keep independent threat directions when bases lie on opposite sides.
	 * @param Context Mission world.
	 * @param Player Defending or attacking AI.
	 * @param Visit Receives each eligible base location once.
	 */
	static void ForEachHostileHQ(const UObject* Context, int32 Player, TFunctionRef<void(const FVector&)> Visit);

private:
	friend struct FCoopRouteWork;
	/**
	 * @brief Picks Desired or a sideways nudge of it that is open ground (every navmesh close by) with a full path from
	 * Previous for every unit size, and on to OnwardTarget when given (a regroup point must lead on to the HQ).
	 * @param WorldContext Any object in the mission world.
	 * @param Previous The route point before this one.
	 * @param Desired Where the point should be.
	 * @param OutPoint The point picked.
	 * @param OnwardTarget Optional point the picked one must also lead on to.
	 * @return False when nothing near Desired is on the navmesh at all.
	 */
	static bool ProjectLegPoint(const UObject* WorldContext, const FVector& Previous, const FVector& Desired,
	                            FVector& OutPoint, const FVector* OnwardTarget = nullptr);
	static bool ProjectOntoNavigation(const UObject* WorldContext, const FVector& Point, const FVector& Extent,
	                                  FVector& OutProjected);
	static bool GetIsOpenGround(const UObject* WorldContext, const FVector& Point);
	/** @return True when the formation's slots (three wide, rows up to 30 m behind Point) are all open ground. */
	static bool GetHasRoomForFormation(const UObject* WorldContext, const FVector& Point, const FVector& Forward);
	static bool GetHasFullPath(const UObject* WorldContext, const FVector& Start, const FVector& End);
};
