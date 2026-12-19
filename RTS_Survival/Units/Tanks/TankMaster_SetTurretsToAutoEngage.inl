// Copyright (C) Bas Blokzijl - All rights reserved.

void ATankMaster::SetTurretsToAutoEngage(const bool bUseLastTarget)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::GetIsNetworkedMatch(GetWorld()))
	{
		if (FRTSNetRole::BlockAutoEngage(*this))
		{
			return;
		}
#if RTS_WITH_MAP_TESTS
		FRTSNetRole::AuditFireBody(GetWorld());
#endif
	}
	// Crew repair, stuns and module behaviours hold the lock; weapons restart when the last one releases it.
	if (GetHasMountedWeaponLock())
	{
		return;
	}
	for (const auto EachTurret : Turrets)
	{
		if (CheckTurretIsValid(EachTurret))
		{
			EachTurret->SetAutoEngageTargets(bUseLastTarget);
		}
	}
	for (const auto EachHullWeapon : HullWeapons)
	{
		if (GetIsValidHullWeapon(EachHullWeapon))
		{
			EachHullWeapon->SetAutoEngageTargets(bUseLastTarget);
		}
	}
}

void ATankMaster::ExecuteAttackCommand(AActor* Target)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	M_TargetActor = Target;
	for (const auto EachTurret : Turrets)
	{
		if (CheckTurretIsValid(EachTurret))
		{
			EachTurret->SetEngageSpecificTarget(Target);
		}
	}
	for (const auto EachHullWeapon : HullWeapons)
	{
		if (GetIsValidHullWeapon(EachHullWeapon))
		{
			EachHullWeapon->SetEngageSpecificTarget(Target);
		}
	}
	// Movement implemented in derived classes.
}

void ATankMaster::ExecuteAttackGroundCommand(const FVector GroundLocation)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	if (GroundLocation.IsNearlyZero())
	{
		DoneExecutingCommand(EAbilityID::IdAttackGround);
		return;
	}

	// Registered turrets include those mounted on another turret's mesh (cupola gunners), which are not attached
	// to the tank directly; attached ones are kept for turrets a Blueprint never registered.
	TArray<ACPPTurretsMaster*> GroundTurrets;
	for (ACPPTurretsMaster* Turret : Turrets)
	{
		if (IsValid(Turret))
		{
			GroundTurrets.AddUnique(Turret);
		}
	}
	TArray<AActor*> Attached;
	GetAttachedActors(Attached);
	for (AActor* Child : Attached)
	{
		if (ACPPTurretsMaster* Turret = Cast<ACPPTurretsMaster>(Child))
		{
			GroundTurrets.AddUnique(Turret);
		}
	}
	for (ACPPTurretsMaster* Turret : GroundTurrets)
	{
		Turret->SetEngageGroundLocation(GroundLocation);
	}

	if (UHullWeaponComponent* Hull = FindComponentByClass<UHullWeaponComponent>())
	{
		Hull->SetEngageGroundLocation(GroundLocation);
	}

	bM_AttackGroundActive = true;
	M_AttackGroundLocation = GroundLocation;
}
