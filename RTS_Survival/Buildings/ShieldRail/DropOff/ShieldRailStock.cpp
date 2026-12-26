// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailStock.h"

#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"

void UShieldRailStock::SetHoldsPlayerResources(const bool bHoldsPlayerResources)
{
	if (bM_HoldsPlayerResources == bHoldsPlayerResources)
	{
		return;
	}
	bM_HoldsPlayerResources = bHoldsPlayerResources;
	UPlayerResourceManager* Manager = GetIsOwnedByHumanPlayer()
		                                  ? FRTSPlayerStates::GetResourceManagerOfPlayer(this, GetOwningPlayer())
		                                  : nullptr;
	if (IsValid(Manager))
	{
		Manager->RegisterDropOff(this, bHoldsPlayerResources);
	}
}

void UShieldRailStock::SetRoom(const ERTSResourceType Resource, const int32 Room)
{
	UpgradeDropOffCapacity(Resource, FMath::Max(0, Room) - GetDropOffCapacity(Resource));
}
