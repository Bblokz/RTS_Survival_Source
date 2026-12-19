// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "RTS_Survival/Game/Players/RTSMatchSlots.h"

class UGlobalAbilitiesManager;

namespace GlobalAirDelivery
{
	// Solo drops keep the owner authored on the class, including standalone AI drops.
	inline int32 SpawnOverride(const int32 Owner, const bool bMatch)
	{
		return bMatch ? Owner : INDEX_NONE;
	}

	inline int32 Recipient(const int32 Requested, const bool bMatch)
	{
		return bMatch ? Requested : RTSPlayers::HumanPlayer;
	}

	inline bool CanLaunch(const int32 Owner, const FRTSPlayerRoles Roles, const bool bConnectedClient)
	{
		return not bConnectedClient && FRTSPlayers::IsHumanPlayer(Owner, Roles);
	}

	UGlobalAbilitiesManager* Manager(const UObject* Context, int32 Owner);
	AActor* HumanDamageCauser(const UObject* Context, int32 Owner);
}
