// Copyright (C) Bas Blokzijl - All rights reserved.
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/TrainerComponent.h"
#include "RTS_Survival/Units/PurpleDeath/Merge/Core/PDMergeActors.h"
#include "RTS_Survival/Buildings/ShieldRail/Player/ShieldRailCarQueue.h"
#include "RTS_Survival/Buildings/ShieldRail/Player/ShieldRailMenus.h"
#include "RTS_Survival/Game/Net/Smoke/M3/RTSOwnerSmoke.h"
#include "RTS_Survival/Game/Net/Players/RTSControllerBinding.h"
#include "RTS_Survival/Audio/RTSNoticeRouting.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BxpBonuses/SchuerzenRackBonus/SchuerzenRackBonusSubsystem.h"
#include "NavigationSystem.h"
#include "Kismet/GameplayStatics.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/RallyPointActor/RallyPoint.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/RallyPointActor/RallyPointAction.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/GameUI/Coop/RTSOwnerView.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyController.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingLayout/TrainingLayoutSubsystem.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingMenuManager.h"
#include "RTS_Survival/GameUI/TrainingUI/Interface/Trainer.h"
#include "RTS_Survival/Requirement/RTSRequirement.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"
#include "RTS_Survival/Interfaces/RTSInterface/RTSUnit.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/RTSComponents/TimeProgressBarWidget.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/QueueHelpers/RTSQueueHelpers.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/RTSComponents/SelectionComponent.h"
#include "RTS_Survival/Audio/RTSVoiceLines/RTSVoicelines.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Player/ConstructionPreview/MoveUnitsFromConstruction/FMoveUnitsFromConstruction.h"
#include "RTS_Survival/Player/ConstructionPreview/StaticMeshPreview/StaticPreviewMesh.h"
#include "RTS_Survival/Player/PlayerError/PlayerError.h"
namespace TrainerQueueTiming
{
	// The queue pays for and counts down its active item once per this many seconds.
	constexpr float QueueTickSeconds = 1.f;
}
namespace TrainerComponentPrivate
{
	/** @return The player whose resources this trainer's queue is paid from. Without an RTS component: player 1. */
	int32 GetResourcePlayerOfTrainer(const AActor* TrainerOwner)
	{
		const int32 OwningPlayer = FRTSPlayers::GetOwningPlayerOfActor(TrainerOwner);
		return FRTSPlayers::CommandOwner(OwningPlayer);
	}
}
UTrainerComponent::UTrainerComponent()
	: M_TTrainingOptions{},
	  M_TrainingMenuManager(nullptr),
	  M_SpawnedActor(nullptr)
{
	bM_AtInsufficientResources = false;
	M_NextRequirementKey = 1;
}
void UTrainerComponent::CheckRequirementsAndRefreshUI()
{
	// Runs every second, also while the queue is paused, so a pit destroyed during its construction leaves the queue.
	RemoveFieldDefensesWithLostConstruction();
	// If the queue is empty we do not check the requirements for the queued items but we do need
	// to refresh the UI in case one of the requirements no fails and the UI contains old state with items
	// that are no longer unlocked.
	if (M_TTrainingQueue.IsEmpty())
	{
		RefreshTrainingMenuIfPrimary();
		return;
	}
	const bool bDidRequestRefreshUI = RemoveInvalidRequirementItems_AndRefund();
	if (not bDidRequestRefreshUI)
	{
		RefreshTrainingMenuIfPrimary();
	}
}
int32 UTrainerComponent::RegisterRequirementSnapshot(URTSRequirement* Snapshot)
{
	if (!IsValid(Snapshot))
	{
		return INDEX_NONE;
	}
	// Ensure uniqueness per registration.
	const int32 NewKey = M_NextRequirementKey++;
	M_LiveRequirementSnapshots.Add(NewKey, Snapshot);
	return NewKey;
}
URTSRequirement* UTrainerComponent::ResolveRequirementSnapshot(const int32 RequirementKey) const
{
	if (RequirementKey == INDEX_NONE)
	{
		return nullptr;
	}
	if (const TObjectPtr<URTSRequirement>* Found = M_LiveRequirementSnapshots.Find(RequirementKey))
	{
		return Found->Get();
	}
	return nullptr;
}
void UTrainerComponent::UnregisterRequirementSnapshot(const int32 RequirementKey)
{
	if (RequirementKey == INDEX_NONE)
	{
		return;
	}
	M_LiveRequirementSnapshots.Remove(RequirementKey);
}
bool UTrainerComponent::GetIsPaused() const
{
	const FString StringPause = M_TrainingEnabled.bIsQueueOnPause ? "true" : "false";;
	DebugTrainingComp("Is queue paused: " + StringPause);
	return M_TrainingEnabled.bIsQueueOnPause;
}
bool UTrainerComponent::GetIsOptionOnHold(const FTrainingOption& Option) const
{
	return M_HeldOptions.Contains(Option) && M_TQueueCounts.FindRef(Option) > 0;
}
bool UTrainerComponent::SetOptionOnHold(const FTrainingOption& Option, const bool bHold)
{
	if (FRTSControllerBinding::ReadOnly(this))
	{
		return false;
	}
	if (bHold == GetIsOptionOnHold(Option))
	{
		return false;
	}
	if (bHold && M_TQueueCounts.FindRef(Option) <= 0)
	{
		return false;
	}
	if (FRTSPlayers::HasMatchRoles())
	{
		FRTSOwnerView::InvalidateQueue(*this);
	}
	const bool bWasActiveItemWaiting = GetIsActiveItemWaitingOnHold();
	if (bHold)
	{
		M_HeldOptions.Add(Option);
	}
	else
	{
		M_HeldOptions.Remove(Option);
	}
	if (M_TTrainingQueue.IsEmpty())
	{
		RefreshTrainingMenuIfPrimary();
		return true;
	}
	if (GetIsActiveItemWaitingOnHold())
	{
		// The head that is now held keeps its progress; a field defense's pit stops building where it is.
		SyncActiveFieldDefenseProgress(true);
	}
	if (BringFirstReleasedItemToFront())
	{
		StartActiveItemAfterHoldChange();
	}
	else if (GetIsActiveItemWaitingOnHold())
	{
		HoldActiveItemProgress();
	}
	else if (bWasActiveItemWaiting && not M_TrainingEnabled.bIsQueueOnPause)
	{
		// Everything was on hold and the head itself was released: it carries on where it stood.
		bM_AtInsufficientResources = false;
		M_ActiveItemShortfall = EPlayerError::Error_None;
		StartQueueTimer(true);
	}
	RefreshTrainingMenuIfPrimary();
	return true;
}
EPlayerError UTrainerComponent::GetActiveItemShortfall() const
{
	return bM_AtInsufficientResources ? M_ActiveItemShortfall : EPlayerError::Error_None;
}
bool UTrainerComponent::GetIsQueueItemWaitingOnHold(const FTrainingQueueItem& Item) const
{
	if (not GetIsOptionOnHold(Item.ItemID))
	{
		return false;
	}
	const bool bIsSpawningUnit = Item.AsyncRequestState == EAsyncTrainingRequestState::Async_LoadingAsset
		|| Item.AsyncRequestState == EAsyncTrainingRequestState::Async_TrainingSpawned;
	return not bIsSpawningUnit;
}
bool UTrainerComponent::GetIsActiveItemWaitingOnHold() const
{
	const FTrainingQueueItem* ActiveItem = M_TTrainingQueue.Peek();
	return ActiveItem && GetIsQueueItemWaitingOnHold(*ActiveItem);
}
bool UTrainerComponent::BringFirstReleasedItemToFront()
{
	if (not GetIsActiveItemWaitingOnHold())
	{
		return false;
	}
	TArray<FTrainingQueueItem> Items;
	RTSQueueHelpers::DrainQueueToArray(M_TTrainingQueue, Items);
	const int32 FirstReleasedIndex = Items.IndexOfByPredicate([this](const FTrainingQueueItem& Item)
	{
		return not GetIsQueueItemWaitingOnHold(Item);
	});
	if (FirstReleasedIndex != INDEX_NONE)
	{
		const FTrainingQueueItem ReleasedItem = Items[FirstReleasedIndex];
		Items.RemoveAt(FirstReleasedIndex);
		Items.Insert(ReleasedItem, 0);
	}
	RTSQueueHelpers::RequeueFromArray(M_TTrainingQueue, Items);
	return FirstReleasedIndex != INDEX_NONE;
}
void UTrainerComponent::StartActiveItemAfterHoldChange()
{
	// The new head calculates for itself whether the player can pay for it.
	bM_AtInsufficientResources = false;
	M_ActiveItemShortfall = EPlayerError::Error_None;
	StopQueueTimer(EStopTrainingQueueTimerReason::QueuePaused_RemovedActive_ResetProgressBar_QueueNotEmpty);
	if (not M_TrainingEnabled.bIsQueueOnPause)
	{
		StartQueueTimer(false);
	}
}
void UTrainerComponent::HoldActiveItemProgress()
{
	bM_AtInsufficientResources = false;
	M_ActiveItemShortfall = EPlayerError::Error_None;
	NetNoteTraining();
	SyncActiveFieldDefenseProgress(true);
	if (GetIsValidProgressionBar())
	{
		constexpr bool bHideBarWhilePaused = false;
		M_OwnerProgressBar->PauseProgressBar(bHideBarWhilePaused);
	}
}
bool UTrainerComponent::GetIsQueueEmpty() const
{
	return M_TTrainingQueue.IsEmpty();
}
void UTrainerComponent::InitUTrainerComponent(
	TArray<FTrainingOption> Options,
	TScriptInterface<ITrainer> Trainer,
	FTrainerSettings TrainerSettings, UTimeProgressBarWidget* ProgressBar, TSubclassOf<ARTSRallyPointActor>
	RallyPointActorClass, const bool bUseTrainingPreview)
{
	bM_UseTrainingPreview = bUseTrainingPreview;
	Init_SetupTrainingOptions(Options);
	if (Trainer)
	{
		M_OwningTrainer = Trainer;
	}
	else
	{
		RTSFunctionLibrary::ReportError("Trainer is not valid when initializing trainer component."
			"See function UTrainerComponent::InitUTrainerComponent");
	}
	if (!IsValid(TrainerSettings.TrainingMesh))
	{
		RTSFunctionLibrary::ReportNullErrorComponent(this,
		                                             "TrainingMesh on TrainerSettings struct",
		                                             "UTrainerComponent::InitUTrainerComponent");
	}
	M_RallyPointActorClass = RallyPointActorClass;
	M_TrainerSettings = TrainerSettings;
	M_OwnerProgressBar = ProgressBar;
	SetTrainingEnabled(TrainerSettings.StartEnabled);
	if (not FRTSControllerBinding::ReadOnly(this))
	{
		InitTrainerComp_StartRequirementCheckTimer();
	}
	// Store and spawn the rally point actor (hidden), ignoring collisions.
}
void UTrainerComponent::RebuildTrainingOptions()
{
	Init_SetupTrainingOptions({});
}

