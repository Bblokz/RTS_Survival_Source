// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Containers/Queue.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingLayout/TrainingLayoutTypes.h"
#include "FieldDefenses/TrainerFieldDefenses.h"
#include "RTS_Survival/GameUI/Pooled_AnimatedVerticalText/InsufficientResourceText/InsufficientResourceText.h"
#include "RTS_Survival/Player/PlayerError/PlayerError.h"
#include "TraineSettings/Trainersettings.h"
#include "TrainingQueueItem/QueueItem.h"

#include "TrainerComponent.generated.h"


class ABuildingExpansion;
class USelectionComponent;
class ARTSRallyPointActor;
enum class ERallyPointAction : uint8;
enum class ERTSResourceType : uint8;
class UPlayerResourceManager;
class UTimeProgressBarWidget;
class UProgressBar;
class ITrainer;
class ARTSAsyncSpawner;
class ACPPController;
class UTrainingMenuManager;


USTRUCT()
struct FTrainingEnabled
{
	GENERATED_BODY()
	bool bIsAbleToTrain = true;
	bool bIsQueueOnPause = false;
};

UENUM()
enum class EStopTrainingQueueTimerReason : uint8
{
	QueueCompleted_StopProgressBar,
	QueuePaused_PauseProgressBar,
	QueuePaused_RemovedActive_ResetProgressBar_QueueNotEmpty,
};

/**
 * Contains a queue that can dynamically be filled with training options.
 *
 * @note ------- On Spawning the Training Option -------
 * @note 1) The timed function UpdateQueue calls DetermineSpawnActiveItem(ActiveItem) which starts async spawning the unit
 * if the time remaining is low enough.
 * @note 2) The async spawner adds the trainer & option to the queue.
 * @note 3) Async loading completes and calls HandleAsyncTrainingLoadComplete which will attempt to spawn the asset.
 * in here, we also spawn the controller if the asset is of the pawn class.
 * @note 4) OnTrainingOption spawned is called next which calls the OnRTSUnitSpawned with a disable flag on the spawned asset.
 * @note 5) We call OnOption spawned in this component which will teleport the actor to the correct location.
 *
 * @note ------- Field defenses -------
 * @note The player places a field defense from the training menu; AddFieldDefenseToQueue queues it with a static
 * preview at the spot. Once it becomes the active item its expansion is spawned at that spot and builds while the
 * item trains, so the expansion's progress bar follows the queue (also through pauses). Previews and unfinished
 * expansions die with the owner, see OnOwnerDies.
 */
UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent), BlueprintType)
class UTrainerComponent : public UActorComponent
{
	GENERATED_BODY()
	// Hands spawned units to MakeActorReadyForSpawn as if they finished training (-RallyTargetValidate).
	friend class URallyTargetTestSubsystem;
	friend struct FRTSOwnerView;
	uint32 M_LastOwnerJob = 0;
	float M_OwnerSecondsLeft = 0.f;
	bool bM_OwnerRunning = false;
	// What was last told about the item in training, see TrainerNet.cpp for its bytes.
	TArray<uint8> M_NetTraining;
	double M_NetTrainingTold = 0.0;
	uint8 M_NetTrainingJob = 0;
	bool bM_NetTrainingFinished = false;
	bool bM_NetTrainingNoted = false;
	void NetSendTraining();
	float NetCopy_GetTrainedSeconds() const;
	bool NetCopy_GetTrainingRuns() const;

public:
	/**
	 * @brief A returning guest's trainer can skip the training switch that makes its rally marker: makes it when the
	 * host's trainer has one.
	 * @return The rally marker, or null when this trainer uses none.
	 */
	ARTSRallyPointActor* NetCopy_EnsureRallyPoint();

	// Sets default values for this component's properties
	UTrainerComponent();

	bool GetSpawnTransform(FTransform& OutTransform) const;
	
	FTrainerSettings GetTrainerSettings() const { return M_TrainerSettings; }

	bool GetUseTrainingPreview() const { return bM_UseTrainingPreview; }

