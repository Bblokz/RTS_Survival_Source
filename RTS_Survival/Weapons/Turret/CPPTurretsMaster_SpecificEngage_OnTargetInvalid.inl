// Copyright (C) Bas Blokzijl - All rights reserved.

void ACPPTurretsMaster::SpecificEngage_OnTargetInvalid()
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	// Target is not alive; set to auto engage and notify owner.
	StopTurretRotation();
	SetAutoEngageTargets(false);
	ResetTarget();
	if (TurretOwner)
	{
		// Make sure to not trigger a voice line as we do not know who killed the target just that it is invalid.
		const bool bDestroyedByOwnWeapons = false;
		TurretOwner.GetInterface()->OnMountedWeaponTargetDestroyed(this, nullptr, ActorTarget, bDestroyedByOwnWeapons);
	}
}

void ACPPTurretsMaster::SearchForNewTargetBelowMinimumRange()
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	SetAutoEngageTargets(false);
	ResetTarget();
	GetClosestTarget();
}
