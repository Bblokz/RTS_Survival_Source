// Copyright (C) Bas Blokzijl - All rights reserved.

void AEnemyArtilleryBattery::FireBarrage()
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	FEnemyArtilleryBatteryTargets Targets;
	GatherBarrageTargets(Targets);
	if (Targets.GetIsEmpty())
	{
		ReturnAllBarrageTurretsToOwnTargeting();
		return;
	}
	TArray<FEnemyArtilleryBatteryActiveTurret> ActiveTurrets;
	GatherActiveTurrets(ActiveTurrets);
	// Barrage turrets of pits that died, were captured or lost their crew are dropped without an order.
	M_BarrageTurrets.RemoveAll([&ActiveTurrets](const FEnemyArtilleryBatteryBarrageTurret& BarrageTurret)
	{
		const ACPPTurretsMaster* Turret = BarrageTurret.Turret.Get();
		return Turret == nullptr || not ActiveTurrets.ContainsByPredicate(
			[Turret](const FEnemyArtilleryBatteryActiveTurret& ActiveTurret)
			{
				return ActiveTurret.Turret == Turret;
			});
	});

	int32 PickIndex = FMath::RandRange(0, FMath::Max(Targets.BaseLocations.Num() + Targets.UnitLocations.Num(), 1));
	for (const FEnemyArtilleryBatteryActiveTurret& ActiveTurret : ActiveTurrets)
	{
		ACPPTurretsMaster* Turret = ActiveTurret.Turret;
		const bool bIsDefendingItself = GetHasTargetNear(Turret->GetActorLocation(), Targets,
		                                                 Barrage.SelfDefenceRadiusCm);
		FVector AimPoint = FVector::ZeroVector;
		if (bIsDefendingItself || not TryPickAimPoint(*Turret, Targets, PickIndex, AimPoint))
		{
			ReturnTurretToOwnTargeting(Turret);
			continue;
		}
		SetTurretOnBarrage(Turret, ActiveTurret.Pit, AimPoint);
	}
}
