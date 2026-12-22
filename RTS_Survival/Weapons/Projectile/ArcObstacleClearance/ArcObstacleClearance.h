// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

/** A solved ballistic arc: where it leaves, how fast, under which gravity and how long until it lands. */
struct FArcObstacleBallisticArc
{
	FVector LaunchLocation = FVector::ZeroVector;
	FVector LaunchVelocity = FVector::ZeroVector;
	float Gravity = 0.f;
	float TimeToTarget = 0.f;
};

#if RTS_WITH_MAP_TESTS
/** How the arcs that asked to clear obstacles went since the level started; read by the field kit tests. */
struct FArcObstacleClearanceStats
{
	int32 ArcsChecked = 0;
	// The arc at the weapon's own apex would have hit a wall or building.
	int32 ArcsBlockedAtDefaultApex = 0;
	// Of those, raised until clear.
	int32 ArcsRaisedClear = 0;
	// Still blocked at the steepest allowed arc; fired anyway.
	int32 ArcsStillBlocked = 0;
	FString LastBlocker;
};
#endif

/**
 * @brief Lets arched weapons that opt in (FArchProjectileSettings::bRaiseArcOverObstacles) lob over walls the way the
 * squad grenades do (AGrenadeActor::RaiseArcOverObstacles): AProjectile::SetupArcedLaunch traces the solved arc and
 * raises its apex in steps until the path is clear or as steep as an 80 degree launch.
 */
namespace ArcObstacleClearance
{
	// The arc's apex is raised in steps up to this launch angle's height (the squad grenade's limit).
	constexpr float MaxLobPitchDegrees = 80.f;
	constexpr float RaiseFactor = 1.2f;
	constexpr int32 MaxRaiseSteps = 10;
	// The apex rises at least this much a step, so a low arc does not creep up in tiny steps.
	constexpr float MinRaiseStepCm = 100.f;

	/** @return Highest apex above the higher end of the arc that the clearance raise may use. */
	float GetMaxApexAboveHighestEnd(float HorizontalDistance);

	/**
	 * @brief Samples the arc between just after the muzzle and just before the impact: the gunner's own vehicle and
	 * the ground at the target are not cover. Soldiers and vehicles on the path are skipped, as for squad grenades.
	 * @param World World to trace in.
	 * @param Arc The solved arc.
	 * @param TraceChannel The channel the projectile itself flies on.
	 * @param QueryParams The projectile's own query params (its ignored actors).
	 * @param OutBlocker Name of what blocked the arc, when blocked.
	 * @return True when a wall, building or other static cover lies on the arc.
	 */
	bool GetIsArcBlocked(const UWorld& World, const FArcObstacleBallisticArc& Arc, ECollisionChannel TraceChannel,
	                     const FCollisionQueryParams& QueryParams, FString& OutBlocker);

#if RTS_WITH_MAP_TESTS
	FArcObstacleClearanceStats& GetMutableStats();
	const FArcObstacleClearanceStats& GetStats();
	void ResetStats();
#endif
}
