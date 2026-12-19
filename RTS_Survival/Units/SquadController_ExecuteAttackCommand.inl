// Copyright (C) Bas Blokzijl - All rights reserved.

void ASquadController::ExecuteAttackCommand(AActor* TargetActor)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	// Ensure cargo state is compatible; allow attacking inside,
	// but if later we need to move closer, OnSquadUnitOutOfRange will force an exit before moving.
	if (IsValid(CargoSquad))
	{
		CargoSquad->CheckCargoState(EAbilityID::IdAttack);
	}
	M_UnitsCompletedCommand = 0;
	for (ASquadUnit* SquadUnit : M_TSquadUnits)
	{
		if (GetIsValidSquadUnit(SquadUnit))
		{
			SquadUnit->ExecuteAttackCommand(TargetActor, bM_IsIssuingAutonomousAttack);
		}
	}
}

void ASquadController::IssueAutonomousAttack(AActor* TargetActor)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	// Replacing the queue starts the attack inside AttackActor, so ExecuteAttackCommand still sees the flag. An
	// attack that only starts later counts as a given order, which is what every attack used to be.
	constexpr bool bReplaceQueue = true;
	TGuardValue<bool> IssuingAutonomousAttack(bM_IsIssuingAutonomousAttack, true);
	AttackActor(TargetActor, bReplaceQueue);
}
