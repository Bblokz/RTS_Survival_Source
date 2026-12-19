// Copyright (C) Bas Blokzijl - All rights reserved.

#include "GlobalAirDelivery.h"

#include "RTS_Survival/Game/Net/Players/RTSSeatAuthority.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilitiesManager/GlobalAbilitiesManager.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

UGlobalAbilitiesManager* GlobalAirDelivery::Manager(const UObject* Context, const int32 Owner)
{
	const bool bMatch = FRTSPlayers::HasMatchRoles();
	if (bMatch)
	{
		if (not IsValid(Context) || not CanLaunch(Owner, FRTSPlayers::CaptureRoles(),
		                                         FRTSNetRole::GetIsConnectedClient(Context->GetWorld())))
		{
			return nullptr;
		}
		if (FRTSMatchSlots::GuestAuthority(bMatch, Owner))
		{
			const ARTSSeatAuthority* Seat = ARTSSeatAuthority::Find(Context);
			return IsValid(Seat) ? Seat->Abilities.Get() : nullptr;
		}
	}
	const ACPPController* Controller = FRTS_Statics::GetRTSController(Context);
	return IsValid(Controller) ? Controller->GetGlobalAbilitiesManager() : nullptr;
}

AActor* GlobalAirDelivery::HumanDamageCauser(const UObject* Context, const int32 Owner)
{
	if (not FRTSMatchSlots::GuestAuthority(FRTSPlayers::HasMatchRoles(), Owner))
	{
		return FRTS_Statics::GetRTSController(Context);
	}
	// The guest can disconnect while a strike is in flight.
	ACPPController* Controller = FRTSPlayerStates::GetControllerOfPlayer(Context, Owner);
	if (IsValid(Controller))
	{
		return Controller;
	}
	return ARTSSeatAuthority::Find(Context);
}