void UTrainerComponent::Init_SetupTrainingOptions(const TArray<FTrainingOption>& FallbackOptions)
{
	if (not Init_TrySetupSubSectionsFromTrainingLayout())
	{
		Init_SetupSingleSubSection(FallbackOptions);
	}
	Init_FlattenSubSectionsIntoTrainingOptions();
}
#include "RTS_Survival/Game/Net/Players/RTSOwnerTrainer.inl"
void UTrainerComponent::Init_SetupSingleSubSection(const TArray<FTrainingOption>& FallbackOptions)
{
	M_TrainingSubSections.Reset();
	FTrainingSubSectionState& SubSection = M_TrainingSubSections.AddDefaulted_GetRef();
	SubSection.Options = FallbackOptions;
	if (SubSection.Options.Num() <= TrainingLayoutConstants::SlotsPerSubSection)
	{
		return;
	}
	RTSFunctionLibrary::ReportError("Too many options provided for trainer component, will not fit UI."
		+ FString::FromInt(FallbackOptions.Num()) + " options provided."
		+ " Max options without a training layout: " + FString::FromInt(
			TrainingLayoutConstants::SlotsPerSubSection) +
		"Owner name: " + GetOwnerNameForError());
	SubSection.Options.SetNum(TrainingLayoutConstants::SlotsPerSubSection);
}
void UTrainerComponent::Init_FlattenSubSectionsIntoTrainingOptions()
{
	M_TTrainingOptions.Reset();
	for (FTrainingSubSectionState& SubSection : M_TrainingSubSections)
	{
		SubSection.FirstFlatOptionIndex = M_TTrainingOptions.Num();
		M_TTrainingOptions.Append(SubSection.Options);
	}
	// Initialize counts for all training options
	M_TQueueCounts.Reset();
	bM_TrainsUnits = false;
	for (const FTrainingOption& Option : M_TTrainingOptions)
	{
		M_TQueueCounts.Add(Option, 0);
		bM_TrainsUnits |= not Option.IsNone() && Option.UnitType != EAllUnitType::UNType_BuildingExpansion;
	}
}
bool UTrainerComponent::GetActiveTrainingProgress(float& OutProgress) const
{
	OutProgress = 0.0f;
	const FTrainingQueueItem* ActiveItem = M_TTrainingQueue.Peek();
	if (not ActiveItem || ActiveItem->TotalTrainingTime <= 0)
	{
		return false;
	}
	const float TimeTrained = static_cast<float>(ActiveItem->TotalTrainingTime - ActiveItem->RemainingTrainingTime);
	OutProgress = FMath::Clamp(TimeTrained / static_cast<float>(ActiveItem->TotalTrainingTime), 0.0f, 1.0f);
	return true;
}
bool UTrainerComponent::GetActiveTrainingProgressDetails(
	FTrainingOption& OutActiveOption,
	float& OutProgress,
	int32& OutTotalTrainingTime) const
{
	OutActiveOption = FTrainingOption();
	OutTotalTrainingTime = 0;
	if (not GetActiveTrainingProgress(OutProgress))
	{
		return false;
	}
	const FTrainingQueueItem* ActiveItem = M_TTrainingQueue.Peek();
	OutActiveOption = ActiveItem->ItemID;
	OutTotalTrainingTime = ActiveItem->TotalTrainingTime;
	return true;
}
int32 UTrainerComponent::GetQueuedCountInSubSection(const int32 SubSectionIndex) const
{
	if (not M_TrainingSubSections.IsValidIndex(SubSectionIndex))
	{
		return 0;
	}
	int32 QueuedCount = 0;
	for (const FTrainingOption& Option : M_TrainingSubSections[SubSectionIndex].Options)
	{
		if (Option.IsNone())
		{
			continue;
		}
		QueuedCount += M_TQueueCounts.FindRef(Option);
	}
	return QueuedCount;
}
void UTrainerComponent::InitTrainerAsEnemyTrainerComponent(
	TScriptInterface<ITrainer> Trainer, FTrainerSettings TrainerSettings, UTimeProgressBarWidget* OptionalProgressBar,
	const bool bUseTrainingPreview)
{
	M_TrainerSettings = TrainerSettings;
	M_OwningTrainer = Trainer;
	M_TrainerSettings.bIsEnemyTrainer = true;
	M_TrainerSettings.bUsesProgressionBar = IsValid(OptionalProgressBar);
	M_OwnerProgressBar = OptionalProgressBar;
	bM_UseTrainingPreview = bUseTrainingPreview;
	
	SetTrainingEnabled(TrainerSettings.StartEnabled);
	// The trainer serves the controller that plays the player of its building.
	const AEnemyController* EnemyController = FRTS_Statics::GetEnemyControllerOfUnit(GetOwner());
	if(not EnemyController)
	{
		return;
	}
	EnemyController->AddTrainingComponentToAIBlackboard(this);
	
}
void UTrainerComponent::SetIsPrimarySelectedTraining(
	const bool IsPrimarySelected,
	UTrainingMenuManager* TrainingMenuManager)
{
	if (IsPrimarySelected)
	{
		if (IsValid(TrainingMenuManager))
		{
			M_TrainingMenuManager = TrainingMenuManager;
		}
		else
		{
			RTSFunctionLibrary::ReportError("TrainingMenuManager is not valid when attempting to set"
				"Trainer component as primary selected: " + GetOwnerNameForError() +
				"\n The trainer component cannot update the UI now."
				"See function UTrainerComponent::SetIsPrimarySelectedTraining");
		}
	}
	else
	{
		M_TrainingMenuManager = nullptr;
	}
}
#include "TrainerComponent_Enqueue.inl"

bool UTrainerComponent::GetCanPlanFieldDefense() const
{
	return GetPlannedFieldDefenseCount() < DeveloperSettings::GamePlay::Training::MaxPlannedFieldDefenses;
}
bool UTrainerComponent::AddFieldDefenseToQueue(
	FTrainingQueueItem TrainingItem,
	URTSRequirement* RequirementTemplate,
	const FFieldDefensePlacement& Placement)
{
	if (FRTSControllerBinding::ReadOnly(this))
	{
		return false;
	}
	if ((FRTSPlayers::HasMatchRoles() && (M_LastOwnerJob == MAX_uint32 || not FRTSOwnerView::CanAppend(*this)))
		|| not GetCanPlanFieldDefense() || not M_TrainingEnabled.bIsAbleToTrain || not GetIsValidOwningTrainer())
	{
		return false;
	}
	if (not M_TQueueCounts.Contains(TrainingItem.ItemID))
	{
		RTSFunctionLibrary::ReportError("Attempted to queue a field defense that is not a training option of this "
			"trainer.\n Option: " + TrainingItem.ItemID.GetTrainingName() +
			"\n Owner: " + GetOwnerNameForError());
		return false;
	}
	// Each queued item keeps its own snapshot so that its requirement is checked while it waits.
	URTSRequirement* RequirementSnapshot = IsValid(RequirementTemplate)
		                                       ? DuplicateObject<URTSRequirement>(RequirementTemplate, this)
		                                       : nullptr;
	TrainingItem.RequirementKey = RegisterRequirementSnapshot(RequirementSnapshot);
	TrainingItem.FieldDefenseId = M_FieldDefenses.AddPlacement(Placement);
	bool bStarted = false;
	return TryAddToQueue(TrainingItem, bStarted);
}
void UTrainerComponent::OnOwnerDies()
{
	// A dead trainer trains nothing; its field defenses that are not built yet die with it.
	if (const UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_QueueHandle);
		World->GetTimerManager().ClearTimer(M_RequirementCheckHandle);
	}
	M_FieldDefenses.DestroyAllPlacements();
	if (GetIsValidPlayerController())
	{
		M_PlayerController->StopFieldDefensePlacementForTrainer(this);
	}
}
TMap<ERTSResourceType, int32> UTrainerComponent::GetPaidProgressOfQueue()
{
	TArray<FTrainingQueueItem> Items;
	RTSQueueHelpers::DrainQueueToArray(M_TTrainingQueue, Items);
	RTSQueueHelpers::RequeueFromArray(M_TTrainingQueue, Items);
	TMap<ERTSResourceType, int32> PaidProgress;
	for (const FTrainingQueueItem& Item : Items)
	{
		for (const TPair<ERTSResourceType, int32>& Paid : RTSQueueHelpers::ComputePaidCosts(Item))
		{
			PaidProgress.FindOrAdd(Paid.Key) += Paid.Value;
		}
	}
	return PaidProgress;
}
TMap<ERTSResourceType, int32> UTrainerComponent::CancelQueueForOwnerSale()
{
	const TMap<ERTSResourceType, int32> PaidProgress = GetPaidProgressOfQueue();
	TArray<FTrainingQueueItem> Items;
	if (FRTSPlayers::HasMatchRoles())
	{
		FRTSOwnerView::InvalidateQueue(*this);
	}
	RTSQueueHelpers::DrainQueueToArray(M_TTrainingQueue, Items);
	if (Items.Num() > 0 && Items[0].AsyncRequestState != EAsyncTrainingRequestState::Async_NoTrainingRequest)
	{
		// The active unit may be loading; it must not spawn at a building that is gone.
		CancelAsyncLoadingRequest(Items[0].AsyncRequestState);
	}
	M_TQueueCounts.Empty();
	if (PaidProgress.Num() > 0 && GetIsValidPlayerResourceManager())
	{
		M_PlayerResourceManager->RefundCosts(PaidProgress);
	}
	OnOwnerDies();
	return PaidProgress;
}

bool UTrainerComponent::UpdateQueue_GetIsActiveItemReadyToTrain(const FTrainingQueueItem& ActiveItem)
{
	if (not ActiveItem.GetIsFieldDefense())
	{
		return true;
	}
	const int32 FieldDefenseId = ActiveItem.FieldDefenseId;
	const FFieldDefensePlacement* Placement = M_FieldDefenses.FindPlacement(FieldDefenseId);
	if (not Placement)
	{
		RTSFunctionLibrary::ReportError("The active field defense item has no placement; it is removed from the queue."
			"\n Option: " + ActiveItem.ItemID.GetTrainingName() +
			"\n Owner: " + GetOwnerNameForError());
		RemoveFieldDefenseItemFromQueue(FieldDefenseId, true);
		return false;
	}
	switch (Placement->State)
	{
	case EFieldDefenseConstructionState::Planned:
		RequestFieldDefenseExpansion(FieldDefenseId);
		return false;
	case EFieldDefenseConstructionState::LoadingExpansion:
		return false;
	case EFieldDefenseConstructionState::Constructing:
		return true;
	}
	return false;
}

void UTrainerComponent::RequestActiveFieldDefenseIfPlanned()
{
	if (M_TrainingEnabled.bIsQueueOnPause || GetIsActiveItemWaitingOnHold())
	{
		return;
	}
	const FTrainingQueueItem* ActiveItem = M_TTrainingQueue.Peek();
	if (not ActiveItem || not ActiveItem->GetIsFieldDefense())
	{
		return;
	}
	const int32 FieldDefenseId = ActiveItem->FieldDefenseId;
	const FFieldDefensePlacement* Placement = M_FieldDefenses.FindPlacement(FieldDefenseId);
	if (Placement && Placement->State == EFieldDefenseConstructionState::Planned)
	{
		RequestFieldDefenseExpansion(FieldDefenseId);
	}
}

void UTrainerComponent::RequestFieldDefenseExpansion(const int32 FieldDefenseId)
{
	FFieldDefensePlacement* Placement = M_FieldDefenses.FindPlacement(FieldDefenseId);
	if (not Placement)
	{
		return;
	}
	ARTSAsyncSpawner* Spawner = GetAsyncSpawner();
	if (not IsValid(Spawner))
	{
		// Stays planned; the next queue tick asks again.
		return;
	}
	Placement->State = EFieldDefenseConstructionState::LoadingExpansion;
	const EBuildingExpansionType BxpType = Placement->BxpType;

	TWeakObjectPtr<UTrainerComponent> WeakThis(this);
	const bool bIsRequested = Spawner->AsyncSpawnFieldDefenseExpansion(
		BxpType,
		[WeakThis, FieldDefenseId](ABuildingExpansion* SpawnedExpansion)
		{
			if (not WeakThis.IsValid())
			{
				if (IsValid(SpawnedExpansion))
				{
					SpawnedExpansion->Destroy();
				}
				return;
			}
			WeakThis->OnFieldDefenseExpansionSpawned(FieldDefenseId, SpawnedExpansion);
		});
	if (bIsRequested)
	{
		return;
	}
	RTSFunctionLibrary::ReportError("Could not request the expansion of a field defense; the item is refunded."
		"\n Expansion: " + Global_GetBxpTypeEnumAsString(BxpType) +
		"\n Owner: " + GetOwnerNameForError());
	RemoveFieldDefenseItemFromQueue(FieldDefenseId, true);
}

