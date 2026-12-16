// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSPlayerStatesSubsystem.h"

#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

bool URTSPlayerStatesSubsystem::RegisterPlayerController(const int32 Player, ACPPController* Controller)
{
	if (not GetIsValidSlot(Player) || not IsValid(Controller))
	{
		return false;
	}
	M_ControllerOfPlayer[Player] = Controller;
	return true;
}

void URTSPlayerStatesSubsystem::UnregisterPlayer(const int32 Player)
{
	if (not GetIsValidSlot(Player))
	{
		return;
	}
	M_ControllerOfPlayer[Player].Reset();
}

bool URTSPlayerStatesSubsystem::HasPlayerState(const int32 Player) const
{
	// Player 1 is driven by a person in every game, registered or not.
	return FRTSPlayers::IsHumanPlayer(Player) || IsValid(GetRegisteredController(Player));
}

ACPPController* URTSPlayerStatesSubsystem::GetControllerOfPlayer(const int32 Player) const
{
	if (ACPPController* Registered = GetRegisteredController(Player))
	{
		return Registered;
	}
	if (not FRTSPlayers::IsHumanPlayer(Player))
	{
		return nullptr;
	}
	// Nobody registered player 1: it is the first player controller, the only one in a single-player game.
	return FRTS_Statics::GetRTSController(this);
}

int32 URTSPlayerStatesSubsystem::GetPlayerOfController(const ACPPController* Controller) const
{
	if (not IsValid(Controller))
	{
		return INDEX_NONE;
	}
	for (int32 Player = RTSPlayers::HumanPlayer; Player <= RTSPlayers::MaxPlayers; ++Player)
	{
		if (GetRegisteredController(Player) == Controller)
		{
			return Player;
		}
	}
	const bool bIsUnregisteredPlayerOne = not IsValid(GetRegisteredController(RTSPlayers::HumanPlayer))
		&& FRTS_Statics::GetRTSController(this) == Controller;
	return bIsUnregisteredPlayerOne ? RTSPlayers::HumanPlayer : INDEX_NONE;
}

bool URTSPlayerStatesSubsystem::GetIsValidSlot(const int32 Player) const
{
	return FRTSPlayers::IsValidPlayer(Player);
}

ACPPController* URTSPlayerStatesSubsystem::GetRegisteredController(const int32 Player) const
{
	if (not GetIsValidSlot(Player))
	{
		return nullptr;
	}
	ACPPController* Controller = M_ControllerOfPlayer[Player].Get();
	return IsValid(Controller) ? Controller : nullptr;
}
