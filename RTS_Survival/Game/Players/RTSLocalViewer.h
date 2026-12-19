// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "RTS_Survival/Game/Players/RTSPlayers.h"

namespace RTSLocalViewer
{
	// Legacy unmarked network worlds still use this default.
	constexpr int32 Guest = RTSPlayers::HumanPlayer + 1;

	inline bool AllowFirstController(const bool bConfigured, const int32 Player)
	{
		return not bConfigured && Player == RTSPlayers::HumanPlayer;
	}

	inline bool ShouldSendNotice(const int32 Owner, const int32 Local, const bool bHasController)
	{
		return Owner != Local && FRTSPlayers::IsValidPlayer(Owner) && bHasController;
	}

	inline int32 Resolve(const bool bNetworked, const bool bClient, const int32 Registered)
	{
		if (not bNetworked)
		{
			return RTSPlayers::HumanPlayer;
		}
		return FRTSPlayers::IsValidPlayer(Registered) ? Registered : (bClient ? Guest : RTSPlayers::HumanPlayer);
	}
}
