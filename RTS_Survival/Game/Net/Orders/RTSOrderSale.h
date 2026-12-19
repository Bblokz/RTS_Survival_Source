#pragma once

#include "RTSOrderResolver.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

/** @brief Limit remote sale quoting to the one prevalidated target for the synchronous transaction. */
struct FRTSOrderSale
{
	static inline thread_local AActor* Verified = nullptr;

	static int32 Seller(const AActor* Target)
	{
		return FRTSPlayers::HasMatchRoles() && Target ? FRTSOrderResolver::Owner(*Target) : RTSPlayers::HumanPlayer;
	}

	static bool Controls(const AActor* Actor, const int32 Owner)
	{
		return FRTSPlayerStates::CanLocalControl(Actor, Owner) || (Verified && Actor == Verified && Owner == Seller(Actor));
	}

	static UPlayerResourceManager* Manager(const AActor* Actor)
	{
		return FRTSPlayers::HasMatchRoles() ? FRTSPlayerStates::GetResourceManagerOfPlayer(Actor, Seller(Actor))
			: FRTS_Statics::GetPlayerResourceManager(Actor);
	}

	static UPlayerResourceManager* RefundManager(UWorld* World, const int32 Owner)
	{
		return FRTSPlayers::HasMatchRoles() ? FRTSPlayerStates::GetResourceManagerOfPlayer(World, Owner)
			: FRTS_Statics::GetPlayerResourceManager(World);
	}
};
