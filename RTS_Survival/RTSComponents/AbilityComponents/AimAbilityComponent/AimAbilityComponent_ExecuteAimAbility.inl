// Copyright (C) Bas Blokzijl - All rights reserved.

void UAimAbilityComponent::ExecuteAimAbility(const FVector& TargetLocation)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	if (not GetIsValidOwnerCommandsInterface())
	{
		return;
	}
	if (not GetCanExecuteAbility())
	{
		NotifyDoneExecuting();
		return;
	}

	float MaxRange = 0.0f;
	if (not GetAbilityMaxRange(MaxRange))
	{
		NotifyDoneExecuting();
		return;
	}

	if (not GetIsInRange(TargetLocation, MaxRange))
	{
		StartMoveToRange(TargetLocation, MaxRange);
		return;
	}

	HandleAbilityInRange(TargetLocation);
}