	/**
	 * @return Whether something walks out of this trainer, so it has a rally point that right clicks move. A trainer
	 * that only builds field defenses (the supply crane) has none.
	 */
	bool GetUsesRallyPoint() const { return bM_TrainsUnits; }

	/**
	 *  @brief IF there are any queued items go through them and check if their requirements are still met. If a requirement
	 *  fails the item will be removed. IF this check changed the queue the timer will be restarted if needed and the UI will
	 *  be updated.
	 *  @note IF nothing is queued but we are primary selected; then it may be possible that the UI shows items of which
	 *  the requirements are no longer valid; hence we request a UI refresh.
	 */
	void CheckRequirementsAndRefreshUI();

	/** Register a requirement snapshot; returns the unique key (or INDEX_NONE if Snapshot is null). */
	int32 RegisterRequirementSnapshot(URTSRequirement* Snapshot);

	/** Resolve a previously registered requirement snapshot; returns nullptr if not found/invalid. */
	URTSRequirement* ResolveRequirementSnapshot(const int32 RequirementKey) const;

	/** Remove a snapshot from the live map (no-op for INDEX_NONE or missing key). */
	void UnregisterRequirementSnapshot(const int32 RequirementKey);

	/** @return Able to train if the queue is not paused. */
	UFUNCTION(BlueprintPure, NotBlueprintable, Category = "Training")
	bool GetIsAbleToTrain() const { return M_TrainingEnabled.bIsAbleToTrain; }

	/** @return True if the queue is paused. */
	bool GetIsPaused() const;
	bool GetIsQueueEmpty() const;

	/** @return Whether the player put this option on hold and it still has items in the queue. */
	bool GetIsOptionOnHold(const FTrainingOption& Option) const;

	/**
	 * @brief Puts every queued item of one option on hold, or releases it; the other options keep training.
	 * A released option trains after the item that trains now, so releasing never interrupts it.
	 * @param Option The option the player clicked in the training menu.
	 * @param bHold True to hold the option, false to release it.
	 * @return Whether the hold state changed; holding fails for an option without queued items.
	 */
	bool SetOptionOnHold(const FTrainingOption& Option, const bool bHold);

	/**
	 * @return Why the item in training could not pay for its last queue second; Error_None while it is paying.
	 * @note The menu shows this on the item's widget, so the player sees which resource stalls it.
	 */
	EPlayerError GetActiveItemShortfall() const;

	/** @return Whether the head of the queue is an item that waits on hold, so nothing trains. */
	bool GetIsActiveItemWaitingOnHold() const;

	/** @return Whether the active item's time runs down right now; while it does not, the menu clock must wait. */
	bool GetIsActiveItemCountingDown() const;

	/**
	 * @brief The queue pays and counts in whole seconds, but the menu clock sweeps continuously: a clock restarted
	 * from whole seconds jumps back by the part of the second already shown, so restarts use this value instead.
	 * @return Seconds left on the active item as its clock shows them now; 0 when the queue is empty.
	 */
	float GetActiveItemClockSecondsLeft() const;

