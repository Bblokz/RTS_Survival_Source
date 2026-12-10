// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

class ASquadController;
class ASquadUnit;

/**
 * @brief Shared by every blast that throws soldiers flat (FVehicleDeathBlast, FHEShellKnockdown): which soldiers a
 * blast can reach, and giving their squads UBehSquadKnockedDown. A squad that just stood up again is not knocked down
 * for a short recovery window (UBehSquadKnockedDown::GetRecoveryWindowSeconds), so steady fire cannot pin it for good.
 */
struct RTS_SURVIVAL_API FInfantryKnockdown
{
	/**
	 * @return False for a soldier a blast cannot reach: hidden, garrisoned, riding on or inside a vehicle, or without
	 * collision.
	 */
	static bool GetIsSoldierInTheOpen(const ASquadUnit& Soldier);

	/**
	 * @brief Knocks down the squads of soldiers a blast reached and that survived it. A squad that is already
	 * suppressed (or a crew in shock, which owns the FullBody slot), or that stood up within the recovery window, is
	 * left as it is.
	 * @param SurvivorsBySquad Soldiers that were reached, grouped by their squad.
	 * @param Epicenter Where the blast came from; the soldiers fall away from it.
	 * @return How many soldiers were thrown flat.
	 */
	static int32 KnockDownSquads(const TMap<ASquadController*, TArray<ASquadUnit*>>& SurvivorsBySquad,
	                             const FVector& Epicenter);

	/** @brief The squad just stood up from a knockdown: no blast knocks it down again for the recovery window. */
	static void StartRecoveryWindow(const ASquadController& Squad);

	/** @return Whether the squad stood up from a knockdown less than the recovery window ago. */
	static bool GetIsInRecoveryWindow(const ASquadController& Squad);
};
