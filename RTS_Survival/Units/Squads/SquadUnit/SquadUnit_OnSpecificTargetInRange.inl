// Copyright (C) Bas Blokzijl - All rights reserved.

void ASquadUnit::OnSpecificTargetInRange()
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	if (M_ActiveCommand == EAbilityID::IdNoAbility_MoveCloserToTarget)
	{
		// Unit was moving closer now no longer needs to be.
		StopMovementAndClearPath();
		RestoreCombatAbilityAfterRangeClosing();
		Debug_Weapons("Was in range but now close enough: resume combat", FColor::Red);
	}
}

void ASquadUnit::OnSpecificTargetOutOfRange(const FVector& TargetLocation)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	if (not GetIsValidSquadController())
	{
		return;
	}
	// Is already moving closer?
	if (M_ActiveCommand == EAbilityID::IdNoAbility_MoveCloserToTarget)
	{
		Debug_Weapons("Unit is already moving closer to target, waiting...", FColor::Red);
		return;
	}
	const bool bIsCombatCommand = M_ActiveCommand == EAbilityID::IdAttack ||
		M_ActiveCommand == EAbilityID::IdAttackGround;
	if (not bIsCombatCommand)
	{
		return;
	}
	// If one unit is out of range; notify the squad controller to move the full squad closer.
	M_SquadController->OnSquadUnitOutOfRange(TargetLocation, M_ActiveCommand);
}

void ASquadUnit::OnSpecificTargetDestroyedOrInvisible()
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	if (M_ActiveCommand == EAbilityID::IdNoAbility_MoveCloserToTarget)
	{
		StopMovementAndClearPath();
		RestoreCombatAbilityAfterRangeClosing();
	}
	OnCommandComplete();
}