void UTrainerComponent::OnFieldDefenseExpansionSpawned(const int32 FieldDefenseId,
                                                       ABuildingExpansion* SpawnedExpansion)
{
	FFieldDefensePlacement* Placement = M_FieldDefenses.FindPlacement(FieldDefenseId);
	if (not Placement)
	{
		// The item was cancelled while its expansion was loading.
		if (IsValid(SpawnedExpansion))
		{
			SpawnedExpansion->Destroy();
		}
		return;
	}
	if (not IsValid(SpawnedExpansion))
	{
		RTSFunctionLibrary::ReportError("The expansion of a field defense failed to spawn; the item is refunded."
			"\n Expansion: " + Global_GetBxpTypeEnumAsString(Placement->BxpType) +
			"\n Owner: " + GetOwnerNameForError());
		RemoveFieldDefenseItemFromQueue(FieldDefenseId, true);
		return;
	}
	StartFieldDefenseConstruction(FieldDefenseId, *Placement, SpawnedExpansion);
}

void UTrainerComponent::StartFieldDefenseConstruction(
	const int32 FieldDefenseId,
	FFieldDefensePlacement& Placement,
	ABuildingExpansion* Expansion)
{
	Placement.Expansion = Expansion;
	Placement.State = EFieldDefenseConstructionState::Constructing;
	const FVector Location = Placement.Location;
	const FRotator Rotation = Placement.Rotation;
	AStaticPreviewMesh* StaticPreview = Placement.StaticPreview.Get();
	Placement.StaticPreview.Reset();
	// The expansion takes over the tiles the planned preview reserved, so it takes up the squares shown in green.
	FStaticPreviewReservedTiles ReservedTiles;
	if (IsValid(StaticPreview))
	{
		ReservedTiles = StaticPreview->GetReservedTiles();
		// Units of this trainer's owner that walked onto the spot while it waited for its turn make room for the
		// construction.
		FMoveUnitsFromConstruction::MoveOverlappingUnitsOfPlayerAwayFromConstruction(
			this, StaticPreview, Rotation, TrainerComponentPrivate::GetResourcePlayerOfTrainer(GetOwner()));
		StaticPreview->Destroy();
	}
	Expansion->StartFieldDefenseConstruction(Location, Rotation);
	if (ReservedTiles.TileCenters.Num() > 0)
	{
		Expansion->ReservePlacementTiles(ReservedTiles.TileCenters, ReservedTiles.TileStep, ReservedTiles.CenterHeight);
	}

	const FTrainingQueueItem* ActiveItem = M_TTrainingQueue.Peek();
	const bool bIsActiveItem = ActiveItem && ActiveItem->FieldDefenseId == FieldDefenseId;
	if (not bIsActiveItem || GetIsActiveItemWaitingOnHold())
	{
		// Put on hold while its expansion loaded: the pit stands at its spot but does not build.
		FTrainingQueueItem HeldItem;
		if (FindQueueItemOfFieldDefense(FieldDefenseId, HeldItem))
		{
			SyncFieldDefenseProgressOfItem(HeldItem, true);
		}
		RefreshTrainingMenuIfPrimary();
		return;
	}
	if (M_TrainingEnabled.bIsQueueOnPause)
	{
		SyncActiveFieldDefenseProgress(true);
		return;
	}
	// Restarting the queue clock lines its ticks, the trainer's bar and the menu clock up with the construction.
	StartQueueTimer(true);
	RefreshTrainingMenuIfPrimary();
}

void UTrainerComponent::SyncActiveFieldDefenseProgress(const bool bIsPaused)
{
	const FTrainingQueueItem* ActiveItem = M_TTrainingQueue.Peek();
	if (not ActiveItem)
	{
		return;
	}
	SyncFieldDefenseProgressOfItem(*ActiveItem, bIsPaused);
}

void UTrainerComponent::SyncFieldDefenseProgressOfItem(const FTrainingQueueItem& Item, const bool bIsPaused)
{
	if (not Item.GetIsFieldDefense() || Item.TotalTrainingTime <= 0)
	{
		return;
	}
	const FFieldDefensePlacement* Placement = M_FieldDefenses.FindPlacement(Item.FieldDefenseId);
	if (not Placement || Placement->State != EFieldDefenseConstructionState::Constructing)
	{
		return;
	}
	ABuildingExpansion* Expansion = Placement->Expansion.Get();
	if (not IsValid(Expansion))
	{
		return;
	}
	const float TotalTime = static_cast<float>(Item.TotalTrainingTime);
	const float ElapsedTime = static_cast<float>(Item.TotalTrainingTime - Item.RemainingTrainingTime);
	Expansion->SyncFieldDefenseConstructionProgress(TotalTime, ElapsedTime, bIsPaused);
}

bool UTrainerComponent::FindQueueItemOfFieldDefense(const int32 FieldDefenseId, FTrainingQueueItem& OutItem)
{
	TArray<FTrainingQueueItem> Items;
	RTSQueueHelpers::DrainQueueToArray(M_TTrainingQueue, Items);
	RTSQueueHelpers::RequeueFromArray(M_TTrainingQueue, Items);
	const FTrainingQueueItem* FoundItem = Items.FindByPredicate([FieldDefenseId](const FTrainingQueueItem& Item)
	{
		return Item.FieldDefenseId == FieldDefenseId;
	});
	if (not FoundItem)
	{
		return false;
	}
	OutItem = *FoundItem;
	return true;
}

void UTrainerComponent::PropagateFinishedFieldDefenseToTrainer(const FTrainingQueueItem& FinishedItem)
{
	const FFieldDefensePlacement* Placement = M_FieldDefenses.FindPlacement(FinishedItem.FieldDefenseId);
	ABuildingExpansion* Expansion = Placement ? Placement->Expansion.Get() : nullptr;
	M_FieldDefenses.ReleaseFinishedPlacement(FinishedItem.FieldDefenseId);
	if (not RTSFunctionLibrary::RTSIsValid(Expansion))
	{
		// Destroyed in the last second of its construction; the check that removes lost constructions missed it.
		return;
	}
	Expansion->SetPaidFieldDefenseCost(FinishedItem.TotalResourceCosts);
	Expansion->FinishFieldDefenseConstruction();
	if (GetIsValidOwningTrainer())
	{
		M_OwningTrainer->OnTrainingComplete(FinishedItem.ItemID, Expansion);
	}
}

void UTrainerComponent::RemoveFieldDefensesWithLostConstruction()
{
	// Collect first: every removal changes the placements.
	const TArray<int32> LostFieldDefenseIds = M_FieldDefenses.GetIdsWithLostConstruction();
	for (const int32 LostFieldDefenseId : LostFieldDefenseIds)
	{
		// The pit was destroyed by the enemy; like a regular expansion its paid construction is lost.
		constexpr bool bRefundPaidProgress = false;
		RemoveFieldDefenseItemFromQueue(LostFieldDefenseId, bRefundPaidProgress);
	}
}

void UTrainerComponent::RemoveFieldDefenseItemFromQueue(const int32 FieldDefenseId, const bool bRefundPaidProgress)
{
	TArray<FTrainingQueueItem> Items;
	if (FRTSPlayers::HasMatchRoles())
	{
		FRTSOwnerView::InvalidateQueue(*this);
	}
	RTSQueueHelpers::DrainQueueToArray(M_TTrainingQueue, Items);
	const int32 RemovedIndex = Items.IndexOfByPredicate([FieldDefenseId](const FTrainingQueueItem& Item)
	{
		return Item.FieldDefenseId == FieldDefenseId;
	});
	if (RemovedIndex == INDEX_NONE)
	{
		RTSQueueHelpers::RequeueFromArray(M_TTrainingQueue, Items);
		M_FieldDefenses.DestroyPlacement(FieldDefenseId);
		return;
	}
	const FTrainingQueueItem RemovedItem = Items[RemovedIndex];
	const bool bRemovedActiveItem = RemovedIndex == 0;
	Items.RemoveAt(RemovedIndex);
	RTSQueueHelpers::RequeueFromArray(M_TTrainingQueue, Items);

	if (bRefundPaidProgress)
	{
		RefundManualRemoval(RemovedItem);
	}
	UnregisterRequirementSnapshot(RemovedItem.RequirementKey);
	RTSQueueHelpers::DecrementQueueCountFor(RemovedItem.ItemID, M_TQueueCounts);
	M_FieldDefenses.DestroyPlacement(FieldDefenseId);
	if (GetIsValidOwningTrainer())
	{
		M_OwningTrainer->OnTrainingCancelled(RemovedItem.ItemID, bRemovedActiveItem);
	}
	if (bRemovedActiveItem)
	{
		StartNextItemAfterRemoval();
	}
	RefreshTrainingMenuIfPrimary();
}

void UTrainerComponent::StartNextItemAfterRemoval()
{
	// The next item recalculates whether the player can pay for it.
	bM_AtInsufficientResources = false;
	if (M_TTrainingQueue.IsEmpty())
	{
		StopQueueTimer(EStopTrainingQueueTimerReason::QueueCompleted_StopProgressBar);
	}
	else
	{
		StopQueueTimer(EStopTrainingQueueTimerReason::QueuePaused_RemovedActive_ResetProgressBar_QueueNotEmpty);
		if (not M_TrainingEnabled.bIsQueueOnPause)
		{
			StartQueueTimer(false);
		}
	}
}

void UTrainerComponent::FinishRailCar()
{
	const FTrainingQueueItem Car = *M_TTrainingQueue.Peek();
	FText Refusal;
	const EShieldRailCarDelivery Delivery = ShieldRailCarQueue::Deliver(*this, Car.ItemID, Refusal);
	if (Delivery == EShieldRailCarDelivery::Waiting)
	{
		// The next queue tick asks again.
		return;
	}
	if (Delivery == EShieldRailCarDelivery::Delivered)
	{
		TrainingCompleteRemoveFromQueue();
		return;
	}
	if (FRTSPlayers::HasMatchRoles())
	{
		FRTSOwnerView::InvalidateQueue(*this);
	}
	M_TTrainingQueue.Pop();
	RefundManualRemoval(Car);
	UnregisterRequirementSnapshot(Car.RequirementKey);
	RTSQueueHelpers::DecrementQueueCountFor(Car.ItemID, M_TQueueCounts);
	if (GetIsValidOwningTrainer())
	{
		constexpr bool bRemovedActiveItem = true;
		M_OwningTrainer->OnTrainingCancelled(Car.ItemID, bRemovedActiveItem);
	}
	StartNextItemAfterRemoval();
	RefreshTrainingMenuIfPrimary();
	if (GetIsValidPlayerController())
	{
		M_PlayerController->DisplayErrorText(Refusal);
	}
}

void UTrainerComponent::DestroyFieldDefensesOfRemovedItems(
	const TArray<FTrainingQueueItem>& ItemsBeforeRemoval,
	const TArray<FTrainingQueueItem>& KeptItems)
{
	for (const FTrainingQueueItem& ItemBeforeRemoval : ItemsBeforeRemoval)
	{
		if (not ItemBeforeRemoval.GetIsFieldDefense())
		{
			continue;
		}
		const int32 FieldDefenseId = ItemBeforeRemoval.FieldDefenseId;
		const bool bIsKept = KeptItems.ContainsByPredicate([FieldDefenseId](const FTrainingQueueItem& KeptItem)
		{
			return KeptItem.FieldDefenseId == FieldDefenseId;
		});
		if (not bIsKept)
		{
			M_FieldDefenses.DestroyPlacement(FieldDefenseId);
		}
	}
}

