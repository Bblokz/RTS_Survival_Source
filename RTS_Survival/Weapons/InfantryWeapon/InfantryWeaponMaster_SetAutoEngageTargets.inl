// Copyright (C) Bas Blokzijl - All rights reserved.

void AInfantryWeaponMaster::SetAutoEngageTargets(const bool bUseLastTarget)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	if (IsValid(WeaponMesh) && not WeaponMesh->IsVisible())
	{
		WeaponMesh->SetVisibility(true);
	}
	if (bM_IsWeaponFireLocked)
	{
		// Shown again (a repair hides it), but it stays quiet.
		return;
	}
	if (not bUseLastTarget)
	{
		ResetTarget();
	}
	if (not GetIsValidWeaponState())
	{
		return;
	}
	WeaponState->StopFire(false, true);
	InitiateAutoEngageTimers();
}

void AInfantryWeaponMaster::InitiateAutoEngageTimers()
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	M_WeaponAIState = EWeaponAIState::AutoEngage;
	if (M_WorldSpawnedIn)
	{
		M_WorldSpawnedIn->GetTimerManager().ClearTimer(M_WeaponSearchHandle);
		M_WeaponSearchDel.BindUObject(this, &AInfantryWeaponMaster::AutoEngage);
		M_WorldSpawnedIn->GetTimerManager().SetTimer(
			M_WeaponSearchHandle,
			M_WeaponSearchDel,
			AInfantryWeaponMaster::M_WeaponSearchTimeInterval,
			true);
	}
}

void AInfantryWeaponMaster::InitiateSpecificEngageTimers()
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	M_WeaponAIState = EWeaponAIState::SpecificEngage;
	if (M_WorldSpawnedIn)
	{
		M_WorldSpawnedIn->GetTimerManager().ClearTimer(M_WeaponSearchHandle);
		M_WeaponSearchDel.BindUObject(this, &AInfantryWeaponMaster::SpecificEngage);
		M_WorldSpawnedIn->GetTimerManager().SetTimer(
			M_WeaponSearchHandle,
			M_WeaponSearchDel,
			AInfantryWeaponMaster::M_WeaponSearchTimeInterval,
			true);
	}
}