	// Note if you use training preview ensure that the building mesh on the nomadic vehicle has a socket named TrainingPreview.
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="ReferenceCasts")
	void InitUTrainerComponent(
		TArray<FTrainingOption> Options,
		TScriptInterface<ITrainer> Trainer,
		FTrainerSettings TrainerSettings,
		UTimeProgressBarWidget* ProgressBar, TSubclassOf<ARTSRallyPointActor> RallyPointActorClass, const bool
		bUseTrainingPreview);

	// Setup for enemy training can opt to not use the progression bar.
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="ReferenceCasts")
	void InitTrainerAsEnemyTrainerComponent(
		TScriptInterface<ITrainer> Trainer,
		FTrainerSettings TrainerSettings,
		UTimeProgressBarWidget* OptionalProgressBar, const bool
		bUseTrainingPreview);


	/**
	 * @brief Sets to primary selected which allows for updating the UI.
	 * @param IsPrimarySelected Whether this trainer is the primary selected one.
	 * @param TrainingMenuManager The manager that handles the training menu.
	 */
	void SetIsPrimarySelectedTraining(
		bool IsPrimarySelected,
		UTrainingMenuManager* TrainingMenuManager);

	/**
	 * @brief Adds a training item to the queue.
	 * @param TrainingItem The item to add to the training queue.
	 * @return true if this item is the first item in the queue.
	 * @post If this is the first item in the queue, the queue update timer is started inside this component.
	 */
	bool AddToQueue(const FTrainingQueueItem& TrainingItem);
	bool SubmitTrainingItem(const FTrainingQueueItem& TrainingItem);
	/** @brief Report acceptance independently of an existing active job.
	 * @param TrainingItem Requested option and cost snapshot.
	 * @param bStarted True when this was the first runnable job.
	 * @return True when the item entered the queue.
	 */
	bool TryAddToQueue(const FTrainingQueueItem& TrainingItem, bool& bStarted);

	bool RemoveLastInstanceOfTypeFromQueue(const FTrainingOption& TrainingID);

	/** @return How many field defenses wait in the queue without having started their construction. */
	int32 GetPlannedFieldDefenseCount() const { return M_FieldDefenses.GetPlannedCount(); }

	/** @return Whether the player may place another field defense for this trainer. */
	bool GetCanPlanFieldDefense() const;

	/** @return What the queued items have paid so far; selling the owner refunds exactly this, as a cancel would. */
	TMap<ERTSResourceType, int32> GetPaidProgressOfQueue();

	/**
	 * @brief The owner is sold: every queued item is cancelled with its paid progress refunded, then the trainer
	 * stops as for a dying owner.
	 * @return The resources refunded.
	 */
	TMap<ERTSResourceType, int32> CancelQueueForOwnerSale();

	/**
	 * @brief Queues a field defense the player placed. It waits in the queue like any other item and is built at
	 * its preview as soon as it becomes the active item.
	 * @param TrainingItem Costs, training time and widget index of the option; the requirement key is set here.
	 * @param RequirementTemplate Duplicated into the snapshot this item keeps checking; may be null.
	 * @param Placement The spot, rotation, expansion type and the static preview that marks the spot.
	 * @return False when the item could not be queued; the caller then still owns the static preview.
	 */
	bool AddFieldDefenseToQueue(
		FTrainingQueueItem TrainingItem,
		URTSRequirement* RequirementTemplate,
		const FFieldDefensePlacement& Placement);

	/** @brief The owner died: destroys the planned previews and any field defense under construction. */
	void OnOwnerDies();

	/** @return A map with for each training option of this trainer the count within the queue.
	 * e.g. how often that option is enqueued.
	 * @param OutActiveTrainingOptionIndex The index of the training option that is currently active.
	 * @param OutTimeRemaining The time remaining for the active training option.
	 * @param OutbIsPausedByResourceInsufficiency
	 */
	TMap<FTrainingOption, int32> GetCurrentTrainingQueueState(
		int32& OutActiveTrainingOptionIndex,
		int32& OutTimeRemaining, bool& OutbIsPausedByResourceInsufficiency) const;

	/**
	 * @brief Returns the training options available for this trainer.
	 * @return Array of training options.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable)
	TArray<FTrainingOption> GetTrainingOptions() const;

	/** @return The sub sections the training menu shows as tabs; always at least one after init. */
	const TArray<FTrainingSubSectionState>& GetTrainingSubSections() const { return M_TrainingSubSections; }

	/**
	 * @param OutProgress How far the unit in training is, from 0 to 1; 0 when nothing is in training.
	 * @return Whether this trainer has a unit in training.
	 */
	bool GetActiveTrainingProgress(float& OutProgress) const;

	/** @brief Host: tells the client what this building trains, once for all changes of a frame. */
	void NetNoteTraining(bool bLeftQueue = false, bool bFinished = false);
	/** @brief Client: shows on the building what the host's trains. */
	void NetCopy_ShowTraining(TConstArrayView<uint8> State);
	/** @brief Client: puts the bar right after the building has opened. */
	void NetCopy_SyncTrainingBar() const;
	const TArray<uint8>& NetCopy_GetTraining() const { return M_NetTraining; }
	/** @brief As GetActiveTrainingProgressDetails, but on a client also for a building of the other player. */
	bool GetShownTrainingProgress(FTrainingOption& OutOption, float& OutProgress, int32& OutTotalSeconds) const;

	/**
	 * @brief Lets cosmetic followers (the training preview fill) check which option trains and glide between the
	 * 1 s queue ticks.
	 * @param OutActiveOption The option of the item in training.
	 * @param OutProgress How far that item is, from 0 to 1.
	 * @param OutTotalTrainingTime Its total training time in seconds.
	 * @return Whether this trainer has an item in training; the out values are defaults otherwise.
	 */
	bool GetActiveTrainingProgressDetails(
		FTrainingOption& OutActiveOption,
		float& OutProgress,
		int32& OutTotalTrainingTime) const;

	/** @return How many queued items belong to the options of the given sub section. */
	int32 GetQueuedCountInSubSection(const int32 SubSectionIndex) const;

	int32 GetLastViewedSubSectionIndex() const { return M_LastViewedSubSectionIndex; }
	void SetLastViewedSubSectionIndex(const int32 SubSectionIndex) { M_LastViewedSubSectionIndex = SubSectionIndex; }

	/** @return The spawner associated */
	ARTSAsyncSpawner* GetAsyncSpawner() const;

	/**
	 * Saves the spawned actor for when training is complete.
	 * @param SpawnedActor The spawned actor.
	 * @param Option The training option that was spawned.
	 * @note Will set the M_WaitForLoadingAsset to false.
	 */
	void OnOptionSpawned(AActor* SpawnedActor, const FTrainingOption Option);

	// Will hide training ui and pause the queue.
	void SetTrainingEnabled(const bool bIsAbleToTrain);

	/**
	 * @brief Pauses or resumes the training queue.
	 * @param bPause If true, pauses the queue. If false, resumes the queue.
	 */
	void SetPauseQueue(const bool bPause);

	/** @brief Reads the menu of the owner again, after it became another kind of building; only with an empty queue. */
	void RebuildTrainingOptions();
	void DebugPrintQueueLayout();

	// DO NOT CALL ONLY USED BY RTSQUEUEHELPERS.
	void NotifyTrainerCancelled(const TScriptInterface<ITrainer>& OwningTrainer,
	                            const FTrainingOption& CancelledOption, const bool bCancelledActiveItem);


	/**
	 * @brief Move the rally point actor to a new world-space location (ignores collisions).
	 * @param NewWorldLocation Desired target location.
	 */
	void MoveRallyPointActor(const FVector NewWorldLocation);

	/**
	 * @brief Put the rally point on a target so trained units act on it (harvest, capture, pick up, ...).
	 * Units that cannot do the action walk to the rally point instead.
	 * @param ClickedLocation Where the target was clicked; the marker drops to the ground under it.
	 * @param Target The clicked actor.
	 * @param Action What trained units do with the target; None makes this a plain move.
	 */
	void MoveRallyPointToTarget(const FVector& ClickedLocation, AActor* Target, const ERallyPointAction Action);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	// ----------------------------- Field defenses --------------------------

	// The field defenses placed from this trainer; queue items refer to them by FieldDefenseId.
	UPROPERTY()
	FTrainerFieldDefenses M_FieldDefenses;

	/**
	 * @return Whether the active item may spend this queue tick: always for unit items, only once the expansion of a
	 * field defense item stands at its spot.
	 * @post A field defense item whose turn just came has its expansion requested.
	 */
	bool UpdateQueue_GetIsActiveItemReadyToTrain(const FTrainingQueueItem& ActiveItem);

	// Starts building the active field defense right when its turn comes instead of at the next queue tick.
	void RequestActiveFieldDefenseIfPlanned();

	void RequestFieldDefenseExpansion(const int32 FieldDefenseId);
	void OnFieldDefenseExpansionSpawned(const int32 FieldDefenseId, ABuildingExpansion* SpawnedExpansion);
	/**
	 * @brief Starts building the pit at its spot; it only advances while its item is the head that is not held.
	 * @param FieldDefenseId The placement's key in M_FieldDefenses.
	 * @param Placement The placement the expansion was spawned for.
	 * @param Expansion The spawned expansion.
	 */
	void StartFieldDefenseConstruction(
		const int32 FieldDefenseId,
		FFieldDefensePlacement& Placement,
		ABuildingExpansion* Expansion);

	/**
	 * @brief Puts the progress bar and construction animation of the active field defense at the progress of its
	 * queue item; does nothing when the active item trains a unit.
	 * @param bIsPaused Whether the queue stands still (player pause or insufficient resources).
	 */
	void SyncActiveFieldDefenseProgress(const bool bIsPaused);

	/** @brief Finishes the expansion of a completed field defense item and lets the trainer know. */
	void PropagateFinishedFieldDefenseToTrainer(const FTrainingQueueItem& FinishedItem);

	// Removes items whose field defense was destroyed while it was being built; runs with the requirement check.
	void RemoveFieldDefensesWithLostConstruction();

	/**
	 * @brief Takes one field defense item out of the queue and cleans up after it as a cancel does.
	 * @param FieldDefenseId The placement of the item to remove.
	 * @param bRefundPaidProgress Whether the resources already paid for the item are given back.
	 */
	void RemoveFieldDefenseItemFromQueue(const int32 FieldDefenseId, const bool bRefundPaidProgress);

	/** The active item left the queue without being finished: the next one starts. */
	void StartNextItemAfterRemoval();

	/**
	 * @brief Lets the active item, a car of a rail base that is built and paid, come out of the hall. It stays the active
	 * item while the hall is taken, and is refunded when the track no longer has room for it.
	 */
	void FinishRailCar();

	/**
	 * @brief Destroys the previews and constructions of field defense items that a queue removal took out.
	 * @param ItemsBeforeRemoval The queue before the removal.
	 * @param KeptItems The items that are still queued.
	 */
	void DestroyFieldDefensesOfRemovedItems(
		const TArray<FTrainingQueueItem>& ItemsBeforeRemoval,
		const TArray<FTrainingQueueItem>& KeptItems);

	// List of all training options this trainer has, set with InitUTrainerComponent which takes into account the max size
	// supported by the UI. Holds the options of all sub sections one after the other.
	TArray<FTrainingOption> M_TTrainingOptions;

	// The training options grouped the way the training menu shows them.
	UPROPERTY()
	TArray<FTrainingSubSectionState> M_TrainingSubSections;

	// Kept on the trainer so that selecting it again returns to the tab the player last looked at.
	int32 M_LastViewedSubSectionIndex = 0;

	/**
	 * @brief Uses the training layout of the owning building when there is one; trainers without a layout
	 * keep the options they were initialised with in a single sub section.
	 * @param FallbackOptions The options passed to InitUTrainerComponent.
	 */
	void Init_SetupTrainingOptions(const TArray<FTrainingOption>& FallbackOptions);
	bool Init_TrySetupSubSectionsFromTrainingLayout();
	void Init_SetupSingleSubSection(const TArray<FTrainingOption>& FallbackOptions);
	void Init_FlattenSubSectionsIntoTrainingOptions();

	// Set with the options: whether any option is a unit rather than a field defense, see GetUsesRallyPoint.
	bool bM_TrainsUnits = false;

	// The Training queue of this trainer; is loaded into main menu when primary selected.
	TQueue<FTrainingQueueItem, EQueueMode::Spsc> M_TTrainingQueue;

	// Reference to part of the UI that manages training, is null if this trainer is not the primary selected one.
	UPROPERTY()
	UTrainingMenuManager* M_TrainingMenuManager;

	// Rally point actor class to instantiate (from Init).
	UPROPERTY()
	TSubclassOf<ARTSRallyPointActor> M_RallyPointActorClass;

	// Spawned rally point actor (hidden unless trainer’s selection bucket is active).
	UPROPERTY()
	TWeakObjectPtr<ARTSRallyPointActor> M_RallyPointActor;

	// Cached pointer to owning selection component for delegate subscription.
	UPROPERTY()
	TWeakObjectPtr<USelectionComponent> M_OwnerSelectionComponent;
	// ---------------- Rally point helpers ----------------

	/** @brief Spawn the rally point actor at default waypoint (hidden), ignore collisions. */
	void SpawnRallyPointActorIfNeeded(TSubclassOf<ARTSRallyPointActor> RallyClass);

	/** @brief BeginPlay hook: subscribe to SelectionComponent's PrimarySameType delegate safely. */
	void BeginPlay_AddToSelectionPrimaryType();

	/** @brief Delegate handler: show/hide rally point when the owning unit enters/leaves PrimarySameType. */
	void OnSelectedAsSameTypePrimary(bool bIsInPrimarySameType);

	/** @return Whether the rally point may show: in the primary-same-type bucket and able to train (no truck-mode nomad). */
	bool GetShouldShowRallyPoint() const;

	/** @brief Hide or show the rally point after selection or training-enabled changes; no-op without the actor. */
	void RefreshRallyPointVisibility() const;

	/** @brief Validity helpers with error reporting. */
	bool GetIsValidRallyPointActor() const;
	bool GetIsValidSelectionComponent() const;
	FString GetOwnerNameForError() const;

	void OnSpawnedActorCheckForSquadController(AActor* SpawnedActor, const FVector& SpawnLocation) const;

	/** @brief Compute the desired rally point location (actor if valid; otherwise fallback default). */
	FVector GetDesiredRallyPointLocation() const;

	/** @return Where the rally line starts: the spawn socket on the training mesh, else the owner's location. */
	FVector GetRallyLineStart() const;

	/** @brief Redraw the rally point's dashed line from the trainer's exit; no-op without a rally point actor. */
	void UpdateRallyLine() const;
	/**
	 * @return Whether the Training Menu Manager is valid and hence this component is primary selected.
	 * @note If Fails no error is reported.
	 */
	bool GetIsPrimarySelected() const;

	/**
	 * @return Whether the Training Menu Manager is valid and hence this component is primary selected.
	 * @note No Failure allowed; will report error.
	 */
	bool EnsureIsPrimarySelected() const;

	UPROPERTY()
	FTimerHandle M_QueueHandle;

	// Keeps track how often each option occurs in the training queue.
	UPROPERTY()
	TMap<FTrainingOption, int32> M_TQueueCounts;

	void StartQueueTimer(const bool bIsStartAfterPause);
	void StopQueueTimer(const EStopTrainingQueueTimerReason Reason);

	void UpdateQueue();

	/**
	 * @brief Determines the tick cost for this tick = 1 second of the queue item using the remaining cost of it.
	 * @param ActiveQueueItem The active item that needs its tick to be payed for.
	 * @return True if the cost was calculated and payed for, false otherwise.
	 * @post The remaining cost on the item is reduced by the calculated tick cost if we could pay for everything.
	 */
	bool UpdateQueue_PauseQueueInsufficientResources(
		FTrainingQueueItem* ActiveQueueItem) const;
	/**
	 * @param ActiveQueueItem The active item that needs its tick to be payed for.
	 * @param OutCalculatedTickCost The cost we calculated of the item for this tick. 
	 * @return Whether for the provided item the player can pay for one tick = 1 second
	 * as calcualted by the total cost and total trainig time of the item.
	 * True if the player can pay. False otherwise.
	 */
	bool GetCanPayForItemTick(const FTrainingQueueItem* const ActiveQueueItem,
	                          TMap<ERTSResourceType, int32>& OutCalculatedTickCost) const;

	/**
	 * @param ActiveQueueItem The queue item that needs its remaining costs reduced by the calcualted amount.
	 * @param TickCost The cost we calculated of the item for this tick.
	 * @return Whether the player resource manager could successfully pay.
	 * @pre The TickCost is calculated.
	 * @post The player has resources subtracted.
	 */
	bool PayForItemTick(FTrainingQueueItem* const ActiveQueueItem, const TMap<ERTSResourceType, int32>& TickCost) const;

	bool bM_AtInsufficientResources = false;

	// The short resource of the last unpaid queue second; Error_None while the active item pays.
	EPlayerError M_ActiveItemShortfall = EPlayerError::Error_None;

	/** @return Why the player cannot pay the next queue second of the item; Error_None when they can. */
	EPlayerError GetItemTickShortfall(const FTrainingQueueItem& ActiveItem) const;

	// ----------------------------- Hold --------------------------

	// Options the player put on hold from the training menu. An entry only counts while the option still has queued
	// items (see GetIsOptionOnHold), so a later queued item of that option starts released.
	UPROPERTY()
	TSet<FTrainingOption> M_HeldOptions;

	/**
	 * @return Whether the item waits for the player to release it. An item that already started spawning its unit
	 * finishes: it is seconds from done and its spawn belongs to the head of the queue.
	 */
	bool GetIsQueueItemWaitingOnHold(const FTrainingQueueItem& Item) const;

	/**
	 * @brief Keeps the head of the queue the item that trains: when the head waits on hold, the first item that
	 * does not wait moves to the front. The other items keep their order.
	 * @return Whether another item became the head.
	 */
	bool BringFirstReleasedItemToFront();

	// The head changed because of a hold: the old head keeps its progress, the new head starts its bar and preview.
	void StartActiveItemAfterHoldChange();

	// Every item waits on hold: the bar, the pit under construction and the menu clock hold still.
	void HoldActiveItemProgress();

	/**
	 * @brief Puts the pit of a field defense item at the item's progress.
	 * @param Item The queue item; does nothing for items that train a unit or whose pit is not built yet.
	 * @param bIsPaused Whether the pit holds still (paused queue, held item, short of resources).
	 */
	void SyncFieldDefenseProgressOfItem(const FTrainingQueueItem& Item, const bool bIsPaused);

	/** @return A copy of the queued item that builds this field defense; false when no item builds it. */
	bool FindQueueItemOfFieldDefense(const int32 FieldDefenseId, FTrainingQueueItem& OutItem);

	// Shows which resource stalls the field defense under construction, at its pit.
	FInsufficientResourceText M_FieldDefenseInsufficientResourceText;

	/**
	 * @brief Tells the player in the world, at the pit, which resource stalls the field defense under construction.
	 * @param ActiveItem The active queue item that could not pay for this tick.
	 */
	void ShowFieldDefenseInsufficientResourcesText(const FTrainingQueueItem& ActiveItem);

	bool EnsureActiveItemIsValid(const FTrainingQueueItem* const ActiveQueueItem) const;


	/**
	 * @brief Final function before queue item is removed.
	 * Removes the first item from the queue and updates the UI.
	 */
	void TrainingCompleteRemoveFromQueue();

	/**
	 * @brief Called by TrainingCompleteRemoveFromQueue, provides the spawned actor to the trainer.
	 * @param FinishedItem The item that was finished.
	 */
	void PropagateSpawnedActorToTrainer(FTrainingQueueItem FinishedItem);

	UPROPERTY()
	TWeakObjectPtr<ACPPController> M_PlayerController;
	bool GetIsValidPlayerController() const;

	TWeakInterfacePtr<ITrainer> M_OwningTrainer;
	bool GetIsValidOwningTrainer() const;

	inline void DetermineSpawnActiveItem(FTrainingQueueItem* ActiveItem);

	UPROPERTY()
	AActor* M_SpawnedActor;

	void MakeActorReadyForSpawn(AActor* ActorToMakeReady) const;

	/**
	 * @brief Gives a trained unit its rally point's action. Squads act when they would make their spawn move;
	 * other units replace the spawn move at once. Units that cannot do the action keep the spawn move.
	 */
	void IssueRallyActionToTrainedUnit(AActor* TrainedActor, const FVector& RallyLocation) const;
	void PlayTrainingCompletedVoiceLine(const AActor* TrainedActor) const;

	/**
	 * @brief If the M_TrainingMenuManager is set we are primary selected and need to update the UI.
	 * @note Will provide a queue item with default values if the next item is null.
	 */
	void RefreshTrainingMenuIfPrimary(
	) const;

	bool RemoveLastQueueItemOfOption(
		const FTrainingOption& TrainingOption,
		bool& bOutRemovedActiveItem,
		EAsyncTrainingRequestState& OutRequestStateOfRemovedActiveItem,
		FTrainingQueueItem& OutRemovedItem);

	// Set to true if the item in the queue is finished but waiting for async asset to be loaded.
	bool M_WaitForLoadingAsset = false;

	// Destroys the spawned actor and reset the pointer.
	void DestroySpawnedActor();

	void CancelAsyncLoadingRequest(EAsyncTrainingRequestState State);

	UPROPERTY()
	FTrainerSettings M_TrainerSettings;


	FVector GetDefaultWayPoint() const;

	// Contains if the queue is on pause and whether the trainer is able to train.
	FTrainingEnabled M_TrainingEnabled;


	void BeginPlay_InitPlayerResourceManager();
	void BeginPlay_InitPlayerController();


	/** @brief
	 * Generates a point that is navigatable on the nav mesh, preferabily close to the desired point.
	 * @param DesiredPoint The point to spawn close to.
	 */
	FVector GetValidSpawnPoint(const FVector& DesiredPoint) const;

	// The progressbar that can be used by the training component.
	UPROPERTY()
	TWeakObjectPtr<UTimeProgressBarWidget> M_OwnerProgressBar;

	bool GetIsValidProgressionBar() const;


	UPROPERTY()
	TWeakObjectPtr<UPlayerResourceManager> M_PlayerResourceManager;
	bool GetIsValidPlayerResourceManager() const;

	/**
	 * @brief Updates the UI clock if primary selected to reflect the resource insufficiency state.
	 * Also updates the ProgressionBar.
	 * @param bAtInsufficientResources Whether the queue is paused or not by resource insufficiencies
	 * @param ActiveItem The currently active item that is being trained.
	 * @pre IMPORTANT: IF the queue jumped from paused by resources to un-paused by resources then make sure that
	 * the remaining time for this first un-paused-tick is already updated to prevent sync errors.
	 */
	void UpdateUIQueueForInsufficientResourceState(const bool bAtInsufficientResources,
	                                               const FTrainingQueueItem& ActiveItem);

	void DebugTrainingComp(const FString& Message, const FColor& Color = FColor::Blue) const;

	void RefundManualRemoval(const FTrainingQueueItem& RemovedItem) const;

	// ----------------------------- Requirement Logic --------------------------
	void InitTrainerComp_StartRequirementCheckTimer();
	FTimerHandle M_RequirementCheckHandle;

	/** Remove all items in the queue whose keyed requirement snapshot is no longer met. Refund paid progress.
	 * @return Whether we performed a UI refresh request ( to update the UI If this trainer is the primary selected one).
	 * @note No UI refresh request is performed if the queue was not modified; returning false in that case.
	 */
	bool RemoveInvalidRequirementItems_AndRefund();

	/** GC-visible store of requirement snapshots, indexed by RequirementKey. */
	UPROPERTY()
	TMap<int32, TObjectPtr<URTSRequirement>> M_LiveRequirementSnapshots;

	/** Monotonic key generator for requirement snapshots. */
	UPROPERTY()
	int32 M_NextRequirementKey = 1;

	UPROPERTY()
	bool bM_UseTrainingPreview = false;
};