bool UTrainerComponent::RemoveLastQueueItemOfOption(
	const FTrainingOption& TrainingOption,
	bool& bOutRemovedActiveItem,
	EAsyncTrainingRequestState& OutRequestStateOfRemovedActiveItem,
	FTrainingQueueItem& OutRemovedItem)
{
	if (FRTSControllerBinding::ReadOnly(this))
	{
		return false;
	}
	// Drain into an array.
	TArray<FTrainingQueueItem> Items;
	FTrainingQueueItem Item;
	if (FRTSPlayers::HasMatchRoles())
	{
		FRTSOwnerView::InvalidateQueue(*this);
	}
	while (M_TTrainingQueue.Dequeue(Item))
	{
		Items.Add(Item);
	}
	if (Items.Num() == 0) return false;

	// Find last match
	int32 LastMatchIdx = INDEX_NONE;
	for (int32 i = Items.Num() - 1; i >= 0; --i)
	{
		if (Items[i].ItemID == TrainingOption)
		{
			LastMatchIdx = i;
			break;
		}
	}
	if (LastMatchIdx == INDEX_NONE)
	{
		for (auto& E : Items) M_TTrainingQueue.Enqueue(E);
		return false;
	}

	// Was this removed item the Active item?
	bOutRemovedActiveItem = (LastMatchIdx == 0);
	if (bOutRemovedActiveItem)
	{
		OutRequestStateOfRemovedActiveItem = Items[0].AsyncRequestState;
	}

	// Capture removed item (for refund) and re-enqueue others
	OutRemovedItem = Items[LastMatchIdx];
	for (int32 i = 0; i < Items.Num(); ++i)
	{
		if (i == LastMatchIdx) continue;
		M_TTrainingQueue.Enqueue(Items[i]);
	}
	return true;
}


void UTrainerComponent::DestroySpawnedActor()
{
	if (IsValid(M_SpawnedActor))
	{
		M_SpawnedActor->Destroy();
	}
	M_SpawnedActor = nullptr;
}

void UTrainerComponent::CancelAsyncLoadingRequest(EAsyncTrainingRequestState State)
{
	switch (State)
	{
	case EAsyncTrainingRequestState::Async_NoTrainingRequest:
	case EAsyncTrainingRequestState::Async_SpawningFailed:
		return;

	case EAsyncTrainingRequestState::Async_LoadingAsset:
		if (ARTSAsyncSpawner* Spawner = GetAsyncSpawner())
		{
			Spawner->CancelLoadRequestForTrainer(this);
			RTSFunctionLibrary::ReportError("We cancel the load request for this trainer");
		}
		break;
	case EAsyncTrainingRequestState::Async_TrainingSpawned:
		DestroySpawnedActor();
		RTSFunctionLibrary::ReportError("Destroying actor as we cancel the training request"
			"\n in function UTrainerComponent::CancelAsyncLoadingRequest");
	}
}

bool UTrainerComponent::GetSpawnTransform(FTransform& OutTransform) const
{
	if (IsValid(M_TrainerSettings.ExitComponent))
	{
		OutTransform = M_TrainerSettings.ExitComponent->GetComponentTransform();
		OutTransform.SetLocation(GetValidSpawnPoint(OutTransform.GetLocation()));
		return true;
	}
	if (not IsValid(M_TrainerSettings.TrainingMesh))
	{
		RTSFunctionLibrary::ReportNullErrorComponent(
			this,
			"TrainingMesh on TrainerSettings struct",
			"UTrainerComponent::GetSpawnTransform");
		return false;
	}

	if (not M_TrainerSettings.TrainingMesh->DoesSocketExist(M_TrainerSettings.SpawnSocketName))
	{
		RTSFunctionLibrary::ReportError(
			"Spawn socket does not exist on training mesh."
			"\n in function UTrainerComponent::GetSpawnTransform"
			"\n Trainer component at: " + GetOwnerNameForError() +
			"socket name: " + M_TrainerSettings.SpawnSocketName.ToString());
		return false;
	}

	OutTransform = M_TrainerSettings.TrainingMesh->GetSocketTransform(M_TrainerSettings.SpawnSocketName);
	bool bWasSuccessful = false;
	OutTransform.SetLocation(RTSFunctionLibrary::GetLocationProjected(this, OutTransform.GetLocation(), true,
	                                                                  bWasSuccessful,
	                                                                  1));
	if (not bWasSuccessful)
	{
		RTSFunctionLibrary::ReportError("Failed to project spawn location to navmesh."
			"\n in function UTrainerComponent::GetSpawnTransform");
	}
	return true;
}


FVector UTrainerComponent::GetDefaultWayPoint() const
{
	if (IsValid(M_TrainerSettings.ExitComponent))
	{
		constexpr double RoomInFrontOfExit = 900.0;
		return M_TrainerSettings.ExitComponent->GetComponentLocation() +
			M_TrainerSettings.ExitComponent->GetForwardVector() * RoomInFrontOfExit;
	}
	if (IsValid(M_TrainerSettings.TrainingMesh) &&
		M_TrainerSettings.TrainingMesh->DoesSocketExist(M_TrainerSettings.DefaultWayPointSocketName))
	{
		return M_TrainerSettings.TrainingMesh->GetSocketLocation(M_TrainerSettings.DefaultWayPointSocketName);
	}

	RTSFunctionLibrary::ReportNullErrorComponent(
		this,
		"TrainingMesh on TrainerSettings struct or DefaultWayPointSocketName not found.",
		"UTrainerComponent::GetDefaultWayPoint");

	FTransform Spawn;
	if (GetSpawnTransform(Spawn))
	{
		constexpr float DefaultForwardWaypointOffset = 500.f; // 5m in front of spawn location
		return Spawn.GetLocation() + Spawn.GetRotation().GetForwardVector() * DefaultForwardWaypointOffset;
	}
	return FVector::ZeroVector;
}

FVector UTrainerComponent::GetValidSpawnPoint(const FVector& DesiredPoint) const
{
	UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (not NavSys)
	{
		return DesiredPoint;
	}

	FNavLocation NavLocation;
	const bool bFoundValidPoint =
		NavSys->ProjectPointToNavigation(DesiredPoint, NavLocation, FVector(500.f, 500.f, 500.f));

	return bFoundValidPoint ? NavLocation.Location : DesiredPoint;
}


bool UTrainerComponent::GetIsValidProgressionBar() const
{
	if (M_OwnerProgressBar.IsValid())
	{
		return true;
	}
	const FString Name = GetName();
	RTSFunctionLibrary::ReportError(
		"Invalid progression bar on training component For: " + Name);
	return false;
}

bool UTrainerComponent::GetIsValidPlayerResourceManager() const
{
	if (not FRTSPlayers::HasMatchRoles() && M_PlayerResourceManager.IsValid())
	{
		return true;
	}
	// A trainer that got its player after BeginPlay (a dropped or captured building) finds that player's manager here.
	const int32 TrainerPlayer = TrainerComponentPrivate::GetResourcePlayerOfTrainer(GetOwner());
	if (UPlayerResourceManager* ResourceManager = FRTSPlayerStates::GetResourceManagerOfPlayer(this, TrainerPlayer))
	{
		const_cast<UTrainerComponent*>(this)->M_PlayerResourceManager = ResourceManager;
		return true;
	}
	const FString Owner = GetOwnerNameForError();
	RTSFunctionLibrary::ReportError("PlayerResourceManager is not valid when attempting to access it."
		"\n in function UTrainerComponent::GetIsValidPlayerResourceManager"
		"\n Owner: " + Owner);
	return false;
}

void UTrainerComponent::UpdateUIQueueForInsufficientResourceState(
	const bool bAtInsufficientResources,
	const FTrainingQueueItem& ActiveItem)
{
	NetNoteTraining();
	// The pit under construction stops and resumes together with the queue.
	SyncActiveFieldDefenseProgress(bAtInsufficientResources);

	// Always update the progress bar, independent of primary selection.
	if (GetIsValidProgressionBar())
	{
		if (bAtInsufficientResources)
		{
			constexpr bool bHideBarWhilePaused = false;
			M_OwnerProgressBar->PauseProgressBar(bHideBarWhilePaused);
		}
		else
		{
			// Resumes if paused; starts fresh if needed.
			M_OwnerProgressBar->StartProgressBar(ActiveItem.RemainingTrainingTime);
		}
	}

	// Only the menu clock needs the primary-trainer gate.
	if (GetIsPrimarySelected())
	{
		M_TrainingMenuManager->UpdateUIClockAtInsufficientResources(
			bAtInsufficientResources,
			ActiveItem.WidgetIndex,
			GetActiveItemClockSecondsLeft(),
			ActiveItem.ItemID,
			this);
	}
}

void UTrainerComponent::DebugTrainingComp(const FString& Message, const FColor& Color) const
{
	if constexpr (DeveloperSettings::Debugging::GTrainingComponent_Compile_DebugSymbols)
	{
		RTSFunctionLibrary::PrintString(Message, Color);
	}
}

void UTrainerComponent::RefundManualRemoval(const FTrainingQueueItem& RemovedItem) const
{
	if (!GetIsValidPlayerResourceManager())
	{
		return;
	}

	// Use the shared helper to compute and refund paid amounts.
	RTSQueueHelpers::RefundQueueItemProgress(RemovedItem, M_PlayerResourceManager.Get());
}


void UTrainerComponent::InitTrainerComp_StartRequirementCheckTimer()
{
	// A client removes and refunds no queue items: the queue comes from the host.
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	if (const UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_RequirementCheckHandle);
		World->GetTimerManager().SetTimer(
			M_RequirementCheckHandle,
			this,
			&UTrainerComponent::CheckRequirementsAndRefreshUI,
			1.f,
			true
		);
	}
}


