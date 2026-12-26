bool UTrainerComponent::Init_TrySetupSubSectionsFromTrainingLayout()
{
	const AActor* OwnerActor = GetOwner();
	if (not IsValid(OwnerActor))
	{
		return false;
	}
	const URTSComponent* OwnerRTSComponent = OwnerActor->FindComponentByClass<URTSComponent>();
	UTrainingLayoutSubsystem* TrainingLayoutSubsystem = UTrainingLayoutSubsystem::Get(this);
	if (not IsValid(OwnerRTSComponent) || not IsValid(TrainingLayoutSubsystem))
	{
		return false;
	}
	if (FRTSPlayers::HasMatchRoles())
	{
		const auto Type = OwnerRTSComponent->GetUnitType();
		if (Type != EAllUnitType::UNType_Nomadic && Type != EAllUnitType::UNType_BuildingExpansion)
		{
			return false;
		}
		return TrainingLayoutSubsystem->BuildForSeat(OwnerRTSComponent->GetOwningPlayer(),
			Type == EAllUnitType::UNType_Nomadic ? OwnerRTSComponent->GetSubtypeAsNomadicSubtype()
				: ENomadicSubtype::Nomadic_None, M_TrainingSubSections);
	}
	switch (OwnerRTSComponent->GetUnitType())
	{
	case EAllUnitType::UNType_Nomadic:
		return TrainingLayoutSubsystem->BuildSubSectionsForBuilding(
			OwnerRTSComponent->GetSubtypeAsNomadicSubtype(), M_TrainingSubSections);
	case EAllUnitType::UNType_BuildingExpansion:
		if (const FTrainingLayoutBuilding* Production =
			ShieldRailMenus::FindProductionLayout(OwnerRTSComponent->GetSubtypeAsBxpSubtype()))
		{
			return TrainingLayoutSubsystem->BuildSubSectionsOfLayout(*Production, M_TrainingSubSections);
		}
		// A field defense builder (the supply crane, see ABuildingExpansion::InitFieldDefenseTrainer).
		return TrainingLayoutSubsystem->BuildFieldDefenseSubSectionsOfHeadquarters(M_TrainingSubSections);
	default:
		return false;
	}
}

bool UTrainerComponent::GetIsActiveItemCountingDown() const
{
	if (FRTSControllerBinding::ReadOnly(this))
	{
		return (bM_OwnerRunning && not M_TTrainingQueue.IsEmpty()) || NetCopy_GetTrainingRuns();
	}
	const FTrainingQueueItem* ActiveItem = M_TTrainingQueue.Peek();
	if (not ActiveItem || ActiveItem->RemainingTrainingTime <= 0)
	{
		return false;
	}
	if (M_TrainingEnabled.bIsQueueOnPause || bM_AtInsufficientResources || M_WaitForLoadingAsset
		|| GetIsQueueItemWaitingOnHold(*ActiveItem))
	{
		return false;
	}
	const UWorld* World = GetWorld();
	if (not World || not World->GetTimerManager().IsTimerActive(M_QueueHandle))
	{
		return false;
	}
	if (not ActiveItem->GetIsFieldDefense())
	{
		return true;
	}
	// A field defense only counts down once its pit stands, see UpdateQueue_GetIsActiveItemReadyToTrain.
	const FFieldDefensePlacement* Placement = M_FieldDefenses.FindPlacement(ActiveItem->FieldDefenseId);
	return Placement && Placement->State == EFieldDefenseConstructionState::Constructing;
}

float UTrainerComponent::GetActiveItemClockSecondsLeft() const
{
	if (FRTSControllerBinding::ReadOnly(this))
	{
		return M_TTrainingQueue.IsEmpty() ? 0.f : M_OwnerSecondsLeft;
	}
	const FTrainingQueueItem* ActiveItem = M_TTrainingQueue.Peek();
	if (not ActiveItem)
	{
		return 0.f;
	}
	const float WholeSecondsLeft = static_cast<float>(FMath::Max(ActiveItem->RemainingTrainingTime, 0));
	if (bM_AtInsufficientResources)
	{
		// The clock swept through the second the player could not pay for; it waits at that point, which is where
		// the next paid second picks up.
		return FMath::Max(WholeSecondsLeft - TrainerQueueTiming::QueueTickSeconds, 0.f);
	}
	if (not GetIsActiveItemCountingDown())
	{
		return WholeSecondsLeft;
	}
	const UWorld* World = GetWorld();
	if (not World)
	{
		return WholeSecondsLeft;
	}
	// Inside the queue's own tick the timer reports a full second (or a bit more) until it reschedules, while
	// RemainingTrainingTime already counts the new second: wrap so that reads as the start of the new second.
	const float SecondsIntoTick = FMath::Fmod(
		FMath::Max(World->GetTimerManager().GetTimerElapsed(M_QueueHandle), 0.f),
		TrainerQueueTiming::QueueTickSeconds);
	return FMath::Max(WholeSecondsLeft - SecondsIntoTick, 0.f);
}
