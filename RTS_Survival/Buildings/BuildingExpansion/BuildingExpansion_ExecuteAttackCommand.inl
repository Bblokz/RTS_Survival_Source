// Copyright (C) Bas Blokzijl - All rights reserved.

void ABuildingExpansion::ExecuteAttackCommand(AActor* TargetActor)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	if (not GetCanMountedWeaponsEngage())
	{
		// An unfinished expansion has nothing to attack with; do not leave the order hanging until it is built.
		DoneExecutingCommand(EAbilityID::IdAttack);
		return;
	}
	M_TargetActor = TargetActor;
	for (const auto EachTurret : M_TTurrets)
	{
		if (EachTurret.IsValid())
		{
			EachTurret->SetEngageSpecificTarget(TargetActor);
		}
	}
}

void ABuildingExpansion::ExecuteAttackGroundCommand(const FVector GroundLocation)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	if (GroundLocation.IsNearlyZero() || not GetCanMountedWeaponsEngage())
	{
		DoneExecutingCommand(EAbilityID::IdAttackGround);
		return;
	}

	M_TargetActor = nullptr;

	for (const auto EachTurret : M_TTurrets)
	{
		if (EachTurret.IsValid())
		{
			EachTurret->SetEngageGroundLocation(GroundLocation);
		}
	}

	for (const auto EachHullWeapon : HullWeapons)
	{
		if (GetIsValidHullWeapon(EachHullWeapon))
		{
			EachHullWeapon->SetEngageGroundLocation(GroundLocation);
		}
	}
}