void UTrainerComponent::BeginPlay_InitPlayerResourceManager()
{
	// Copies are populated by the owner view. Only the authoritative trainer debits a wallet.
	if (FRTSPlayers::HasMatchRoles() && FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	const int32 TrainerPlayer = TrainerComponentPrivate::GetResourcePlayerOfTrainer(GetOwner());
	if (not FRTSPlayerStates::HasPlayerState(this, TrainerPlayer))
	{
		// The trainer of an AI or neutral building: no resources to pay from, and it never touches another player's.
		return;
	}
	M_PlayerResourceManager = FRTSPlayerStates::GetResourceManagerOfPlayer(this, TrainerPlayer);
	// Validity check.
	(void)GetIsValidPlayerResourceManager();
}

void UTrainerComponent::BeginPlay_InitPlayerController()
{
	if (APlayerController* PlayerController = UGameplayStatics::GetPlayerController(this, 0))
	{
		if (ACPPController* CPPController = Cast<ACPPController>(PlayerController))
		{
			M_PlayerController = CPPController;
		}
	}
	// Valicity check.
	(void)GetIsValidPlayerController();
}


bool UTrainerComponent::RemoveLastInstanceOfTypeFromQueue(const FTrainingOption& TrainingID)
{
	if (FRTSControllerBinding::ReadOnly(this))
	{
		return false;
	}
	if (not M_TrainingEnabled.bIsAbleToTrain)
	{
		RTSFunctionLibrary::ReportError("cannot remove from queue as training queue is disabled!" + GetName());
		return false;
	}
	if (not GetIsValidOwningTrainer())
	{
		return false;
	}
	// The training menu cancels an option only once it is on hold, so nothing trains it while it leaves the queue.
	if (not M_TrainingEnabled.bIsQueueOnPause && not GetIsOptionOnHold(TrainingID))
	{
		const FString OwnerName = GetOwnerNameForError();
		RTSFunctionLibrary::ReportError("Attempted to remove item from queue while the queue is not paused and the "
			"option is not on hold.\n this is not supported."
			"\n Training comp: " + GetName() +
			"\n Owner: " + OwnerName);
		return false;
	}

	bool bRemovedActiveItem = false;
	EAsyncTrainingRequestState RemovedActiveState = EAsyncTrainingRequestState::Async_NoTrainingRequest;
	FTrainingQueueItem RemovedItem;

	const bool bFoundOption = RemoveLastQueueItemOfOption(
		TrainingID, bRemovedActiveItem, RemovedActiveState, RemovedItem);

	DebugTrainingComp("After removing item from queue, we have: ");
	DebugPrintQueueLayout();

	if (not bFoundOption)
	{
		return false;
	}

	// Refund any progress already paid
	RefundManualRemoval(RemovedItem);

	// Remove the requirement snapshot if present
	UnregisterRequirementSnapshot(RemovedItem.RequirementKey);

	// A cancelled field defense takes its preview, or its unfinished pit, with it.
	if (RemovedItem.GetIsFieldDefense())
	{
		M_FieldDefenses.DestroyPlacement(RemovedItem.FieldDefenseId);
	}

	// Notify trainer & adjust counts
	M_OwningTrainer->OnTrainingCancelled(TrainingID, bRemovedActiveItem);
	M_TQueueCounts.FindOrAdd(TrainingID) = FMath::Max(M_TQueueCounts[TrainingID] - 1, 0);


	if (bRemovedActiveItem)
	{
		// if there’s nothing left at all we kill the progress bar.
		if (M_TTrainingQueue.IsEmpty())
		{
			StopQueueTimer(EStopTrainingQueueTimerReason::QueueCompleted_StopProgressBar);
		}
		else
		{
			// otherwise, reset the progress bar as it is paused for an item type that is no longer in the queue.
			StopQueueTimer(EStopTrainingQueueTimerReason::QueuePaused_RemovedActive_ResetProgressBar_QueueNotEmpty);
			if (not M_TrainingEnabled.bIsQueueOnPause)
			{
				// The cancelled head was on hold; the first item that is not on hold trains next.
				StartQueueTimer(false);
			}
		}

		// Make sure that for the next item in the queue we do not have a resource issue at the start; rather,
		// let it be recalculated for  this new item at the UpdateQueue tick.
		bM_AtInsufficientResources = false;
		M_ActiveItemShortfall = EPlayerError::Error_None;
		// The cancelled head may have waited for its unit to load; the next item must not wait for that load.
		M_WaitForLoadingAsset = false;

		// also cancel any in‐flight async load for that active item
		CancelAsyncLoadingRequest(RemovedActiveState);
	}
	// Expected to be primary as this action can only be called from the training menu manager.
	if (EnsureIsPrimarySelected())
	{
		M_TrainingMenuManager->RequestRefreshTrainingUI(this);
	}
	return bFoundOption;
}

TMap<FTrainingOption, int32> UTrainerComponent::GetCurrentTrainingQueueState(
	int32& OutActiveTrainingOptionIndex,
	int32& OutTimeRemaining, bool& OutbIsPausedByResourceInsufficiency) const
{
	if (!M_TTrainingQueue.IsEmpty())
	{
		// Look at the item at the tail.
		const FTrainingQueueItem* ActiveItem = M_TTrainingQueue.Peek();
		OutActiveTrainingOptionIndex = ActiveItem->WidgetIndex;
		OutTimeRemaining = ActiveItem->RemainingTrainingTime;
	}
	else
	{
		OutActiveTrainingOptionIndex = INDEX_NONE;
		OutTimeRemaining = 0;
	}
	OutbIsPausedByResourceInsufficiency = bM_AtInsufficientResources;
	return M_TQueueCounts;
}

TArray<FTrainingOption> UTrainerComponent::GetTrainingOptions() const
{
	return M_TTrainingOptions;
}

ARTSAsyncSpawner* UTrainerComponent::GetAsyncSpawner() const
{
	if (not GetIsValidPlayerController())
	{
		return nullptr;
	}
	if (ARTSAsyncSpawner* Spawner = M_PlayerController->GetRTSAsyncSpawner())
	{
		return Spawner;
	}
	RTSFunctionLibrary::ReportError("Could not obtain valid spawner"
		"\n in function UTrainerComponent::GetAsyncSpawner");
	return nullptr;
}


void UTrainerComponent::StartQueueTimer(const bool bIsStartAfterPause)
{
	if (FRTSControllerBinding::ReadOnly(this))
	{
		return;
	}
	// A client trains nothing: no queue timer, so no payment, no progress and no spawn. The bar is not started
	// either, it would show progress the host did not make.
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	NetNoteTraining();
	if (const UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_QueueHandle);
		World->GetTimerManager().SetTimer(M_QueueHandle, this, &UTrainerComponent::UpdateQueue,
		                                       TrainerQueueTiming::QueueTickSeconds, true);
	}
	if (M_TTrainingQueue.IsEmpty())
	{
		return;
	}
	// The item that starts is the first one the player did not put on hold.
	const bool bPassedHeldItems = BringFirstReleasedItemToFront();
	if (GetIsActiveItemWaitingOnHold())
	{
		HoldActiveItemProgress();
		return;
	}
	FTrainingQueueItem* ActiveItem = M_TTrainingQueue.Peek();
	if (bPassedHeldItems && GetIsValidProgressionBar())
	{
		// The bar may still be paused at the held item's progress; the new item starts its own.
		M_OwnerProgressBar->ResetProgressBarKeepVisible();
	}
	if (ActiveItem && GetIsValidProgressionBar() && ActiveItem->RemainingTrainingTime > 0)
	{
		M_OwnerProgressBar->StartProgressBar(ActiveItem->RemainingTrainingTime);
	}

	if ((not bIsStartAfterPause || bPassedHeldItems) && M_OwningTrainer.IsValid())
	{
		M_OwningTrainer->OnTrainingProgressStartedOrResumed(ActiveItem->ItemID);
	}
	SyncActiveFieldDefenseProgress(M_TrainingEnabled.bIsQueueOnPause);
	RequestActiveFieldDefenseIfPlanned();
}

void UTrainerComponent::StopQueueTimer(const EStopTrainingQueueTimerReason Reason)
{
	NetNoteTraining(Reason != EStopTrainingQueueTimerReason::QueuePaused_PauseProgressBar);
	if (const UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_QueueHandle);
	}
	if (Reason == EStopTrainingQueueTimerReason::QueuePaused_PauseProgressBar)
	{
		// The pit under construction holds still together with the queue.
		SyncActiveFieldDefenseProgress(true);
	}
	if (not GetIsValidProgressionBar())
	{
		return;
	}
	if (Reason == EStopTrainingQueueTimerReason::QueuePaused_PauseProgressBar)
	{
		constexpr bool bHideBarWhilePaused = false;
		M_OwnerProgressBar->PauseProgressBar(bHideBarWhilePaused);
		return;
	}
	if (Reason == EStopTrainingQueueTimerReason::QueueCompleted_StopProgressBar)
	{
		M_OwnerProgressBar->StopProgressBar();
		return;
	}
	if (Reason == EStopTrainingQueueTimerReason::QueuePaused_RemovedActive_ResetProgressBar_QueueNotEmpty)
	{
		// Reset any progress and pause states as the active item was removed.
		M_OwnerProgressBar->ResetProgressBarKeepVisible();
		return;
	}
	RTSFunctionLibrary::ReportError("Trainer comp asked to stop the progress bar but did not provide a valid reason."
		"Reason as integer: " + FString::FromInt(static_cast<int32>(Reason)));
}

void UTrainerComponent::UpdateQueue()
{
	if (FRTSControllerBinding::ReadOnly(this))
	{
		return;
	}
	TRACE_CPUPROFILER_EVENT_SCOPE(Training_UpdateQueue);
	if (!M_TTrainingQueue.IsEmpty() && !M_WaitForLoadingAsset)
	{
		if (GetIsActiveItemWaitingOnHold())
		{
			// Every queued item waits on hold; the player releases one from the training menu.
			return;
		}
		FTrainingQueueItem* ActiveItem = M_TTrainingQueue.Peek();
		const bool bIsRailCar = ShieldRailCarQueue::GetIsCar(ActiveItem->ItemID);
		if (bIsRailCar && ActiveItem->RemainingTrainingTime <= 0)
		{
			// Built and paid: it only waits until the hall is free.
			FinishRailCar();
			return;
		}
		// A field defense neither pays nor trains before its pit stands at the planned spot.
		if (not UpdateQueue_GetIsActiveItemReadyToTrain(*ActiveItem))
		{
			return;
		}
		// Attempt to pay for this second of training.
		if (not UpdateQueue_PauseQueueInsufficientResources(ActiveItem))
		{
			// We cannot continue subtracting time as the player is out of resources.
			bM_AtInsufficientResources = true;
			M_ActiveItemShortfall = GetItemTickShortfall(*ActiveItem);
			// The remaining time will not be altered; pause the UI clock with current remaining time.
			UpdateUIQueueForInsufficientResourceState(true, *ActiveItem);
			ShowFieldDefenseInsufficientResourcesText(*ActiveItem);
			return;
		}
		ActiveItem->RemainingTrainingTime--;
		if (bM_AtInsufficientResources)
		{
			// The queue was paused by resource insufficiency before and is now started again; the time for this tick
			// is already updated -> set the UI clock to this remaining time and unpause it.
			bM_AtInsufficientResources = false;
			M_ActiveItemShortfall = EPlayerError::Error_None;
			UpdateUIQueueForInsufficientResourceState(false, *ActiveItem);
		}
		// The pit under construction shows the progress this tick paid for.
		SyncActiveFieldDefenseProgress(false);
		// Starts spawning the item if not spawning yet and time remaining is below threshold.
		DetermineSpawnActiveItem(ActiveItem);


		if (ActiveItem->RemainingTrainingTime <= 0)
		{
			if (bIsRailCar)
			{
				FinishRailCar();
				return;
			}
			if (ActiveItem->AsyncRequestState == Async_LoadingAsset)
			{
				// The queue will stop updating until this flag is reset.
				M_WaitForLoadingAsset = true;
				return;
			}
			// Propagates loaded asset and updates UI if needed.
			TrainingCompleteRemoveFromQueue();
		}
	}
	else
	{
		DebugTrainingComp("Waiting for asset to load");
	}
}

bool UTrainerComponent::UpdateQueue_PauseQueueInsufficientResources(FTrainingQueueItem* ActiveQueueItem) const
{
	if (!EnsureActiveItemIsValid(ActiveQueueItem))
	{
		return false;
	}

	// Calculate the tick cost for this second
	TMap<ERTSResourceType, int32> TickCost;
	if (GetCanPayForItemTick(ActiveQueueItem, TickCost))
	{
		// Attempt to pay; if successful, consume resources and continue
		if (PayForItemTick(ActiveQueueItem, TickCost))
		{
			DebugTrainingComp("Queue Tick Payed", FColor::Green);
			return true;
		}
		// Shouldn't happen: check passed but pay failed
		RTSFunctionLibrary::ReportError("Training comp failed to pay for item tick despite passing check"
			"\n See UpdateQueue_PauseQueueInsufficientResources.");
		return false;
	}

	// Not enough resources this tick: pause the queue
	DebugTrainingComp("Queue On insufficientResources", FColor::Red);
	return false;
}

EPlayerError UTrainerComponent::GetItemTickShortfall(const FTrainingQueueItem& ActiveItem) const
{
	if (not GetIsValidPlayerResourceManager())
	{
		return EPlayerError::Error_None;
	}
	TMap<ERTSResourceType, int32> TickCost;
	if (GetCanPayForItemTick(&ActiveItem, TickCost))
	{
		return EPlayerError::Error_None;
	}
	return M_PlayerResourceManager->GetCanPayForCost(TickCost);
}

