// Copyright (C) Bas Blokzijl - All rights reserved.

void AStandaloneTurret::ExecuteAttackCommand(AActor* TargetActor)
{
	if (FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	SetEngageSpecificTarget(TargetActor);
}

void AStandaloneTurret::ExecuteAttackGroundCommand(const FVector GroundLocation)
{
	if (FRTSNetRole::BlockClientFire(GetWorld()))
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
	if (FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	SetAutoEngageTargets(false);
}

void AStandaloneTurret::TerminateAttackGroundCommand()
{
	if (FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	SetAutoEngageTargets(false);
}
