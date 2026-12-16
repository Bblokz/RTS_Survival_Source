// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSPlayerStates.h"

#include "RTSPlayers.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

int32 FRTSPlayerStates::GetLocalPlayer(const UObject* /*WorldContextObject*/)
{
	return RTSPlayers::HumanPlayer;
}

bool FRTSPlayerStates::IsLocalPlayer(const UObject* WorldContextObject, const int32 Player)
{
	return Player == GetLocalPlayer(WorldContextObject);
}

bool FRTSPlayerStates::HasPlayerState(const UObject* /*WorldContextObject*/, const int32 Player)
{
	return FRTSPlayers::IsHumanPlayer(Player);
}

ACPPController* FRTSPlayerStates::GetControllerOfPlayer(const UObject* WorldContextObject, const int32 Player)
{
	if (not HasPlayerState(WorldContextObject, Player))
	{
		return nullptr;
	}
	// The one player with state is the local viewer, whose controller is the first player controller.
	return FRTS_Statics::GetRTSController(WorldContextObject);
}

UPlayerResourceManager* FRTSPlayerStates::GetResourceManagerOfPlayer(const UObject* WorldContextObject,
                                                                     const int32 Player)
{
	if (not HasPlayerState(WorldContextObject, Player))
	{
		return nullptr;
	}
	return FRTS_Statics::GetPlayerResourceManager(WorldContextObject);
}

UPlayerTechManager* FRTSPlayerStates::GetTechManagerOfPlayer(const UObject* WorldContextObject, const int32 Player)
{
	if (not HasPlayerState(WorldContextObject, Player))
	{
		return nullptr;
	}
	return FRTS_Statics::GetPlayerTechManager(WorldContextObject);
}
