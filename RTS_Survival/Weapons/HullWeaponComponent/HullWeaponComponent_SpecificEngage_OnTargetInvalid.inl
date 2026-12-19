// Copyright (C) Bas Blokzijl - All rights reserved.

void UHullWeaponComponent::SpecificEngage_OnTargetInvalid()
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	SetAutoEngageTargets(false);
	OnTargetInvalidOrOutOfReach();
	if (TurretOwner)
	{
		// Make sure to not trigger a voice line as we do not know who killed the target just that it is invalid.
		const bool bDestroyedByOwnWeapons = false;
		TurretOwner.GetInterface()->OnMountedWeaponTargetDestroyed(nullptr, this, M_TargetingData.GetTargetActor(),
		                                                           bDestroyedByOwnWeapons);
	}
}