void UTrainerComponent::ShowFieldDefenseInsufficientResourcesText(const FTrainingQueueItem& ActiveItem)
{
	if (not ActiveItem.GetIsFieldDefense() || not GetIsValidPlayerResourceManager())
	{
		return;
	}
	const FFieldDefensePlacement* Placement = M_FieldDefenses.FindPlacement(ActiveItem.FieldDefenseId);
	if (not Placement || Placement->State != EFieldDefenseConstructionState::Constructing)
	{
		return;
	}
	TMap<ERTSResourceType, int32> TickCost;
	if (GetCanPayForItemTick(&ActiveItem, TickCost))
	{
		return;
	}
	const EPlayerError Shortfall = M_PlayerResourceManager->GetCanPayForCost(TickCost);
	// Paying runs per second, so the tick cost is a small slice: the text says what the rest of the build still needs.
	const int32 TotalTime = FMath::Max(ActiveItem.TotalTrainingTime, 1);
	const int32 RemainingTime = FMath::Clamp(ActiveItem.RemainingTrainingTime, 1, TotalTime);
	const int32 TicksPaid = TotalTime - RemainingTime;
	TMap<ERTSResourceType, int32> RemainingCost;
	for (const TPair<ERTSResourceType, int32>& EachCost : ActiveItem.TotalResourceCosts)
	{
		RemainingCost.Add(EachCost.Key, EachCost.Value - TicksPaid * EachCost.Value / TotalTime);
	}
	const int32 MissingAmount = FInsufficientResourceText::GetMissingAmountToFinish(
		*M_PlayerResourceManager, Shortfall, RemainingCost);
	M_FieldDefenseInsufficientResourceText.TryShow(this, Shortfall, Placement->Location, MissingAmount);
}

bool UTrainerComponent::GetCanPayForItemTick(
	const FTrainingQueueItem* const ActiveQueueItem,
	TMap<ERTSResourceType, int32>& OutCalculatedTickCost) const
{
	if (not GetIsValidPlayerResourceManager() || not EnsureActiveItemIsValid(ActiveQueueItem))
	{
		return false;
	}

	const int32 TotalTime = ActiveQueueItem->TotalTrainingTime;
	const int32 RemainingTime = FMath::Max(ActiveQueueItem->RemainingTrainingTime, 1);
	const int32 TickNumber = TotalTime - RemainingTime + 1;

	// Distribute each resource cost exactly over TotalTime ticks
	for (const auto& Pair : ActiveQueueItem->TotalResourceCosts)
	{
		const ERTSResourceType Resource = Pair.Key;
		const int32 TotalCost = Pair.Value;

		// Amount paid before this tick
		const int32 PaidBefore = (TickNumber - 1) * TotalCost / TotalTime;
		// Amount paid after this tick
		const int32 PaidNow = TickNumber * TotalCost / TotalTime;
		// This tick's cost is the difference, ensuring sum == TotalCost
		const int32 CostThisTick = PaidNow - PaidBefore;

		OutCalculatedTickCost.Add(Resource, CostThisTick);
	}

	// Check if player can pay exactly this tick's cost.
	return M_PlayerResourceManager->GetCanPayForCost(OutCalculatedTickCost) == EPlayerError::Error_None;
}


bool UTrainerComponent::PayForItemTick(
	FTrainingQueueItem* const ActiveQueueItem,
	const TMap<ERTSResourceType, int32>& TickCost) const
{
	if (not GetIsValidPlayerResourceManager() || not EnsureActiveItemIsValid(ActiveQueueItem))
	{
		return false;
	}

	// Consume resources (we've already validated availability).
	M_PlayerResourceManager->PayForCostsNoCheck(TickCost);

	// Subtract the paid cost from the item's remaining cost map
	for (const auto& Entry : TickCost)
	{
		const ERTSResourceType Resource = Entry.Key;
		const int32 PaidAmount = Entry.Value;
		int32& RemainingForResource = ActiveQueueItem->RemainingResourceCosts.FindOrAdd(Resource);
		RemainingForResource = FMath::Max(RemainingForResource - PaidAmount, 0);
	}

	return true;
}


bool UTrainerComponent::EnsureActiveItemIsValid(const FTrainingQueueItem* const ActiveQueueItem) const
{
	if (ActiveQueueItem)
	{
		return true;
	}
	const FString OwnerName = GetOwnerNameForError();
	RTSFunctionLibrary::ReportError("Active item is not valid when checking if it is valid."
		"\n in function UTrainerComponent::EnsureActiveItemIsValid"
		"\n Trainer component at: " + OwnerName);
	return false;
}


void UTrainerComponent::TrainingCompleteRemoveFromQueue()
{
	DebugTrainingComp("Training complete remove from queue", FColor::Green);
	DebugPrintQueueLayout();

	const FTrainingQueueItem FinishedItem = *M_TTrainingQueue.Peek();

	// Accounting
	M_TQueueCounts.FindOrAdd(FinishedItem.ItemID) =
		FMath::Max(M_TQueueCounts[FinishedItem.ItemID] - 1, 0);

	// Physically pop
	if (FRTSPlayers::HasMatchRoles())
	{
		FRTSOwnerView::InvalidateQueue(*this);
	}
	M_TTrainingQueue.Pop();
	NetNoteTraining(true, true);

	// Remove the requirement snapshot for this item
	UnregisterRequirementSnapshot(FinishedItem.RequirementKey);

	// The next item to train is the first one the player did not put on hold.
	(void)BringFirstReleasedItemToFront();
	const bool bIsNextItemWaitingOnHold = GetIsActiveItemWaitingOnHold();

	// Update UI/progress bar, then propagate spawn
	if (const FTrainingQueueItem* NextItem = M_TTrainingQueue.Peek())
	{
		if (M_OwnerProgressBar.IsValid())
		{
			M_OwnerProgressBar->StartProgressBar(NextItem->RemainingTrainingTime);
		}
		if (bIsNextItemWaitingOnHold)
		{
			HoldActiveItemProgress();
		}
	}
	else
	{
		StopQueueTimer(EStopTrainingQueueTimerReason::QueueCompleted_StopProgressBar);
	}

	RefreshTrainingMenuIfPrimary();
	// Notify trainer about the completed item (may run BP logic that hides the old preview, etc.)
	PropagateSpawnedActorToTrainer(FinishedItem);

	//  if the queue continues without pausing, notify that the NEXT item has started/resumed
	if (!M_TrainingEnabled.bIsQueueOnPause && not bIsNextItemWaitingOnHold && M_OwningTrainer.IsValid())
	{
		if (const FTrainingQueueItem* NewActive = M_TTrainingQueue.Peek())
		{
			// This is the new head right after completion; fire the started/resumed hook for it.
			M_OwningTrainer->OnTrainingProgressStartedOrResumed(NewActive->ItemID);
		}
	};
	// A field defense that is next in line starts building now rather than at the next queue tick.
	RequestActiveFieldDefenseIfPlanned();
}

void UTrainerComponent::PropagateSpawnedActorToTrainer(const FTrainingQueueItem FinishedItem)
{
	if (FinishedItem.GetIsFieldDefense())
	{
		PropagateFinishedFieldDefenseToTrainer(FinishedItem);
		return;
	}
	if (ShieldRailCarQueue::GetIsCar(FinishedItem.ItemID))
	{
		// It already stands in the hall, see FinishRailCar.
		if (GetIsValidOwningTrainer())
		{
			M_OwningTrainer->OnTrainingComplete(FinishedItem.ItemID, nullptr);
		}
		return;
	}
	if (not M_OwningTrainer.IsValid())
	{
		RTSFunctionLibrary::ReportError(
			"Owning trainer is not valid when spawning actor."
			"\n in function UTrainerComponent::PropagateSpawnedActorToTrainer"
			"\n We destroy the spawned actor"
			"\n Completed item: " + FinishedItem.ItemID.GetTrainingName());
		DestroySpawnedActor();
		return;
	}

	AActor* TrainedActor = M_SpawnedActor;
	if (FinishedItem.AsyncRequestState == Async_TrainingSpawned && IsValid(TrainedActor))
	{
		MakeActorReadyForSpawn(TrainedActor);
		if (IsValid(TrainedActor) && PDMerge::Core::IsSupportedClass(*TrainedActor))
		{
			PDMerge::Core::MarkPermanentSpawn(*TrainedActor);
		}
		PlayTrainingCompletedVoiceLine(TrainedActor);
		if (FRTSPlayers::HasMatchRoles())
		{
			FRTSOwnerSmoke::TrainingCompleted(*this, *TrainedActor);
		}
		M_OwningTrainer->OnTrainingComplete(FinishedItem.ItemID, TrainedActor);
		M_SpawnedActor = nullptr;
		return;
	}

	RTSFunctionLibrary::ReportError(
		"Spawned actor is not valid while finished item is not waiting for asset."
		"\n in function UTrainerComponent::PropagateSpawnedActorToTrainer"
		"\n We reset all state for this item and continue the queue."
		"\n Completed item: " + FinishedItem.ItemID.GetTrainingName());
	M_SpawnedActor = nullptr;
}


bool UTrainerComponent::GetIsValidPlayerController() const
{
	if (M_PlayerController.IsValid())
	{
		return true;
	}
	const FString Name = GetName();
	RTSFunctionLibrary::ReportError(
		"Invalid PlayerController For: " + Name);
	return false;
}

void UTrainerComponent::MakeActorReadyForSpawn(AActor* ActorToMakeReady) const
{
	if (not IsValid(ActorToMakeReady))
	{
		RTSFunctionLibrary::ReportError("MakeActorReadyForSpawn called with invalid actor.");
		return;
	}

	if (IRTSUnit* RTSUnit = Cast<IRTSUnit>(ActorToMakeReady))
	{
		const FVector Waypoint = GetDesiredRallyPointLocation();

		// Draw debug sphere for visibility (short-lived).
		constexpr float DebugRadius = 60.0f;
		constexpr int32 DebugSegments = 12;
		constexpr float DebugLifeTime = 5.0f;
		constexpr float DebugThickness = 2.0f;
		RTSUnit->OnRTSUnitSpawned(false, M_TrainerSettings.TimeNotSelectable, Waypoint);
		IssueRallyActionToTrainedUnit(ActorToMakeReady, Waypoint);
		return;
	}

	RTSFunctionLibrary::ReportFailedCastError(
		ActorToMakeReady->GetName(),
		"IRTSUnit",
		"UTrainerComponent::MakeActorReadyForSpawn"
		"\n Training component at: " + GetOwnerNameForError());
}


void UTrainerComponent::PlayTrainingCompletedVoiceLine(const AActor* TrainedActor) const
{
	const bool bNetworked = (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::GetIsNetworkedMatch(GetWorld()));
	if (M_TrainerSettings.bIsEnemyTrainer && not bNetworked)
	{
		return;
	}

	if (not IsValid(TrainedActor))
	{
		RTSFunctionLibrary::ReportError(
			"Training completed voice line could not play because the trained actor is invalid."
			"\n in function UTrainerComponent::PlayTrainingCompletedVoiceLine"
			"\n Training component at: " + GetOwnerNameForError());
		return;
	}

	if (not GetIsValidPlayerController())
	{
		return;
	}

	if (bNetworked && not RTSNoticeRouting::RouteTraining(*TrainedActor))
	{
		return;
	}
	constexpr bool bForcePlay = true;
	constexpr bool bQueueIfNotPlayed = true;
	M_PlayerController->PlayVoiceLine(
		TrainedActor,
		ERTSVoiceLine::OnUnitTrained,
		bForcePlay,
		bQueueIfNotPlayed);
}


