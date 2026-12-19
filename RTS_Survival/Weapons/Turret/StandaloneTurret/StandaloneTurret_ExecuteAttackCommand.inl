// Copyright (C) Bas Blokzijl - All rights reserved.

void AStandaloneTurret::ExecuteAttackCommand(AActor* TargetActor)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	SetEngageSpecificTarget(TargetActor);
}

void AStandaloneTurret::ExecuteAttackGroundCommand(const FVector GroundLocation)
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

	SetEngageGroundLocation(GroundLocation);
}

void AStandaloneTurret::TerminateAttackCommand()
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	SetAutoEngageTargets(false);
}

void AStandaloneTurret::TerminateAttackGroundCommand()
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	SetAutoEngageTargets(false);
}
