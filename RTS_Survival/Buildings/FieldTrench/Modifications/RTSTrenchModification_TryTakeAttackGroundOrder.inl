// Copyright (C) Bas Blokzijl - All rights reserved.

bool ARTSTrenchModification::TryTakeAttackGroundOrder(const FVector& GroundLocation)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return false;
	}
	ACPPTurretsMaster* Gun = GetGun();
	if (bM_IsPreview || not IsValid(Gun) || not GetIsManned() || not GetCanGunReachLocation(GroundLocation))
	{
		return false;
	}
	M_OrderedGroundLocation = GroundLocation;
	bM_HasAttackGroundOrder = true;
	// A ducked soldier's gun is silent and refuses orders; it takes this one when he stands up to it.
	if (bM_OperatorActive)
	{
		StartGunEngagement(*Gun);
	}
	return true;
}

void ARTSTrenchModification::StartGunEngagement(ACPPTurretsMaster& Gun) const
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	if (bM_HasAttackGroundOrder)
	{
		Gun.SetEngageGroundLocation(M_OrderedGroundLocation);
		return;
	}
	Gun.SetAutoEngageTargets(false);
}
