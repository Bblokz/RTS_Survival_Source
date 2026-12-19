// Copyright (C) Bas Blokzijl - All rights reserved.

void UGrenadeComponent::ExecuteThrowGrenade_MoveOrThrow(const FVector& TargetLocation)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	if (not GetIsValidSquadController())
	{
		return;
	}

	CacheThrowSequenceLocations(TargetLocation);
	FVector ThrowLocation;
	if (GetGrenadeAbilityType() == EGrenadeAbilityType::RusVehicleMolotov)
	{
		const AActor* Vehicle = M_ThrowSequenceState.TargetVehicle.Get();
		const UCommandData* Commands = M_SquadController->GetIsValidCommandData();
		if (not IsValid(Vehicle) || not IsValid(Commands))
		{
			AbortUnreleasedThrow();
			return;
		}
		M_ThrowSequenceState.VehicleOrderSerial = Commands->GetCurrentCommandExecutionSerial();
		M_ThrowSequenceState.ThrowLocation = GetVehicleMolotovApproach(Vehicle->GetActorTransform(), M_Settings.ThrowRange);
		if (IsVehicleMolotovPosition(Vehicle->GetActorTransform(), M_SquadController->GetActorLocation(),
		                             M_Settings.ThrowRange))
		{
			StartThrowSequence();
			return;
		}
	}
	else if (not GetMustMoveToThrow(TargetLocation, ThrowLocation))
	{
		StartThrowSequence();
		return;
	}
	M_AbilityState = EGrenadeAbilityState::MovingToThrowPosition;
	M_ThrowSequenceState.bM_IsWaitingForArrival = true;
	SetAbilityToCancel();
	M_SquadController->RequestSquadMoveForAbility(M_ThrowSequenceState.ThrowLocation, EAbilityID::IdThrowGrenade);
}
