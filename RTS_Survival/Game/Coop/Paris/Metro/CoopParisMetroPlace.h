// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "CoopParisMetro.h"

class ASquadController;

/** What the rescue needs from the world: who is at the station, and squads that step out of it. Host only. */
namespace CoopParisMetroPlace
{
	/** @return Who stands around the door; soldiers inside a vehicle or building do not count as infantry at it. */
	FCoopParisMetroSight Look(const UWorld& World, const FVector& Door, float FindRadiusCm, float HoldRadiusCm);

	/**
	 * @brief Puts one squad on clear ground near the door.
	 * @param SquadClass Loaded class of the squad.
	 * @param Door Preferred place.
	 * @param Facing Where the squad looks.
	 * @param Player Owner, 1 or 2.
	 * @param Others Squads that already stand there; the new one keeps its distance.
	 * @return Null when the squad could not come out.
	 */
	ASquadController* Spawn(UWorld& World, UClass& SquadClass, const FVector& Door, const FRotator& Facing, uint8 Player,
	                        const TArray<TWeakObjectPtr<ASquadController>>& Others);

	/** @return False only for a squad that has lost all its soldiers; one that still loads them is alive. */
	bool GetIsAlive(const TWeakObjectPtr<ASquadController>& Squad);
}