bool UTrainerComponent::GetIsValidOwningTrainer() const
{
	if (not M_OwningTrainer.IsValid())
	{
		const FString OwnerName = GetOwnerNameForError();
		RTSFunctionLibrary::ReportError("Owning trainer is not valid when attempting to access it."
			"\n in function UTrainerComponent::GetIsValidOwningTrainer"
			"\n Owner: " + OwnerName);
		return false;
	}
	return true;
}

void UTrainerComponent::DetermineSpawnActiveItem(FTrainingQueueItem* ActiveItem)
{
	if (ActiveItem->GetIsFieldDefense())
	{
		// Its expansion was spawned at the planned spot when its turn came; no unit is spawned at the trainer.
		return;
	}
	if (ShieldRailCarQueue::GetIsCar(ActiveItem->ItemID))
	{
		// The rail base makes it, once its time is over.
		return;
	}
	if (ActiveItem->AsyncRequestState == Async_NoTrainingRequest && ActiveItem->RemainingTrainingTime <=
		DeveloperSettings::GamePlay::Training::TimeRemainingStartAsyncLoading)
	{
		if (GetIsValidPlayerController() && M_OwningTrainer.IsValid())
		{
			if (ARTSAsyncSpawner* Spawner = GetAsyncSpawner())
			{
				// The request will only fail if the trainer is already in the queue.
				if (Spawner->AsyncSpawnTrainingOption(
					ActiveItem->ItemID,
					this))
				{
					// It is possible Async instantly loaded the asset, in which case the status is set to spawned!
					// Which is why we only set to loading if the current status is at no request.
					if (ActiveItem->AsyncRequestState == Async_NoTrainingRequest)
					{
						ActiveItem->AsyncRequestState = Async_LoadingAsset;
					}
				}
				else
				{
					ActiveItem->AsyncRequestState = Async_SpawningFailed;
				}
			}
		}
	}
}


void UTrainerComponent::RefreshTrainingMenuIfPrimary(
) const
{
	if (not GetIsPrimarySelected())
	{
		return;
	}
	M_TrainingMenuManager->RequestRefreshTrainingUI(this);
}


void UTrainerComponent::OnOptionSpawned(
	AActor* SpawnedActor,
	const FTrainingOption Option)
{
	if (IsValid(SpawnedActor))
	{
		M_SpawnedActor = SpawnedActor;

		if (FTrainingQueueItem* Head = M_TTrainingQueue.Peek())
		{
			Head->AsyncRequestState = Async_TrainingSpawned;
		}
		else
		{
			// Queue was cleared (likely by requirement removals); drop the spawn safely.
			RTSFunctionLibrary::ReportError("Async spawn completed but queue was empty; destroying spawned actor.");
			DestroySpawnedActor();
			return;
		}
		if (M_OwningTrainer.IsValid())
		{
			FTransform SpawnTransform;
			if (GetSpawnTransform(SpawnTransform))
			{
				DebugTrainingComp("Z value of teleport to training location: " + FString::SanitizeFloat(
					                  SpawnTransform.GetLocation().Z), FColor::Purple);
				SpawnedActor->TeleportTo(SpawnTransform.GetLocation(),
				                         SpawnTransform.GetRotation().Rotator(),
				                         false,
				                         true);
				OnSpawnedActorCheckForSquadController(SpawnedActor, SpawnTransform.GetLocation());
				// Expansion bonuses on what this building trains (Schuerzen rack), before the tank's modules finalize.
				if (USchuerzenRackBonusSubsystem* SchuerzenBonus = GetWorld()
					                                                    ? GetWorld()->GetSubsystem<USchuerzenRackBonusSubsystem>()
					                                                    : nullptr)
				{
					(void)SchuerzenBonus->OnUnitSpawnedAtTrainer(GetOwner(), SpawnedActor);
				}
			}
			else
			{
				RTSFunctionLibrary::ReportError("Spawn Transform not found, destroying spawned actor.");
				DestroySpawnedActor();
			}
		}
		else
		{
			RTSFunctionLibrary::ReportError("Owning trainer is not valid when spawning actor."
				"\n in function UTrainerComponent::OnOptionSpawned"
				"\n We destroy the spawned actor");
			DestroySpawnedActor();
		}
	}
	else
	{
		M_TTrainingQueue.Peek()->AsyncRequestState = Async_SpawningFailed;
	}
	if (M_WaitForLoadingAsset)
	{
		// Complete training for waiting item.
		TrainingCompleteRemoveFromQueue();
	}
	M_WaitForLoadingAsset = false;
}

void UTrainerComponent::SetTrainingEnabled(const bool bIsAbleToTrain)
{
	// Pause the queue if we cannot train anymore.
	SetPauseQueue(not bIsAbleToTrain);
	if (not bIsAbleToTrain)
	{
		// The training component is disabled meaning that the owning nomadic vehicle will convert, because pausing the
		// queue pauses the progressbar but this bar is needed for the nomadic vehicle we reset the pause on the bar here.
		if (GetIsValidProgressionBar())
		{
			M_OwnerProgressBar->StopProgressBar();
		}
	}
	// Set before the UI reloads: the quick navigation buttons read it to decide which buildings to show.
	M_TrainingEnabled.bIsAbleToTrain = bIsAbleToTrain;
	// Hide or show UI if primary selected.
	if (GetIsPrimarySelected())
	{
		// Will reload the training UI with this component.
		// Will also stop the clock animation if needed on training item previously activated from different trainer. 
		M_TrainingMenuManager->RequestEnableTrainingUI(this, bIsAbleToTrain);
	}
	if (bIsAbleToTrain)
	{
		SpawnRallyPointActorIfNeeded(M_RallyPointActorClass);
	}
	// Nomadic vehicles disable training when packing up into truck mode: the rally point must not show then.
	RefreshRallyPointVisibility();
}

void UTrainerComponent::BeginPlay()
{
	Super::BeginPlay();
	BeginPlay_InitPlayerController();
	BeginPlay_InitPlayerResourceManager();
	// Subscribe to selection-bucket visibility updates (PrimarySameType changes).
	BeginPlay_AddToSelectionPrimaryType();
}

void UTrainerComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (EndPlayReason == EEndPlayReason::Destroyed)
	{
		// Covers owners that are destroyed without dying first; the previews are saved with the trainer's owner.
		M_FieldDefenses.DestroyAllPlacements();
		if (GetIsValidPlayerController())
		{
			M_PlayerController->StopFieldDefensePlacementForTrainer(this);
		}
	}
	Super::EndPlay(EndPlayReason);
}

ARTSRallyPointActor* UTrainerComponent::NetCopy_EnsureRallyPoint()
{
	SpawnRallyPointActorIfNeeded(M_RallyPointActorClass);
	return M_RallyPointActor.Get();
}

void UTrainerComponent::SpawnRallyPointActorIfNeeded(TSubclassOf<ARTSRallyPointActor> RallyClass)
{
	UWorld* World = GetWorld();
	if (not World || M_RallyPointActor.IsValid() || not GetUsesRallyPoint())
	{
		return;
	}

	if (not RallyClass)
	{
		RTSFunctionLibrary::ReportError(
			"RallyPointActorClass not provided to TrainerComponent::InitUTrainerComponent on "
			+ GetOwnerNameForError());
		return;
	}


	const FVector SpawnLocation = GetValidSpawnPoint(GetDefaultWayPoint());
	const FTransform SpawnTM(FRotator::ZeroRotator, SpawnLocation);

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	SpawnParams.Owner = GetOwner();
	SpawnParams.Instigator = Cast<APawn>(GetOwner());

	ARTSRallyPointActor* Spawned = World->SpawnActor<ARTSRallyPointActor>(RallyClass, SpawnTM, SpawnParams);
	if (not IsValid(Spawned))
	{
		RTSFunctionLibrary::ReportError("Failed to spawn RallyPointActor in TrainerComponent.");
		return;
	}
	Spawned->SetActorEnableCollision(false);

	M_RallyPointActor = Spawned;
	RefreshRallyPointVisibility();
}

bool UTrainerComponent::GetShouldShowRallyPoint() const
{
	// Nomadic vehicles in truck mode cannot train, so their rally point stays hidden even when selected.
	if (not M_TrainingEnabled.bIsAbleToTrain || not M_OwnerSelectionComponent.IsValid())
	{
		return false;
	}
	return M_OwnerSelectionComponent->GetIsInPrimarySameType();
}

void UTrainerComponent::RefreshRallyPointVisibility() const
{
	// fail silently as the rally point actor may not be spawned (nomad in truck mode)
	if (not M_RallyPointActor.IsValid())
	{
		return;
	}
	const bool bShowRallyPoint = GetShouldShowRallyPoint();
	// Show rally point only while this trainer's unit is in the primary-same-type bucket and able to train.
	M_RallyPointActor.Get()->SetActorHiddenInGame(not bShowRallyPoint);
	if (bShowRallyPoint)
	{
		// The trainer may have moved (nomadic buildings) since the line was last drawn.
		UpdateRallyLine();
	}
}


void UTrainerComponent::BeginPlay_AddToSelectionPrimaryType()
{
	AActor* OwnerActor = GetOwner();
	if (not IsValid(OwnerActor))
	{
		RTSFunctionLibrary::ReportError("TrainerComponent owner invalid in BeginPlay_AddToSelectionPrimaryType.");
		return;
	}

	USelectionComponent* SelectionComp = OwnerActor->FindComponentByClass<USelectionComponent>();
	if (not IsValid(SelectionComp))
	{
		RTSFunctionLibrary::ReportError("SelectionComponent not found on owner for TrainerComponent.");
		return;
	}

	M_OwnerSelectionComponent = SelectionComp;

	// Safe object binding (no lambdas needed; engine unbinds when this component dies).
	SelectionComp->OnPrimarySameTypeChanged.AddUObject(this, &UTrainerComponent::OnSelectedAsSameTypePrimary);
}

void UTrainerComponent::OnSelectedAsSameTypePrimary(const bool bIsInPrimarySameType)
{
	// fail silently as the rally point actor may not be spawned (nomad in truck mode)
	if (not M_RallyPointActor.IsValid())
	{
		return;
	}
	// A target used up while the trainer was not selected must not show its icon again.
	M_RallyPointActor.Get()->RefreshRallyTarget();
	// The selection component already holds bIsInPrimarySameType; visibility also depends on being able to train.
	RefreshRallyPointVisibility();
}


