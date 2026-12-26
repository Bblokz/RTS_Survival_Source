// Copyright (C) Bas Blokzijl - All rights reserved.

void UCommandData::RequestAttackMoveTarget()
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	if (not M_Owner->GetCanStartAttackMoveEngagement())
	{
		return;
	}
	const AActor* OwnerActor = M_Owner->GetOwnerActor();
	URTSTargetAcquisition* TargetAcquisition = IsValid(OwnerActor)
		                                           ? OwnerActor->FindComponentByClass<URTSTargetAcquisition>()
		                                           : nullptr;
	if (not IsValid(TargetAcquisition))
	{
		return;
	}
	TWeakObjectPtr<UCommandData> WeakThis(this);
	const uint64 ScanExecutionSerial = M_CurrentCommandExecutionSerial;
	TargetAcquisition->RequestAttackMoveTarget(
		M_Owner->GetIsUnitInCombat(),
		[WeakThis](const AActor& Target)
		{
			return WeakThis.IsValid() && not WeakThis->GetIsLeftAloneOnAttackMove(Target);
		},
		[WeakThis, ScanExecutionSerial](AActor* Target)
		{
			if (WeakThis.IsValid())
			{
				WeakThis->OnAttackMoveTargetFound(ScanExecutionSerial, Target);
			}
		});
}

void UCommandData::OnAttackMoveTargetFound(const uint64 ScanExecutionSerial, AActor* Target)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	// The search is asynchronous: the attack move may have been replaced or restarted since it was requested.
	const bool bIsSameExecution = GetIsActiveCommandAttackMove() && ScanExecutionSerial == M_CurrentCommandExecutionSerial;
	if (not bIsSameExecution || M_Owner == nullptr || not IsValid(Target))
	{
		return;
	}
	if (M_Owner->AttackActorBeforeActiveCommand(Target) == ECommandQueueError::NoError)
	{
		M_AttackMoveEngagementSerial = M_CurrentCommandExecutionSerial;
		M_AttackMoveGiveUp.BeginFight(Target);
	}
}

ECommandQueueError ICommands::AttackActorBeforeActiveCommand(AActor* Target)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetOwnerActor()))
	{
		return ECommandQueueError::CommandDataInvalid;
	}
	UCommandData* CommandData = GetIsValidCommandData();
	if (not IsValid(CommandData))
	{
		return ECommandQueueError::CommandDataInvalid;
	}
	CommandData->DropExecutedCommandsBeforeActive();
	TGuardValue<bool> InsertGuard(CommandData->bM_InsertNewCommandBeforeActive, true);
	return AttackActor(Target, false);
}
