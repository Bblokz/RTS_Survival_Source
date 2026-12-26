// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "UObject/WeakObjectPtr.h"

class AActor;
class ACoopParisEnemyController;
class UCoopParisCrownKeeper;
class UPurpleDeathGrowthSubsystem;
struct FCoopParisEnemyPlaces;

/** @brief Sends Soviet units that stand idle in Purple Death growth out of it, except those that fight for a crown. */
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

private:
	bool TryWalkOut(AActor& Unit, const UPurpleDeathGrowthSubsystem& Growth, uint8 Nests,
	                const FCoopParisEnemyPlaces& Places) const;

	// Units that were sent away, with the time at which they may be sent again.
	TMap<TWeakObjectPtr<AActor>, double> M_RestUntil;
};
