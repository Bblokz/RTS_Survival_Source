// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Player/PlayerCommandRouter/RTSPlayerCommand.h"

class ACPPController;

/**
 * @brief The single door through which a player's orders reach the units, and through which the player's other
 * actions on the game (training queue, rally point, research, selling, stances, shell types, placement, global
 * abilities) are carried out.
 * The player controller (and the components and UI classes that act for it) fill an FRTSPlayerCommand and submit
 * it here. Solo completes inline. Match callers receive PendingId and wait for a receipt.
 * Game thread only.
 */
class FRTSPlayerCommandRouter
{
public:
	/**
	 * @brief Carries out one player order and reports which units accepted it.
	 * @param Issuer The controller of the player that gives the order.
	 * @param Command The order; IssuingPlayer is filled in when it is 0, and the soldier destinations of a planned
	 * squad move are handed over to the squads.
	 * @param OutResult Cleared first, then one entry per unit of the command; an action command without units
	 * reports in bActionResult.
	 */
	static void Submit(ACPPController& Issuer, FRTSPlayerCommand& Command, FRTSPlayerCommandResult& OutResult);
private:
	friend struct FRTSOrderExecutor;
	static void ExecuteResolved(FRTSPlayerCommand& Command, FRTSPlayerCommandResult& Result);
	static void LogResolved(const UWorld* World, const FRTSPlayerCommand& Command, const FRTSPlayerCommandResult& Result);
};
