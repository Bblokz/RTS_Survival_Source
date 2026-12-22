// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"

namespace RTSPlayerOneUI
{
	template<typename CallbackType>
	void ForEachHuman(const FRTSPlayerRoles Roles, CallbackType&& Visit)
	{
		FRTSPlayers::ForEachHuman(Roles, Visit);
	}

	inline uint8 ResistanceOwner(const bool bMatch, const uint8 Owner)
	{
		return bMatch ? Owner : RTSPlayers::HumanPlayer;
	}

	inline bool AlliedCommandTarget(const UObject* Context, const int32 Owner)
	{
		// Allied AI still uses the original skirmish interaction rules.
		if (not FRTSPlayers::HasMatchRoles())
		{
			return Owner == RTSPlayers::HumanPlayer;
		}
		return FRTSPlayers::AreAllied(FRTSPlayerStates::GetLocalPlayer(Context), Owner);
	}

	/** @return Whether the local viewer sees how far this owner is with a capture or a salvage. Only rivals hide it. */
	inline bool ShowsProgressOf(const UObject* Context, const int32 Owner)
	{
		return not FRTSPlayers::HasMatchRoles() || FRTSPlayers::IsStandardCoop() || AlliedCommandTarget(Context, Owner);
	}

	inline FRTSPlayerRoles RemoteAnnouncerRecipients(FRTSPlayerRoles Roles, const int32 Viewer)
	{
		if (FRTSPlayers::HasMatchRoles())
		{
			Roles.Human &= FRTSPlayers::GetFriendlyMask(Viewer);
		}
		Roles.Human = static_cast<uint8>(Roles.Human & ~FRTSPlayers::GetPlayerBit(Viewer));
		return Roles;
	}

	// A shared apartment exposes the viewer's own garrison first. A guest-only proxy keeps
	// its seat during delegation so control can change without another socket callback.
	inline uint8 GarrisonOwner(const uint8 Occupants, const int32 Viewer)
	{
		if (FRTSPlayers::IsPlayerInMask(Viewer, Occupants))
		{
			return static_cast<uint8>(Viewer);
		}
		return Occupants ? static_cast<uint8>(FMath::CountTrailingZeros(uint32(Occupants)) + 1) : RTSPlayers::NeutralOwner;
	}

	inline FString TargetLabel(const int32 Owner, const bool bHuman)
	{
		if (bHuman && Owner != RTSPlayers::HumanPlayer)
		{
			return FString::Printf(TEXT("Targeted by P%d"), Owner);
		}
		return bHuman ? TEXT("Targeted by P1") : TEXT("Targeted By Enemy");
	}
}
