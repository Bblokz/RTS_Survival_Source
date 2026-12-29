// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "UObject/WeakObjectPtr.h"

class AActor;
class ACoopParisEnemyController;
class UCoopParisCrownKeeper;
class UPurpleDeathGrowthSubsystem;
struct FCoopParisEnemyPlaces;

/**
 * @brief Sends Soviet units out of Purple Death growth: those that stand idle in it, and every vehicle that it would soon take,
 * also one that fights for a crown. The crown keeper sends that one back when it has arrived outside.
 */
struct FCoopParisGrowthWalkout
{
	/**
	 * @brief Call once a second.
	 * @param Controller Side whose units walk out.
	 * @param Keeper Knows the units that fight for a crown.
	 * @param Nests Living entrances, a bit per crown.
	 * @param Places Places of the map.
	 */
	void Step(const ACoopParisEnemyController& Controller, const UCoopParisCrownKeeper& Keeper, uint8 Nests,
	          const FCoopParisEnemyPlaces& Places);

	/** @return Whether the growth has gone so far with this unit that it must drive out now, whatever it was doing. */
	static bool GetIsNearlyTaken(const AActor& Unit);

private:
	bool TryWalkOut(AActor& Unit, const UPurpleDeathGrowthSubsystem& Growth, uint8 Nests,
	                const FCoopParisEnemyPlaces& Places) const;

	// Units that were sent away, with the time at which they may be sent again.
	TMap<TWeakObjectPtr<AActor>, double> M_RestUntil;
};