bool UTrainerComponent::GetIsValidRallyPointActor() const
{
	if (M_RallyPointActor.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportError("RallyPointActor invalid in TrainerComponent.");
	return false;
}

bool UTrainerComponent::GetIsValidSelectionComponent() const
{
	if (M_OwnerSelectionComponent.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportError("SelectionComponent invalid in TrainerComponent.");
	return false;
}


FString UTrainerComponent::GetOwnerNameForError() const
{
	if (IsValid(GetOwner()))
	{
		return GetOwner()->GetName();
	}

	return TEXT("nullptr");
}

void UTrainerComponent::OnSpawnedActorCheckForSquadController(AActor* SpawnedActor, const FVector& SpawnLocation) const
{
	if (not IsValid(SpawnedActor))
	{
		return;
	}
	ASquadController* SquadController = Cast<ASquadController>(SpawnedActor);
	if (not IsValid(SquadController))
	{
		return;
	}
	SquadController->SetSquadSpawnLocation(SpawnLocation);
	if (not SquadController->SetActorLocation(SpawnLocation, false, nullptr, ETeleportType::ResetPhysics))
	{
		RTSFunctionLibrary::PrintString("Failed to set location on spawned SquadController actor."
		                                "\n Location: " + SpawnLocation.ToString(), FColor::Red, 15);
	}
}


FVector UTrainerComponent::GetDesiredRallyPointLocation() const
{
	if (M_RallyPointActor.IsValid())
	{
		return M_RallyPointActor.Get()->GetActorLocation();
	}
	// Fallback: previous default waypoint logic.
	return GetValidSpawnPoint(GetDefaultWayPoint());
}


bool UTrainerComponent::GetIsPrimarySelected() const
{
	return IsValid(M_TrainingMenuManager);
}

bool UTrainerComponent::EnsureIsPrimarySelected() const
{
	if (not IsValid(M_TrainingMenuManager))
	{
		const FString OwnerName = GetOwnerNameForError();
		RTSFunctionLibrary::ReportError("Trainer component is not primary selected, cannot update UI."
			"\n in function UTrainerComponent::EnsureIsPrimarySelected"
			"\n Trainer with Owner: " + OwnerName);
		return false;
	}
	return true;
}

void UTrainerComponent::SetPauseQueue(const bool bPause)
{
	if (FRTSControllerBinding::ReadOnly(this))
	{
		return;
	}
	M_TrainingEnabled.bIsQueueOnPause = bPause;
	if (bPause)
	{
		StopQueueTimer(EStopTrainingQueueTimerReason::QueuePaused_PauseProgressBar);
	}
	else if (!M_TTrainingQueue.IsEmpty())
	{
		StartQueueTimer(true);
	}
}


void UTrainerComponent::DebugPrintQueueLayout()
{
	if constexpr (DeveloperSettings::Debugging::GTrainingComponent_Compile_DebugSymbols)
	{
		// Build a multi-line debug string
		FString Debug;
		Debug += TEXT("\n\n===== TRAINER QUEUE LAYOUT =====\n\n");

		// 1) Current world time
		const float CurrentTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
		Debug += FString::Printf(TEXT("Current Queue Time: %.2f\n\n"), CurrentTime);

		// 2) Active vs pending items
		if (M_TTrainingQueue.IsEmpty())
		{
			Debug += TEXT("Queue is EMPTY\n\n");
		}
		else
		{
			// Active item (in RED)
			const FTrainingQueueItem* ActiveItem = M_TTrainingQueue.Peek();
			const float TotalTime = ActiveItem->TotalTrainingTime;

			Debug += TEXT("[RED] ACTIVE ITEM:\n");
			if (ActiveItem)
			{
				Debug += FString::Printf(TEXT("    Name           : %s\n"), *ActiveItem->ItemID.GetTrainingName());
				Debug += FString::Printf(TEXT("    Remaining Time : %d\n"), ActiveItem->RemainingTrainingTime);
				Debug += FString::Printf(TEXT("    Total Time     : %f\n\n"), TotalTime);
			}
			else
			{
				Debug += TEXT("    No active item\n\n");
			}

			// Pending items (in BLUE)
			Debug += TEXT("[BLUE] PENDING ITEMS:\n");
			TQueue<FTrainingQueueItem, EQueueMode::Spsc> TempQueue;
			TQueue<FTrainingQueueItem, EQueueMode::Spsc> Helper;
			FTrainingQueueItem LastItem;

			// Iterate through the queue to find the last occurrence of the item and store all items temporarily
			if (FRTSPlayers::HasMatchRoles())
			{
				FRTSOwnerView::InvalidateQueue(*this);
			}
			while (M_TTrainingQueue.Dequeue(LastItem))
			{
				TempQueue.Enqueue(LastItem);
				Helper.Enqueue(LastItem);
			}
			while (Helper.Dequeue(LastItem))
			{
				M_TTrainingQueue.Enqueue(LastItem);
			}

			FTrainingQueueItem TmpItem;
			TempQueue.Dequeue(TmpItem); // skip the active one
			int32 Index = 1;
			while (TempQueue.Dequeue(TmpItem))
			{
				Debug += FString::Printf(TEXT("    [%d] %s\n"), Index++, *TmpItem.ItemID.GetTrainingName());
			}
			Debug += TEXT("\n");
		}

		// 3) Component & owner names
		Debug += FString::Printf(TEXT("Component: %s\n"), *GetName());
		const FString OwnerName = GetOwnerNameForError();
		Debug += FString::Printf(TEXT("Owner    : %s\n\n"), *OwnerName);

		// Print it all at once
		RTSFunctionLibrary::PrintString(Debug, FColor::White, 20);
	}
}

void UTrainerComponent::NotifyTrainerCancelled(const TScriptInterface<ITrainer>& OwningTrainer,
                                               const FTrainingOption& CancelledOption, const bool bCancelledActiveItem)
{
	if (IsValid(OwningTrainer.GetObject()))
	{
		OwningTrainer->OnTrainingCancelled(CancelledOption, bCancelledActiveItem);
	}
}

void UTrainerComponent::MoveRallyPointActor(const FVector NewWorldLocation)
{
	if (not GetUsesRallyPoint() || not GetIsValidRallyPointActor())
	{
		return;
	}
	// Ignore collisions: no sweep; teleport type is fine (no physics).
	// A plain move drops any target, so trained units only walk there.
	M_RallyPointActor.Get()->ClearRallyTarget();
	M_RallyPointActor.Get()->SetActorLocation(NewWorldLocation, /*bSweep*/ false, /*OutHit*/ nullptr,
	                                          ETeleportType::TeleportPhysics);
	UpdateRallyLine();
}

void UTrainerComponent::MoveRallyPointToTarget(const FVector& ClickedLocation, AActor* Target,
                                               const ERallyPointAction Action)
{
	if (not GetUsesRallyPoint())
	{
		return;
	}
	// The trainer itself (a garrisonable building) is never its own rally target.
	if (Action == ERallyPointAction::None || Target == GetOwner()
		|| not FRallyPointActionHelpers::GetIsTargetUsable(Action, Target))
	{
		MoveRallyPointActor(ClickedLocation);
		return;
	}
	if (not GetIsValidRallyPointActor())
	{
		return;
	}
	ARTSRallyPointActor* RallyPoint = M_RallyPointActor.Get();
	// The click hit the target's mesh; the marker and line belong on the ground under it.
	MoveRallyPointActor(RallyPoint->GetGroundLocationUnder(ClickedLocation));
	RallyPoint->SetRallyTarget(Action, Target);
}

void UTrainerComponent::IssueRallyActionToTrainedUnit(AActor* TrainedActor, const FVector& RallyLocation) const
{
	if (not M_RallyPointActor.IsValid())
	{
		return;
	}
	ARTSRallyPointActor* RallyPoint = M_RallyPointActor.Get();
	RallyPoint->RefreshRallyTarget();
	const ERallyPointAction Action = RallyPoint->GetRallyAction();
	AActor* Target = RallyPoint->GetRallyTarget();
	if (Action == ERallyPointAction::None || not IsValid(Target))
	{
		return;
	}
	if (ASquadController* Squad = Cast<ASquadController>(TrainedActor))
	{
		// Soldiers may still be loading now; the squad runs this when its spawn move would start.
		const TWeakObjectPtr<AActor> WeakTarget = Target;
		Squad->SetSpawnRallyOrder([WeakTarget, Action, RallyLocation](ASquadController& SpawnedSquad)
		{
			return FRallyPointActionHelpers::TryIssueAction(Action, WeakTarget.Get(), &SpawnedSquad, RallyLocation);
		});
		return;
	}
	FRallyPointActionHelpers::TryIssueAction(Action, Target, TrainedActor, RallyLocation);
}

FVector UTrainerComponent::GetRallyLineStart() const
{
	if (IsValid(M_TrainerSettings.ExitComponent))
	{
		return M_TrainerSettings.ExitComponent->GetComponentLocation();
	}
	if (IsValid(M_TrainerSettings.TrainingMesh) &&
		M_TrainerSettings.TrainingMesh->DoesSocketExist(M_TrainerSettings.SpawnSocketName))
	{
		return M_TrainerSettings.TrainingMesh->GetSocketLocation(M_TrainerSettings.SpawnSocketName);
	}
	if (IsValid(GetOwner()))
	{
		return GetOwner()->GetActorLocation();
	}
	return GetDesiredRallyPointLocation();
}

void UTrainerComponent::UpdateRallyLine() const
{
	if (not M_RallyPointActor.IsValid())
	{
		return;
	}
	M_RallyPointActor.Get()->UpdateLineFrom(GetRallyLineStart());
}

bool UTrainerComponent::RemoveInvalidRequirementItems_AndRefund()
{
	using namespace RTSQueueHelpers;

	// 1) Drain queue
	TArray<FTrainingQueueItem> Items;
	if (FRTSPlayers::HasMatchRoles())
	{
		FRTSOwnerView::InvalidateQueue(*this);
	}
	DrainQueueToArray(M_TTrainingQueue, Items);
	if (Items.Num() == 0)
	{
		return false;
	}

	// Build an owning-trainer interface for helpers (may be null)
	TScriptInterface<ITrainer> OwningTrainerIf;
	if (M_OwningTrainer.IsValid())
	{
		OwningTrainerIf.SetObject(M_OwningTrainer.GetObject());
		OwningTrainerIf.SetInterface(M_OwningTrainer.Get());
	}

	// 2) Partition by requirement (also refunds & cancels via params we pass)
	TArray<FTrainingQueueItem> Kept;
	bool bRemovedActiveItem = false;
	EAsyncTrainingRequestState RemovedActiveAsyncState = EAsyncTrainingRequestState::Async_NoTrainingRequest;

	const bool bModified = PartitionItemsByRequirement(
		Items,
		M_PlayerResourceManager.Get(),
		M_TQueueCounts,
		OwningTrainerIf,
		this,
		Kept,
		bRemovedActiveItem,
		RemovedActiveAsyncState);

	// 3) If nothing changed → requeue originals and bail
	if (!bModified)
	{
		RequeueFromArray(M_TTrainingQueue, Items);
		return false;
	}
	// Field defenses that lost their requirement take their preview, or their unfinished pit, with them.
	DestroyFieldDefensesOfRemovedItems(Items, Kept);

	// 4) If active item was removed → stop/reset progress bar & cancel async
	if (bRemovedActiveItem)
	{
		const TWeakObjectPtr<UTrainerComponent> WeakTrainerComponent = this;
		HandleActiveItemRemoved(
			Kept.Num(),
			RemovedActiveAsyncState,
			[WeakTrainerComponent](EStopTrainingQueueTimerReason Reason)
			{
				if (not WeakTrainerComponent.IsValid())
				{
					return;
				}

				UTrainerComponent* StrongTrainerComponent = WeakTrainerComponent.Get();
				StrongTrainerComponent->StopQueueTimer(Reason);
			},
			[WeakTrainerComponent](EAsyncTrainingRequestState State)
			{
				if (not WeakTrainerComponent.IsValid())
				{
					return;
				}

				UTrainerComponent* StrongTrainerComponent = WeakTrainerComponent.Get();
				StrongTrainerComponent->CancelAsyncLoadingRequest(State);
			},
			bM_AtInsufficientResources);
	}

	// 5) Re-enqueue survivors (preserve order)
	RequeueFromArray(M_TTrainingQueue, Kept);

	const TWeakObjectPtr<UTrainerComponent> WeakTrainerComponent = this;
	// 6) Restart timer if anything left and we removed the active item
	RestartTimerIfNeededAfterRemoval(
		bRemovedActiveItem,
		M_TTrainingQueue,
		[WeakTrainerComponent](bool bIsStartAfterPause)
		{
			if (not WeakTrainerComponent.IsValid())
			{
				return;
			}

			UTrainerComponent* StrongTrainerComponent = WeakTrainerComponent.Get();
			StrongTrainerComponent->StartQueueTimer(bIsStartAfterPause);
		});


	RefreshTrainingMenuIfPrimary();
	return true;
}
