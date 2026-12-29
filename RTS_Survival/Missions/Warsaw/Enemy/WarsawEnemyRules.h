// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

struct FEnemyPlacementUnit;
struct FWarsawFighterNumbers;
struct FWarsawState;
enum class EWarsawPostFit : uint8;

/** How far one marching unit got. */
struct FWarsawProgress
{
	// Shortest way that was ever left; negative = not measured yet.
	double BestRemaining = -1.0;
	float SecondsWithout = 0.f;
	int32 OrdersWithout = 0;
};

/**
 * @brief The battery opens fire for the first time only some seconds after the advisor has told where its shells come from.
 * When nobody can tell it (no such line, or somebody else talks on and on) it waits no longer than LongestWait.
 */
struct RTS_SURVIVAL_API FWarsawBatteryWarning
{
public:
	/**
	 * @param Now World seconds; call it every step until it answers true, then it stays true.
	 * @param bHasTarget The battery would open fire now.
	 * @param ToldAt When the line began, if it has.
	 * @param bIsSpeaking Anybody speaks.
	 */
	bool Step(double Now, bool bHasTarget, const TOptional<double>& ToldAt, bool bIsSpeaking);
	bool GetMayFire() const { return bM_MayFire; }

private:
	TOptional<double> M_WantedAt;
	TOptional<double> M_QuietSince;
	bool bM_MayFire = false;
};

enum class EWarsawStuckAction : uint8
{
	None,
	OrderAgain,
	Remove
};

/**
 * @brief Decisions of the Harvest without a world, so tests can run them: how many units come, when a unit is stuck and
 * where the Citadel battery may fire.
 */
namespace WarsawEnemyRules
{
	/**
	 * @brief Times the units of a list. The whole list is rounded, not each entry, so six single units times 1.5 are nine.
	 * @return The scaled list in the same order; every kind of unit of the base keeps at least one.
	 */
	RTS_SURVIVAL_API TArray<FEnemyPlacementUnit> ScaleUnits(const TArray<FEnemyPlacementUnit>& Units, float Factor);

	/**
	 * @brief Watches one marching unit. Call it once per step while the unit is on its way.
	 * @param InOutProgress Memory of the unit.
	 * @param Remaining Way that is left in cm.
	 * @param Seconds Since the last call.
	 * @param bIsBusy True while the unit fights: standing still is no fault then.
	 */
	RTS_SURVIVAL_API EWarsawStuckAction WatchProgress(FWarsawProgress& InOutProgress, double Remaining, float Seconds,
	                                                  bool bIsBusy, const FWarsawFighterNumbers& Numbers);

	/** @return The way in cm from a place over the path points from Next to the end. */
	RTS_SURVIVAL_API double GetRemaining(const FVector& From, const TArray<FVector>& Path, int32 Next);

	/** @return Offset of unit Index of Count in a circle; no two units share a place. */
	RTS_SURVIVAL_API FVector GetSpread(int32 Index, int32 Count, double Radius);

	/** @return Which kind of post a unit needs. */
	RTS_SURVIVAL_API EWarsawPostFit GetFit(const FEnemyPlacementUnit& Unit);

	/**
	 * @brief Every unit takes the first free post of its kind.
	 * @return Per unit the index of its post, INDEX_NONE when no post of its kind is left.
	 */
	RTS_SURVIVAL_API TArray<int32> TakePosts(const TArray<EWarsawPostFit>& Posts, const TArray<EWarsawPostFit>& Units);

	/**
	 * @brief Whether a shell of the battery may be aimed at this place.
	 * @param Yards Centres of the living pocket yards.
	 * @param YardRadius No aim point this close to a yard; must hold the scatter of the shells.
	 */
	RTS_SURVIVAL_API bool GetMayBatteryFireAt(const FVector& Target, const FVector& Battery, double Range,
	                                          const TArray<FVector>& Yards, double YardRadius);

	/** @return False once the ammo dump is gone or the mission is over: then the battery is silent for good. */
	RTS_SURVIVAL_API bool GetHasBatteryShells(const FWarsawState& State);

	/** @return Where a shell without drag comes down to the height GroundZ; Gravity is negative. */
	RTS_SURVIVAL_API FVector GetLanding(const FVector& From, const FVector& Velocity, double Gravity, double GroundZ);
}
