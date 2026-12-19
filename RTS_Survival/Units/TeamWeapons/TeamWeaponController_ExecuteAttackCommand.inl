// Copyright (C) Bas Blokzijl - All rights reserved.

void ATeamWeaponController::ExecuteAttackCommand(AActor* TargetActor)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	if (not IsValid(TargetActor))
	{
		DoneExecutingCommand(EAbilityID::IdAttack);
		return;
	}
	if (GetShouldIgnoreAttackExecuteBecauseAttackAlreadyActive(TargetActor))
	{
		return;
	}
	if (bM_IsTeamWeaponAbandoned)
	{
		Super::ExecuteAttackCommand(TargetActor);
		return;
	}
	M_SpecificEngageTarget = TargetActor;
	TerminateAttackGroundForGuards();
	SetPostDeployActionForAttack(TargetActor);
	ApplyCrewRoleWeaponRestrictions();
	// Stopping a crew-led move does not end the Moving state, and nothing deploys a gun that is still in it.
	if (bM_IsStoppingMoveForAttackMoveEngagement && M_TeamWeaponState == ETeamWeaponState::Moving)
	{
		SetTeamWeaponState(ETeamWeaponState::Ready_Packed);
	}
	if (M_TeamWeaponState == ETeamWeaponState::Ready_Packed)
	{
		StartDeploying();
		return;
	}
	TryIssuePostDeployAction();
	M_UnitsCompletedCommand = 0;
}

void ATeamWeaponController::ExecuteAttackGroundCommand(const FVector GroundLocation)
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
	if (bM_IsTeamWeaponAbandoned)
	{
		Super::ExecuteAttackGroundCommand(GroundLocation);
		return;
	}
	M_SpecificEngageTarget.Reset();
	TerminateSpecificEngageForGuards();
	M_ActiveAttackGroundLocation = GroundLocation;
	SetPostDeployActionForAttackGround(GroundLocation);
	ApplyCrewRoleWeaponRestrictions();
	if (M_TeamWeaponState == ETeamWeaponState::Ready_Packed)
	{
		StartDeploying();
		return;
	}
	TryIssuePostDeployAction();
	M_UnitsCompletedCommand = 0;
}
