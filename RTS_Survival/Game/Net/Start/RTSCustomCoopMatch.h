// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"

/**
 * @brief What the net layer must know about a match of two people on a player-made map. Berlin tells it the same through
 * FCoopMatchContext, which also carries Berlin's story and is therefore not used here.
 */
struct FRTSCustomCoopMatch
{
	/** The result is known: no more orders, and a lost connection no longer matters. */
	bool bIsFinished = false;

	/**
	 * A bit (FRTSPlayers::GetPlayerBit) for each player that is out while others play on. Such a player gives no more
	 * orders, and the host does not wait for a guest that is out.
	 */
	uint8 PlayersOut = 0;

	bool GetIsOut(const int32 Player) const { return (PlayersOut & FRTSPlayers::GetPlayerBit(Player)) != 0; }

	bool GetIsSettled(const uint8 Player) const { return (M_SettledPlayers & GetBit(Player)) != 0; }
	/** The player's headquarters stands and holds its first resources; only then may the wallet be sent. */
	void SetSettled(const uint8 Player) { M_SettledPlayers |= GetBit(Player); }

private:
	static uint8 GetBit(const uint8 Player) { return static_cast<uint8>(1 << Player); }

	uint8 M_SettledPlayers = 0;
};
