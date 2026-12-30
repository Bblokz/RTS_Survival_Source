// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VehicleFooting.h"

#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "TankMaster.h"

bool RTSVehicleFooting::GetIsVehicleUnderGround(const AActor& Actor)
{
	const ATankMaster* const Vehicle = Cast<ATankMaster>(&Actor);
	return Vehicle != nullptr && Vehicle->GetIsUnderGround();
}

void ATankMaster::SetFooting(const EVehicleFooting NewFooting)
{
	const bool bWasUnderGround = GetIsUnderGround();
	M_Footing = NewFooting;
	// The engine sends the flag to the clients, so there it is the host's.
	if (bWasUnderGround == GetIsUnderGround() || FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	if (bWasUnderGround)
	{
		SetCanBeDamaged(bM_CouldBeDamagedAboveGround);
		return;
	}
	bM_CouldBeDamagedAboveGround = CanBeDamaged();
	SetCanBeDamaged(false);
}
