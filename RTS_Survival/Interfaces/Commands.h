// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once
#include "CoreMinimal.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/Interfaces/AttackMove/AttackMoveGiveUp.h"
#include "RTS_Survival/Player/Abilities.h"
#include "RTS_Survival/UnitData/UnitAbilityEntry.h"
#include "RTS_Survival/Units/Aircraft/AirBase/AircraftOwnerComp/AircraftOwnerComp.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/AimAbilityComponent/AimAbilityTypes/AimAbilityTypes.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/AttachedWeaponAbilityComponent/AttachWeaponAbilityTypes.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/ModeAbilityComponent/ModeAbilityTypes.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/TurretSwapComponent/TurretSwapAbilityTypes.h"
#include "RTS_Survival/RTSComponents/TowMechanic/TowAbilityTypes/TowAbilityTypes.h"
#include "RTS_Survival/TechTree/Technologies/Technologies.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "TimerManager.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/GrenadeComponent/GrenadeAbilityTypes/GrenadeAbilityTypes.h"
#include "UObject/Interface.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/VehicleModules/CrewRepairAbilityTypes.h"
#include "RTS_Survival/RTSComponents/MedicComponent/HealAbilityTypes.h"
#include "Commands.generated.h"
struct FUnitCost;
struct FPDMergeOffer;
class UActionUIManager;
class UPlayerTechManager;
class ACPPResourceMaster;
class AItemsMaster;
class UHarvester;
class UResourceComponent;
enum class EModeAbilityType : uint8;
// Forward declaration.
class RTS_SURVIVAL_API ICommands;

UENUM(BlueprintType)
enum class ECommandQueueError : uint8
{
	NoError,
	QueueFull,
	QueueInactive,
	QueueHasPatrol,
	AbilityNotAllowed,
	CommandDataInvalid,
	AbilityOnCooldown,
	AbilityNotInCastRange,
	NotEnoughRadixite,
	NotEnoughMetal,
	NotEnoughVehicleParts,
	MissingTechRequirement,
	// The research waits for a building, e.g. a tier 2 field kit for the Communication Center.
	MissingBuildingRequirement,
};

/**
 * Contains all possible data for any command in the queue.
 */
USTRUCT()
struct FQueueCommand
{
	GENERATED_BODY()

public:
	UPROPERTY()
	EAbilityID CommandType;

	// Non-reflected, host-local provenance for rechecking a delayed player order at the queue front.
	uint64 OwnerSerial = 0;
	uint8 OrderViewer = 0;
	uint8 OrderSeat = 0;
	uint8 OrderKind = 0;

	UPROPERTY()
	FVector TargetLocation;

	UPROPERTY()
	TWeakObjectPtr<AActor> TargetActor;

	UPROPERTY()
	FRotator TargetRotator;

	UPROPERTY()
	int32 CustomType;

	// Only on IdMove: the unit stops to fight the enemies it meets on the way and carries on afterwards.
	// Stays a move for everything else, so arrival, chaining and final rotation need no attack move cases.
	UPROPERTY()
	bool bIsAttackMove = false;

	static constexpr int32 DefaultCustomType = 0;

	EBehaviourAbilityType GetBehaviourAbilitySubtype() const
	{
		return static_cast<EBehaviourAbilityType>(CustomType);
	}

	EModeAbilityType GetModeAbilitySubtype() const
	{
		return static_cast<EModeAbilityType>(CustomType);
	}

	EFieldConstructionType GetFieldConstructionSubtype() const
	{
		return static_cast<EFieldConstructionType>(CustomType);
	}

	EGrenadeAbilityType GetGrenadeAbilitySubtype() const
	{
		return static_cast<EGrenadeAbilityType>(CustomType);
	}

	EAimAbilityType GetAimAbilitySubtype() const
	{
		return static_cast<EAimAbilityType>(CustomType);
	}

	EAttachWeaponAbilitySubType GetAttachedWeaponAbilitySubtype() const
	{
		return static_cast<EAttachWeaponAbilitySubType>(CustomType);
	}

	ETurretSwapAbility GetTurretSwapAbilitySubtype() const
	{
		return static_cast<ETurretSwapAbility>(CustomType);
	}

	ETowedActorTarget GetTowActorAbilitySubtype() const
	{
		return static_cast<ETowedActorTarget>(CustomType);
	}

	ETechnology GetResearchTechnologySubtype() const
	{
		return static_cast<ETechnology>(CustomType);
	}

	ECrewRepairAbilityType GetCrewRepairAbilitySubtype() const
	{
		return static_cast<ECrewRepairAbilityType>(CustomType);
	}

	/** @return Whether CustomType holds a valid ECrewRepairAbilityType (EnableRepair or DisableRepair). */
	bool GetHasValidCrewRepairAbilitySubtype() const
	{
		return CustomType == static_cast<int32>(ECrewRepairAbilityType::EnableRepair)
			|| CustomType == static_cast<int32>(ECrewRepairAbilityType::DisableRepair);
	}

	FQueueCommand()
		: CommandType(EAbilityID::IdNoAbility)
		  , TargetLocation(FVector::ZeroVector)
		  , TargetActor(nullptr)
		  , TargetRotator(FRotator::ZeroRotator)
		  , CustomType(DefaultCustomType)
	{
	}
};


/** @brief Identifies one active ability suppression; stale handles are ignored on release. */
USTRUCT()
struct FAbilitySuppressionHandle
{
	GENERATED_BODY()

	int32 SourceIndex = INDEX_NONE;
	uint32 Generation = 0;

	bool IsValid() const
	{
		return SourceIndex != INDEX_NONE;
	}

	void Reset()
	{
		SourceIndex = INDEX_NONE;
		Generation = 0;
	}
};

/** @brief Backing storage of one command-card slot whose entry is hidden by at least one suppression source. */
USTRUCT()
struct FAbilitySuppressionSlot
{
	GENERATED_BODY()

	// The full hidden entry, including CustomType, costs and live cooldown.
	UPROPERTY()
	FUnitAbilityEntry BackingEntry;

	// One bit per suppression source currently hiding this slot.
	uint32 OwnerMask = 0;
};

/** @brief One suppression owner (e.g. crew repair or a behaviour) and the ability IDs it hides. */
USTRUCT()
struct FAbilitySuppressionSource
{
	GENERATED_BODY()

	static constexpr int32 MaxSuppressedAbilities = 8;

	UPROPERTY()
	TWeakObjectPtr<UObject> Source;

	EAbilityID AbilityIds[MaxSuppressedAbilities] = {};
	int32 AbilityCount = 0;
	uint32 Generation = 0;
	bool bIsActive = false;

	bool GetSuppresses(const EAbilityID AbilityId) const
	{
		for (int32 AbilityIndex = 0; AbilityIndex < AbilityCount; ++AbilityIndex)
		{
			if (AbilityIds[AbilityIndex] == AbilityId)
			{
				return true;
			}
		}
		return false;
	}
};

UENUM()
enum class ECommandQueueClearReason : uint8
{
	QueueCompleted,
	Cancelled,
	ReplacedByImmediateCommand,
	QueueDisabled,
	OwnerDestroyed,
};

/**
* @brief: Commands are added using AddAbilityToCommands(EAbilityID) if m_bStopAddingCommands is false
* then the ability will be added to this array.
*
* If this is the first ability added:w
* ExecuteNexCommand(executeCurrenCommand = false) is used which increments the index and
* executes the command on that index.
* 
* In blueprint after a Execute[CommandName] was completed DoneExecutingCommand is called.
* this function calls, ExecuteNextCommand(executeCurrentCommand = false) to execute the next ability
*
* @note: ---------ON Disabling Command ACTIVITY--------- 
* The command queue can be set to no longer accept new commands by calling SetCommandQueueEnabled(false).
* This means that all the public functions used to add a specific command to the queue will return false.
* This can be undone by calling SetCommandQueueEnabled(true) which will allow the unit to accept new commands again.
* This also clears the command queue!
* 
* @note: ---------ON Patrol in queue Command ---------
* @note On non-shift commands issued; if patrol is found in the queue then we disregard the command and do not add it.
* 
* @note: ---------ON INDICES INITIALIZATION---------
* @note Indices start at -1 after a reset.
*
* @note: ---------ON Abilities and ActionButtons---------
* @note If a direct ActionButton is pressed and shift is held, then the ability is added to the list like regular
* abilities. If no shift is held then Commands is reset and the ability added, making it the first ability to be
* executed. 
*/
UCLASS()
class RTS_SURVIVAL_API UCommandData : public UObject
{
	GENERATED_BODY()

	friend class ICommands;
	friend struct FRTSOrderExecutor;
	friend struct FRTSOrderSmoke;
	friend struct FPDMergeOrdersTestAccess;
	friend struct FRTSOwnerView;
	friend class UApplyBehaviourAbilityComponent;
public:
	UCommandData(const FObjectInitializer& ObjectInitializer);
	bool GetIsCardSlotAvailableForGenericAbility(int32 CardIndex) const;
	/** @return True for a grant on the effective card or in suppression backing storage. */
	bool GetHasAbilityGrant(EAbilityID Ability, int32 CustomType) const;

	/** @brief Copies the current and pending live Merge orders for local presentation. */
	void CopyPDMergeOrders(TArray<FQueueCommand>& OutOrders) const;

	virtual void BeginDestroy() override;

	// The effective card: suppressed entries appear as IdNoAbility until their suppression ends.
	const TArray<FUnitAbilityEntry>& GetAbilities() const { return M_Abilities; }

	TArray<EAbilityID> GetAbilityIds(const bool bExcludeNoAbility = false) const;

	void SetAbilities(const TArray<FUnitAbilityEntry>& Abilities);

	/** Grow the existing command card without rebuilding its grants or discarding suppressed entries. */
	bool EnsureAbilitySlot(int32 SlotIndex);

	void SetPlayerResourceManger(UPlayerResourceManager* PlayerResourceManager);

	bool SwapAbility(const EAbilityID OldAbility, const EAbilityID NewAbility);
	bool SwapAbility(const EAbilityID OldAbility, const FUnitAbilityEntry& NewAbility);
	bool SwapAbility(const EAbilityID OldAbility, int32 OldCustomType, const FUnitAbilityEntry& NewAbility);

	/**
	 *
	 * @param NewAbility Ability to add.
	 * @param AtIndex Optional: provide a specific index to add the ability to.
	 * @param Costs Optional: costs stored on the ability entry for UI and queue payment.
	 * @return Whether we could add the ability to an empty slot in the array.
	 */
	bool AddAbility(const EAbilityID NewAbility, const int32 AtIndex, const FUnitCost& Costs = FUnitCost());
	bool AddAbility(const FUnitAbilityEntry& NewAbility, const int32 AtIndex);
	/** @return Whether the ability could be successfully removed */
	bool RemoveAbility(const EAbilityID AbilityToRemove);
	bool RemoveAbility(const EAbilityID AbilityToRemove, int32 CustomType);

	/**
	 * @brief: Set up the CommandData with the owner of this CommandData.
	 * @param Owner: The owner of this CommandData struct.
	 * @note call this in the owner's constructor.
	 */
	void InitCommandData(ICommands* Owner);

	/** @return The currently active commandItem for this unit.
	 * @note returned item has EAbilityID::IdNoAbility if no command is active.
	 */
	EAbilityID GetCurrentActiveCommand() const;

	/**
	 * @brief Used by movement executors to avoid tearing down locomotion between chained move commands.
	 * @return True when the command after the active one is move or reverse move.
	 * @note Keep queue-index ownership inside UCommandData so derived classes do not depend on CurrentIndex internals.
	 */
	bool GetHasQueuedMovementCommandAfterActive() const;

	// Returns true if we are currently move to or reversing.
	bool GetIsCurrentCommandAMovementCommand()const;

	/**
	 * @brief Allows movement executors to detect chain handoff and skip stationary-start delay between consecutive moves.
	 * @return True when the command before the active one was move or reverse move.
	 * @note This preserves queue encapsulation while enabling chain-specific movement policies.
	 */
	bool GetHasPreviousMovementCommandBeforeActive() const;

	EAbilityID GetCurrentlyActiveCommandType() const;

	/**
	 * @return Goal of the last move in the queue; unset when the unit is not carrying out a move, a retreat or an attack
	 * move right now. A fight on the way of an attack move belongs to that move.
	 */
	TOptional<FVector> GetLastMoveGoal() const;

	/** @return Whether the running command is an attack move; the active command then reads as IdMove. */
	bool GetIsActiveCommandAttackMove() const;

	/** @return The monotonically increasing token assigned to the current command execution. */
	uint64 GetCurrentCommandExecutionSerial() const { return M_CurrentCommandExecutionSerial; }

	bool GetIsQueueFull() const;

	int32 GetQueuedFieldConstructionCommandCount(const EFieldConstructionType ConstructionType) const;

	void UpdateActionUI();

	bool StartCooldownOnAbility(const EAbilityID AbilityID, const int32 CustomType);

	/**
	 * @brief Hides abilities from the effective card while preserving their entries, indices, costs and
	 * cooldowns; hidden cooldowns keep ticking. Overlapping sources share hidden slots.
	 * @param Source Owner of this suppression, e.g. crew repair or a behaviour.
	 * @param AbilityIds Abilities to hide; IdNoAbility and duplicates are ignored.
	 * @return Handle for EndAbilitySuppression; invalid if no suppression source slot was free.
	 */
	FAbilitySuppressionHandle BeginAbilitySuppression(UObject* Source, TConstArrayView<EAbilityID> AbilityIds);

	/** @brief Releases one suppression; an entry reappears only when no other source hides it. Idempotent. */
	void EndAbilitySuppression(FAbilitySuppressionHandle& InOutHandle);

	/**
	 * @brief Pauses the queue for a source such as a suppressed squad: the running command stops but stays in the
	 * queue, and orders given meanwhile queue up as usual, but none starts until every hold has ended. Then the
	 * waiting command runs, so neither a player's order nor an AI formation's move is lost or refused.
	 * @param Source Owner of this hold; holding again with the same source does nothing.
	 */
	void BeginCommandExecutionHold(UObject* Source);

	/** @brief Ends one source's hold; when none is left the command that waited starts. Idempotent. */
	void EndCommandExecutionHold(UObject* Source);

	bool GetIsCommandExecutionHeld() const;

	/** @brief Starts the command the owner delayed (ICommands::GetMustDelayCommand), unless something else holds it. */
	void StartCommandDelayedByOwner();

	/** @return True while the active queue entry is not running because a hold or its owner's delay keeps it waiting. */
	bool GetIsActiveCommandWaitingForHoldRelease() const { return bM_IsActiveCommandWaitingForHoldRelease; }

	/** @brief Reserves the final card slot for CrewRepair; fails if the loadout already uses it. */
	bool ReserveCrewRepairAbilitySlot();

	bool GetIsCrewRepairAbilitySlotReserved() const { return bM_IsCrewRepairSlotReserved; }

	/** @brief Writes only the reserved final slot; an empty entry clears it. @return True if the entry changed. */
	bool SetCrewRepairAbilityEntry(const FUnitAbilityEntry& NewEntry);

	FUnitAbilityEntry GetCrewRepairAbilityEntry() const;

private:
	// ---- Ability suppression ----
	static constexpr int32 MaxAbilitySuppressionSources = 8;

	// Card-slot backing entries; indices match M_Abilities.
	UPROPERTY()
	FAbilitySuppressionSlot M_AbilitySuppressionSlots[DeveloperSettings::GamePlay::ActionUI::MaxAbilitiesForActionUI];

	UPROPERTY()
	FAbilitySuppressionSource M_AbilitySuppressionSources[MaxAbilitySuppressionSources];

	bool bM_IsCrewRepairSlotReserved = false;

	void ApplySuppressionSourceToCard(int32 SourceIndex);
	void EndSuppressionSource(int32 SourceIndex);
	void HideCardSlotForSource(int32 CardIndex, int32 SourceIndex);
	void RestoreSuppressedCardSlot(int32 CardIndex);
	void RebuildAbilitySuppressionsForNewCard();
	void ReleaseStaleAbilitySuppressions();
	void HideNewlyAddedAbilityIfSuppressed(int32 CardIndex);
	int32 FindFreeSuppressionSourceIndex() const;
	int32 FindSuppressedBackingIndex(EAbilityID AbilityId, int32 CustomType) const;
	bool GetIsCardSlotSuppressed(int32 CardIndex) const;
	bool GetIsReservedCrewRepairCardIndex(int32 CardIndex) const;
	bool GetHasDuplicateAbilityEntry(const FUnitAbilityEntry& NewAbility) const;
	int32 FindFreeGenericCardSlot() const;
	bool PlaceAbilityInFreeGenericSlot(const FUnitAbilityEntry& NewAbility);
	bool TryRemoveSuppressedBackingEntry(EAbilityID AbilityToRemove, int32 CustomType);
	bool TrySwapSuppressedBackingEntry(EAbilityID OldAbility, int32 OldCustomType, const FUnitAbilityEntry& NewAbility);
	bool GetHasSuppressedAbilityOnCooldown() const;
	bool TickSuppressedAbilityCooldowns();
	bool GetIsQueuedCrewRepairStillAllowed(const FQueueCommand& QueuedCommand);
	// The manager that updates the ability UI for this unit.
	// If set the unit is primary selected.
	UPROPERTY()
	TWeakObjectPtr<UActionUIManager> M_ActionUIManager;

	UPROPERTY()
	TWeakObjectPtr<UPlayerResourceManager> M_PlayerResourceManager;
	// The player that pays for this unit's orders, as last read from the living unit. Kept because refunds also run
	// while the unit is being destroyed, when its owner can no longer be asked. INDEX_NONE: never read.
	int32 M_PayingPlayer = INDEX_NONE;
	[[nodiscard]] bool EnsureIsValidPlayerResourceManager() const;

	

	const FQueueCommand* GetCurrentQueuedCommand() const;

	inline bool GetIsPrimarySelected() const { return M_ActionUIManager.IsValid(); };

	bool GetIsQueuedCommandStillAllowed(const FQueueCommand& QueuedAbility);
	bool GetCanQueuedShieldActivationExecute() const;
	bool GetIsQueuedCommandAbilityIdStillOnUnit(EAbilityID AbilityId) const;
	bool GetDoesQueuedCommandRequireSubtypeEntry(EAbilityID AbilityId) const;
	FUnitAbilityEntry* GetAbilityEntryForQueuedCommandSubtype(const FQueueCommand& QueuedCommand);
	FString GetQueuedCommandSubtypeSuffix(const FQueueCommand& QueuedCommand) const;
	bool GetIsAbilityEntryOnCooldown(EAbilityID AbilityId, const FUnitAbilityEntry* AbilityEntry,
	                                              const FString& SubtypeSuffix) const;

	void OnCommandInQueueCancelled(const FQueueCommand& CancelledCommand);
	/**
	 * Debug function that prints the queue to the screen or logs.
	 */
	void PrintCommands() const;

	/**
	 * @param CommandToCheck The EAbilityID to search for in the queue.
	 * @return Whether the queue has that command anywhere.
	 */
	bool GetHasCommandInQueue(EAbilityID CommandToCheck) const;

	/**
	 * Adds the given command data to the queue. 
	 * If this is the first command, we immediately execute it.
	 */
	ECommandQueueError AddAbilityToTCommands(
		EAbilityID Ability,
		const FVector& Location = FVector::ZeroVector,
		AActor* TargetActor = nullptr,
		const FRotator& Rotation = FRotator::ZeroRotator,
		const int32 CustomType = FQueueCommand::DefaultCustomType
	);

	void StartCooldownForCommand(const FQueueCommand& Command);

	/**
	 * Execute either the next command (if bExecuteCurrentCommand=false) 
	 * or re-execute the current command (if bExecuteCurrentCommand=true).
	 */
	void ExecuteCommand(bool bExecuteCurrentCommand);

	/**
	 * Clears the command queue and resets indexes.
	 */
	void ClearCommands(const ECommandQueueClearReason Reason);

	// Keeps the running command and drops the queued commands behind it; no-op when nothing runs.
	void ClearQueuedCommandsAfterActive();

	// Puts the command in front of the running one, which is terminated now and executed again afterwards.
	void InsertCommandBeforeActive(const FQueueCommand& NewCommand);

	// While set, AddAbilityToTCommands inserts in front of the running command instead of appending.
	// Only set through a scoped guard in ICommands::...BeforeActiveCommand.
	bool bM_InsertNewCommandBeforeActive = false;

	// While set, the running command is stopped for an inserted one: a move queued behind it is no hand-off, so
	// the unit has to brake instead of rolling on into the inserted command.
	bool bM_IsStoppingActiveForInsertedCommand = false;

	// Only set through a scoped guard in ICommands::AttackMoveToLocation: the next move is queued as an attack move.
	bool bM_QueueNextMoveAsAttackMove = false;

	// ---- Command execution hold ----
	// Sources pausing the queue (BeginCommandExecutionHold); a destroyed source no longer holds it.
	UPROPERTY()
	TArray<TWeakObjectPtr<UObject>> M_CommandExecutionHoldSources;

	// The entry at CurrentIndex is not running: a hold terminated it or kept it from starting. It must not be
	// terminated again, and it starts when the last hold ends.
	bool bM_IsActiveCommandWaitingForHoldRelease = false;

	void StopActiveCommandForHold();
	void PruneDestroyedCommandExecutionHoldSources();

	// ---- Attack move ----
	// Runs for as long as an attack move or the attack it inserted is active and stops itself after that.
	FTimerHandle M_AttackMoveScanTimerHandle;

	// Execution serial of the attack an attack move inserted, so a player's own attack is left alone.
	uint64 M_AttackMoveEngagementSerial = 0;

	// Which targets this order has left because nothing came through to them; only used on maps with UAttackMoveRule.
	FAttackMoveGiveUp M_AttackMoveGiveUp;

	void StartAttackMoveScan();
	void StopAttackMoveScan();
	void AttackMoveScanTick();
	void RequestAttackMoveTarget();
	void OnAttackMoveTargetFound(uint64 ScanExecutionSerial, AActor* Target);
	void EndAttackMoveEngagementIfTargetIsGone(const FQueueCommand& EngagementCommand);
	bool GetMustLeaveAttackMoveTarget(const AActor& Unit, const AActor& Target);
	bool GetIsLeftAloneOnAttackMove(const AActor& Target);

	// Every fight on an attack move adds a queue entry; this keeps a long march from running the queue full.
	void DropExecutedCommandsBeforeActive();

	ECommandQueueError PayForAbilityCosts(const EAbilityID AbilityId,
	                                      const int32 Subtype) const;
	void RefundCommandsThatHaveNotStarted() const;
	void RefundCommand(const FQueueCommand& CommandToRefund) const;

	/**
	 * @return If the queue is active and we optionally check for no Patrol commands
	 */
	ECommandQueueError IsQueueActiveAndNoPatrol() const;

	/**
	 * Whether the queue is enabled (accepting new commands).
	 */
	bool bM_IsCommandQueueEnabled;


	/** If true, the unit is spawning and hasn't received any commands yet. */
	bool bM_IsSpawning;

	/**
	 * The maximum number of commands we can store is 16.
	 */
	static const int32 MAX_COMMANDS = 16;

	uint64 M_LastOwnerSerial = 0;
	/** The fixed-size array of commands. */
	UPROPERTY()
	FQueueCommand M_TCommands[MAX_COMMANDS];

	// The Abilities this unit has; initialised with data from game state.
	UPROPERTY()
	TArray<FUnitAbilityEntry> M_Abilities;
	bool bM_HostCardInstalled = false;
	int32 GetAbilityIndexById(EAbilityID AbilityId) const;

	/** The number of valid commands in M_TCommands. */
	int32 NumCommands;

	/** The index of the currently active command in M_TCommands. 
	    -1 means "no active command." */
	int32 CurrentIndex;

	// Prevents delayed asynchronous completions from resolving a newer command that reuses the same ability id.
	uint64 M_CurrentCommandExecutionSerial = 0;

	/**
	 * The "Owner" that implements ICommands and holds this UCommandData.
	 */
	ICommands* M_Owner;

	FTimerHandle M_AbilityCooldownTimerHandle;

	FUnitAbilityEntry* GetAbilityEntry(const EAbilityID AbilityId);
	// Also requires the custom type of the ability entry to match.
	FUnitAbilityEntry* GetAbilityEntryOfCustomType(const EAbilityID, int32 CustomType);
	const FUnitAbilityEntry* GetAbilityEntry(const EAbilityID AbilityId) const;
	bool HasAbilityOnCooldown() const;
	void StartAbilityCooldownTimer();
	void StopAbilityCooldownTimer();
	void AbilityCoolDownTick();


	struct FFinalRotation
	{
		FRotator Rotation;
		bool bIsSet;
		// Guard to avoid double idle broadcast when we inject a rotate command.
		bool bFinishedCommandQueueWithFinalRotation = false;

		// policy for reverse-arrival handling (default keeps reverse ignores final rotation behaviour.)
		bool bForceFinalRotationRegardlessOfReverse = false;
	};


	// The final rotation for the unit to take after all commands are finished, the valid flag has to be set for it to take
	// action.
	FFinalRotation M_FinalRotation;

	/** @return NoError if the queue is active, has no patrol commands, is active and is not full! */
	ECommandQueueError GetCanAddAnythingNewToQueue() const;


	/** @brief If this command is a movement command we save the final rotation and set the final rotation flag to set
	 * only call this for commands added to the END of the queue! */
	void SetRotationFlagForFinalMovementCommand(const EAbilityID NewFinalCommand, const FRotator& Rotation);


	void ExecuteBehaviourAbility(const EBehaviourAbilityType BehaviourAbility, const bool bByPassQueue) const;
	void ExecuteModeAbility(const EModeAbilityType ModeAbility) const;
	void ExecuteDisableModeAbility(const EModeAbilityType ModeAbility) const;

	/**
     * @brief Some queue commands are not represented as Action UI abilities.
     * These commands must not be rejected just because they are missing from M_Abilities.
     */
	bool IsAbilityRequiredOnCommandCard(const EAbilityID CommandType) const;

	void TerminateFieldConstructionCommand();
};
// This class does not need to be modified.
UINTERFACE(MinimalAPI, BlueprintType, NotBlueprintable)
class UCommands : public UInterface
{
	GENERATED_BODY()
};

DECLARE_MULTICAST_DELEGATE(FOnUnitIdleAndNoNewCommands);
/**
 * Contains a framework for all commands that can be executed by a unit.
 * @note Setup:
 * @note Overwrites in base cpp class: Need to overwrite:
 * @note 0) GetCommandData() in derived classes and call InitCommandData()
 * @note 1) DoneExecutingCommand Call super.
 */
class RTS_SURVIVAL_API ICommands
{
	GENERATED_BODY()

	// Execute commands need to be accessible by the prepare command functions in the CommandData struct.
	friend UCommandData;
	friend struct FRTSOrderExecutor;
	// To call DoneExecutingCommand.
	friend class RTS_SURVIVAL_API UTask_VehicleMoveTo;
	friend class RTS_SURVIVAL_API UBehVehicleStunned;

public:
	// Delegate called when the unit is idle and has no new commands in the queue.
	FOnUnitIdleAndNoNewCommands OnUnitIdleAndNoNewCommandsDelegate;

	void SetPrimarySelected(UActionUIManager* ActionUIManager);

	int32 GetConstructionAbilityCount();

	FUnitCost GetAbilityCosts(const EAbilityID Ability, const int32 Subtype);
	EAbilityID GetCurrentActiveCommand();
	int32 GetQueuedFieldConstructionCommandCount(const EFieldConstructionType ConstructionType);

	virtual bool GetIsSquadUnit() { return false; }

	virtual void UnstuckSquadMoveUp(const float ZOffset);

	virtual void SetRTSOverlapEvasionEnabled(const bool bEnabled);
	virtual bool GetIsUnitInCombat()const;

	/**
	 * @brief Asked when an order arrives that would interrupt the running command (any order given without shift).
	 * @return True while the running command must finish first; the order then waits right behind it.
	 */
	virtual bool GetMustFinishActiveCommandBeforeNewOrder() const { return false; }

	/** @brief Sets a simple flag to indicate that this unit has not recieved any player commands yet.
	 * Will be reset as soon as any order is issued (other than the spawn order)
	 */
	void SetIsSpawning(const bool bIsSpawning);

	// -----------------------------------------------------------------------
	// ================== Ability Utilities =========================
	// -----------------------------------------------------------------------
	/**
	 * @brief Initialized with the abilities as found in the GameState for the unit type that owns this CommandData.
	 * Because the unit subtype is usually set in derived bp, this is done with a timer on the frame after beginplay to
	 * ensure the right data is used.
	 * @param Abilities The abilities to use for this unit.
	 */
	void InitAbilityArray(const TArray<FUnitAbilityEntry>& Abilities);

	void InitAbilityArray(const TArray<EAbilityID>& Abilities);

	TArray<FUnitAbilityEntry> GetUnitAbilityEntries();

	TArray<EAbilityID> GetUnitAbilities();
	/**
	 * @brief Allows adding or removing abilities at runtime for the unit.
	 * @param Abilities The new ability array for the unit.
	 */
	void SetUnitAbilitiesRunTime(const TArray<FUnitAbilityEntry>& Abilities);

	void SetUnitAbilitiesRunTime(const TArray<EAbilityID>& Abilities);

	/**
	 * 
	 * @param NewAbility Ability to add. 
	 * @param AtIndex Optional: provide a specific index to add the ability to.
	 * @param Costs Optional: costs stored on the ability entry for UI and queue payment.
	 * @return Whether we could add the ability to an empty slot in the array. 
	 */
	bool AddAbility(const EAbilityID NewAbility, const int32 AtIndex = INDEX_NONE, const FUnitCost& Costs = FUnitCost());
	bool AddAbility(const FUnitAbilityEntry& NewAbility, const int32 AtIndex = INDEX_NONE);
	/** @return Whether the ability could be successfully removed */
	bool RemoveAbility(const EAbilityID AbilityToRemove);
	bool RemoveAbility(const EAbilityID AbilityToRemove, int32 CustomType);

	/**
	 * @brief: Swaps the new ability in the ability array for the old ability if found.
	 * @param OldAbility The ability to swap out.
	 * @param NewAbility The ability to swap in. 
	 * @return Whether the swap was successful.
	 */
	bool SwapAbility(const EAbilityID OldAbility, const EAbilityID NewAbility);
	bool SwapAbility(const EAbilityID OldAbility, const FUnitAbilityEntry& NewAbility);
	bool SwapAbility(const EAbilityID OldAbility, int32 OldCustomType, const FUnitAbilityEntry& NewAbility);


	bool HasAbility(const EAbilityID AbilityToCheck);
	bool StartCooldownOnAbility(const EAbilityID AbilityID, const int32 CustomType);

	// -----------------------------------------------------------------------
	// ================== End Ability Utilities =========================
	// -----------------------------------------------------------------------

	virtual bool GetIsScavenger() { return false; }
	virtual bool GetIsRepairUnit() { return false; }
	virtual bool GetCanCaptureUnits() { return false; }
	virtual float GetUnitRepairRadius() { return 100.f; }

	/** @return Will return the harvester component if this unit implements one.*/
	virtual UHarvester* GetIsHarvester();

	/** @return Whether the IsSpawning flag is set; this means the unit has not yet recieved any commands from the player.*/
	bool GetIsSpawning();


	// Omits the queue and immediately sets all resource conversion components associated with the unit
	// to enabled or disabled.
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="Commands")
	virtual void NoQueue_SetResourceConversionEnabled(const bool bEnabled);

	/**
	 * @brief Command-card path: a unit with several converters (a deployed nomadic vehicle and its expansions) only
	 * toggles the converters of the clicked button's conversion type.
	 * @param bEnabled Whether to start or stop conversion.
	 * @param ConversionType The clicked entry's CustomType (EResourceConversionAbilityType).
	 */
	void NoQueue_SetResourceConversionTypeEnabled(const bool bEnabled, const int32 ConversionType);
	/**
	 * @brief Moves the unit to the provided location, adds the move command to the command queue.
	 * or executes it immediately depending on the provided reset.
	 * @param bSetUnitToIdle: Whether the unit should clear all previous commands making this ability the first
	 * in the list to be executed.
	 * @param FinishedMovementRotation
	 * @param bForceFinalRotationRegardlessOfReverse
	 * @return Whether the command could be added; command queue has not been stopped
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="Commands")
	virtual ECommandQueueError MoveToLocation(
		const FVector& Location,
		const bool bSetUnitToIdle, const FRotator& FinishedMovementRotation,
		const bool bForceFinalRotationRegardlessOfReverse = false);

	/**
	 * @brief Moves like MoveToLocation, but the unit stops to fight every enemy it meets on the way and then carries on.
	 * @param Location Where the unit ends up.
	 * @param bSetUnitToIdle Whether the unit should clear all previous commands making this ability the first
	 * in the list to be executed.
	 * @param FinishedMovementRotation The rotation to take after arriving.
	 * @param bForceFinalRotationRegardlessOfReverse Keep the final rotation when the unit arrives in reverse.
	 * @return Same errors as MoveToLocation.
	 * @note Not on the command card; a unit without IdAttack on its card makes a regular move.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="Commands")
	virtual ECommandQueueError AttackMoveToLocation(
		const FVector& Location,
		const bool bSetUnitToIdle, const FRotator& FinishedMovementRotation,
		const bool bForceFinalRotationRegardlessOfReverse = false);

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="Commands")
	virtual ECommandQueueError Reinforce(const bool bSetUnitToIdle);

	void SetForceFinalRotationRegardlessOfReverse(bool ForceUseFinalRotation);

	// On Arrow override this is set to true: KEEP final rotation Regardless of reversing.
	// Legacy behavior (when set to false): ignore final rotation on reverse.
	bool GetForceFinalRotationRegardlessOfReverse();

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="Commands")
	virtual ECommandQueueError StopCommand();

	/** @brief Queues the consented bodies after validating the target and current card.
	 * @param Host Recipient of the gift.
	 * @param Offer Immutable upper bound and original bodies.
	 * @param bResetQueue Whether to replace current orders on acceptance.
	 * @return The queue or admission result.
	 */
	ECommandQueueError MergeInto(AActor& Host, const FPDMergeOffer& Offer, bool bResetQueue);

	/** @return The immediate gift verdict. The current order keeps running. */
	ECommandQueueError UsePDGift(const FVector& Point);

	/**
	 * @brief The unit Attacks the provided actor, adds the attack command to the command queue.
	 * or executes it immediately depending on the provided reset.
	 * @param bSetUnitToIdle: Whether the unit should clear all previous commands making this ability the first
	 * in the queue to be executed.
	 * @return Whether the command could be added; command queue has not been stopped
	 */

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="Commands")
	virtual ECommandQueueError AttackActor(
		AActor* Target,
		const bool bSetUnitToIdle);

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="Commands")
	virtual ECommandQueueError CaptureActor(AActor* CaptureTarget, const bool bSetUnitToIdle);
	/**
	 * @brief Activates a behavior ability for the unit.
	 * 
	 * This function allows the unit to execute a specific behavior ability, either immediately or by adding it to the 
	 * command queue. Behavior abilities are predefined actions or states that the unit can perform, such as sprinting 
	 * 
	 * @param BehaviourAbility The type of behavior ability to activate. This is specified using the EBehaviourAbilityType enum.
	 * @param bSetUnitToIdle If true, the unit will instantly activate the behaviour; ignoring the queue.
	 *                       If false, the ability will be added to the end of the command queue and executed in sequence.
	 *                       
	 *@note The bSetUnitToIdle here allows for immediate execution of the behaviour without interrupting the current command queue.  
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="Commands")
	virtual ECommandQueueError ActivateBehaviourAbility(const EBehaviourAbilityType BehaviourAbility,
	                                                    const bool bSetUnitToIdle);
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="Commands")
	virtual ECommandQueueError
	FieldConstruction(const EFieldConstructionType FieldConstruction, const bool bSetUnitToIdle,
	                  const FVector& ConstructionLocation, const FRotator& ConstructionRotation, AActor* StaticPreview);

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="Commands")

	virtual ECommandQueueError ActivateModeAbility(const EModeAbilityType ModeAbilityType, const bool bSetUnitToIdle);

	virtual ECommandQueueError DisableModeAbility(const EModeAbilityType ModeAbilityType, const bool bSetUnitToIdle);

	/**
	 * @brief Queues instant technology research if the unit exposes the matching technology subtype.
	 * @param Technology Technology subtype on the command-card entry.
	 * @param RequiredTechnologies Technologies that must already be researched.
	 * @param bSetUnitToIdle Whether the unit should clear previous commands before researching.
	 * @return NoError only when requirements pass and the command could be queued.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="Commands")
	virtual ECommandQueueError ResearchTechnology(ETechnology Technology,
	                                            const TArray<ETechnology>& RequiredTechnologies,
	                                            bool bSetUnitToIdle);


	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="Commands")
	virtual ECommandQueueError AttackGround(
		const FVector& Location,
		const bool bSetUnitToIdle);


	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="Commands")
	virtual ECommandQueueError PatrolToLocation(
		const FVector& Location,
		const bool bSetUnitToIdle);

	/**
	 * @brief Patrols between the current position and the location while marching (squads only).
	 * @param Location The far end of the march.
	 * @param bSetUnitToIdle Whether the unit should clear all previous commands making this ability the first
	 * to be executed.
	 * @note Scripted order: the ability does not need to be on the command card.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="Commands")
	virtual ECommandQueueError MarchToLocation(
		const FVector& Location,
		const bool bSetUnitToIdle);

	virtual ECommandQueueError GrappleToLocation(const FVector& Location, bool bSetUnitToIdle);


	/**
	 * @brief Moves the unit in reverse to the provided location, adds the move command to the command queue.
	 * or executes it immediately depending on the provided reset.
	 * @param bSetUnitToIdle: Whether the unit should clear all previous commands making this ability the first
	 * in the list to be executed.
	 * @return Whether the command could be added; command queue has not been stopped
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="Commands")
	virtual ECommandQueueError ReverseUnitToLocation(
		const FVector& Location,
		const bool bSetUnitToIdle);


	/**
	 * @brief Turns the unit in the direction of the specified rotator
	 * @param WorldRotation The rotator to turn towards.
	 * @param bSetUnitToIdle Whether the unit should clear all previous commands making this ability the first
	 * in the list to be executed.
	 * @return Whether the command could be added; command queue has not been stopped
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="Commands")
	virtual ECommandQueueError RotateTowards(
		const FRotator& WorldRotation,
		const bool bSetUnitToIdle);

	/**
	 * @brief Orders the unit to create a building at the given location, adds the command to the command queue.
	 * or executes it immediately depending on the provided reset.
	 * @param Location: The location to place the building.
	 * @param WorldRotation: The Rotation to place the building with.
	 * @param bSetUnitToIdle: Whether the unit should clear all previous commands making this ability the first
	 * in the list to be executed.
	 * @return Whether the command could be added; command queue has not been stopped
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="Commands")
	virtual ECommandQueueError CreateBuildingAtLocation(
		const FVector Location,
		const FRotator WorldRotation,
		const bool bSetUnitToIdle);

	/**
	 * @brief Orders the unit to harvest resources at the given location, adds the command to the command queue.
	 * @param TargetResource The actor with a resource component to harvest. 
	 * @param bSetUnitToIdle Whether the unit should clear all previous commands making this ability the first
	 * @return Whether the command could be added; command queue has not been stopped
	 */

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="Commands")
	virtual ECommandQueueError HarvestResource(
		AActor* TargetResource,
		const bool bSetUnitToIdle);

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="Commands")
	virtual ECommandQueueError ReturnCargo(
		const bool bSetUnitToIdle);

	/**
	 * @brief Return Cargo to the building the player clicked: the harvester unloads there and waits for its bays,
	 * however long, instead of picking the closest drop-off.
	 * @param DropOffActor The clicked building (or its unload station); null behaves as ReturnCargo.
	 * @param bSetUnitToIdle Whether the order replaces the running command (no shift).
	 */
	ECommandQueueError ReturnCargoToDropOff(AActor* DropOffActor, const bool bSetUnitToIdle);


	/**
	 * @brief Orders the unit to pick up the item at the given location of provided item, adds the command to the command queue.
	 * @param TargetItem The item to pick up.
	 * @param bSetUnitToIdle Whether the unit should clear all previous commands making this ability the first to be
	 * executed.
	 * @return Whether the command could be added; command queue has not been stopped
	 */

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="Commands")
	virtual ECommandQueueError PickupItem(
		AItemsMaster* TargetItem,
		const bool bSetUnitToIdle);


	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="Commands")
	virtual ECommandQueueError DigIn(const bool bSetUnitToIdle);

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="Commands")
	virtual ECommandQueueError BreakCover(const bool bSetUnitToIdle);

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="Commands")
	virtual ECommandQueueError PickUpBridge(const bool bSetUnitToIdle);

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="Commands")
	virtual ECommandQueueError SwitchWeapons(const bool bSetUnitToIdle);


	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="Commands")
	virtual ECommandQueueError FireRockets(const bool bSetUnitToIdle);

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="Commands")
	virtual ECommandQueueError CancelFireRockets(const bool bSetUnitToIdle);

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="Commands")
	virtual ECommandQueueError ThrowGrenade(const FVector& Location, const bool bSetUnitToIdle, const EGrenadeAbilityType GrenadeAbilityType);

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="Commands")
	virtual ECommandQueueError CancelThrowingGrenade(const bool bSetUnitToIdle,
	                                                 const EGrenadeAbilityType GrenadeAbilityType);

	/**
	 * @brief Queues the aim ability with the provided target location and subtype.
	 * @param Location World location to aim at.
	 * @param bSetUnitToIdle Whether the unit should clear all previous commands making this ability the first.
	 * @param AimAbilityType Subtype to execute.
	 * @return Whether the command could be added; command queue has not been stopped.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="Commands")
	virtual ECommandQueueError AimAbility(const FVector& Location, const bool bSetUnitToIdle,
	                                      const EAimAbilityType AimAbilityType);

	/**
	 * @brief Queues the cancel aim ability used while moving to range.
	 * @param bSetUnitToIdle Whether the unit should clear all previous commands making this ability the first.
	 * @param AimAbilityType Subtype to cancel.
	 * @return Whether the command could be added; command queue has not been stopped.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="Commands")
	virtual ECommandQueueError CancelAimAbility(const bool bSetUnitToIdle, const EAimAbilityType AimAbilityType);

	/**
	 * @brief Queues an attached weapon ability at the provided location if in range.
	 * @param TargetLocation World location to target.
	 * @param bSetUnitToIdle Whether the unit should clear all previous commands making this ability the first.
	 * @param AttachedWeaponAbilityType Subtype to execute.
	 * @return Whether the command could be added; command queue has not been stopped.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="Commands")
	virtual ECommandQueueError FireAttachedWeaponAbility(const FVector& TargetLocation, const bool bSetUnitToIdle,
	                                                     const EAttachWeaponAbilitySubType AttachedWeaponAbilityType);

	/**
	 * @brief Queues the turret swap command for units that expose subtype-driven turret swap components.
	 * This indirection allows one ability id to represent two-way swaps while preserving cooldown and
	 * command-card subtype transitions managed by the component itself.
	 * @param bSetUnitToIdle Whether to clear queued commands before adding this command.
	 * @param TurretSwapAbilityType Subtype used to locate the active turret swap component.
	 * @return Whether the command could be added and is allowed by cooldown/ability ownership checks.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="Commands")
	virtual ECommandQueueError SwapTurret(const bool bSetUnitToIdle, const ETurretSwapAbility TurretSwapAbilityType);
	/**
	 * @brief Determines whether the provided command is in the command queue.
	 * @param CommandToCheck The command to check for.
	 * @return Whether the command is anywhere in the queue. 
	 */
	bool GetHasCommandInQueue(const EAbilityID CommandToCheck);

	/**
	 * Converts the building back into a vehicle.
	 * @param bSetUnitToIdle Whether the unit should clear all previous commands making this ability the first
	 * @return Whether the command could be added; command queue has not been stopped
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="Commands")
	virtual ECommandQueueError ConvertToVehicle(const bool bSetUnitToIdle);

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="Commands")
	virtual ECommandQueueError ScavengeObject(AActor* TargetObject, bool bSetUnitToIdle);

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="Commands")
	virtual ECommandQueueError RepairActor(AActor* TargetObject, bool bSetUnitToIdle);

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="Commands")
	virtual ECommandQueueError ReturnToBase(const bool bSetUnitToIdle);

	/**
	 * @brief Queues a retreat command that moves the unit to a safe fallback location.
	 * @param RetreatLocation Destination used when retreating.
	 * @param bSetUnitToIdle Whether the unit should clear all previous commands making this ability the first.
	 * @return Whether the command could be added; command queue has not been stopped.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="Commands")
	virtual ECommandQueueError RetreatToLocation(const FVector& RetreatLocation, const bool bSetUnitToIdle);

	/** @return the current command of the unit. */
	EAbilityID GetActiveCommandID();

	bool GetIsUnitIdle();

	/** @return The target actor of the running command, e.g. the unit an attack command is aimed at; null if none. */
	AActor* GetActiveCommandTargetActor();

	/**
	 * @brief Drops every queued command behind the running one so a new order can be appended right after it,
	 * without interrupting the running command. Dropped commands are refunded like cancelled ones.
	 */
	void ClearQueuedCommandsAfterActive();

	/**
	 * @brief Throws a grenade before the running command; that command and the rest of the queue resume afterwards.
	 * Used by the enemy ability AI so an attacking squad returns to its target (and its later orders) after the throw.
	 * @param Location Where the grenade should land.
	 * @param GrenadeAbilityType Grenade subtype on the command card.
	 * @return Same errors as ThrowGrenade; an idle unit simply starts throwing.
	 */
	ECommandQueueError ThrowGrenadeBeforeActiveCommand(const FVector& Location,
	                                                   const EGrenadeAbilityType GrenadeAbilityType);

	/**
	 * @brief Fires an aim ability before the running command; that command and the rest of the queue resume afterwards.
	 * @param Location Where the ability is aimed.
	 * @param AimAbilityType Aim ability subtype on the command card.
	 * @return Same errors as AimAbility; an idle unit simply starts the ability.
	 */
	ECommandQueueError AimAbilityBeforeActiveCommand(const FVector& Location, const EAimAbilityType AimAbilityType);

	/**
	 * @brief Attacks before the running command; that command and the rest of the queue resume once the attack is done.
	 * This is how an attack move fights: the move runs again from where the fight ended.
	 * @param Target The enemy to attack.
	 * @return Same errors as AttackActor.
	 */
	virtual ECommandQueueError AttackActorBeforeActiveCommand(AActor* Target);

	/**
	 * @brief Polled while an attack move runs; a unit that returns false keeps walking.
	 * @return Whether this unit can stop for a fight right now. False on units without attack move logic.
	 */
	virtual bool GetCanStartAttackMoveEngagement() const { return false; }

	/**
	 * @brief Terminates the current command and clears the command queue which sets the unit to idle.
	 * @post Unit is ready to execute a (new) command.
	 */
	void SetUnitToIdle();

	void TerminateActiveCommand(const UCommandData* CommandData);

	/** @brief Executes the next command in Commands, or sets unit to idle state.
	 * @param AbilityFinished: The ability that has finished executing.
	 * @note needs to be virtual to be able to use in Blueprints.
	 */
	UFUNCTION(BlueprintCallable, Category = "Commands", meta = (BlueprintProtected = "true"))
	virtual void DoneExecutingCommand(EAbilityID AbilityFinished);

	/**
	 * @brief Resolves an asynchronous command only while its original execution still owns the queue.
	 * @param AbilityFinished Ability expected at the active queue index.
	 * @param CommandExecutionSerial Token captured when that command execution started.
	 * @return True when the matching command was terminated and the queue advanced.
	 */
	bool TryDoneExecutingCommand(EAbilityID AbilityFinished, uint64 CommandExecutionSerial);

	/**
	 * @brief Guards custom asynchronous phases that must inspect ownership before invoking their completion policy.
	 * @param ExpectedAbility Ability expected at the active queue index.
	 * @param CommandExecutionSerial Token captured when that command execution started.
	 * @return True only while both the ability and execution token still match.
	 */
	bool GetDoesCurrentCommandExecutionMatch(EAbilityID ExpectedAbility, uint64 CommandExecutionSerial);

	/**
	 * @brief Asked before a command starts; a delayed one waits in the queue like under a hold, until the unit calls
	 * UCommandData::StartCommandDelayedByOwner. Unlike a hold this can let some abilities through.
	 */
	virtual bool GetMustDelayCommand(EAbilityID Ability) const { return false; }

	/** Called after a command gains its execution serial and before its ability-specific execution begins. */
	virtual void OnCommandExecutionStarting(EAbilityID AbilityStarting);

	/**
	 * @brief An enter-cargo order on an actor without UCargo (a trench): walk there and take its cover instead.
	 * @param CoverActor The ordered target.
	 * @param bSetUnitToIdle Replace the current queue.
	 * @return The move order's queue result.
	 */
	ECommandQueueError EnterCargo_TakeCoverAtTargetInstead(const AActor& CoverActor, bool bSetUnitToIdle);

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="Commands")
	virtual ECommandQueueError EnterCargo(
		AActor* CarrierActor,
		const bool bSetUnitToIdle);

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="Commands")
	virtual ECommandQueueError ManAbandonedTeamWeapon(
		AActor* TeamWeaponActor,
		const bool bSetUnitToIdle);
	virtual ECommandQueueError TowActor(AActor* ActorToTow, const ETowedActorTarget TowSubtype,
	                                   const bool bSetUnitToIdle);
	virtual ECommandQueueError DetachTow(const bool bSetUnitToIdle);

	/**
	 * @brief Action-button entry of CrewRepair; the exact card subtype must be present.
	 * EnableRepair follows normal replacement/shift-queue semantics; DisableRepair acts immediately,
	 * even while the queue is busy, and is never queued behind the running repair.
	 * @param Subtype Card subtype that was pressed.
	 * @param bSetUnitToIdle Replace the current queue when enabling (no Shift held).
	 * @return NoError when the repair was queued or disabled.
	 */
	virtual ECommandQueueError CrewRepair(ECrewRepairAbilityType Subtype, bool bSetUnitToIdle);

	/** @return Whether this unit's crew is currently repairing destroyed vehicle modules. */
	virtual bool GetIsCrewRepairActive() const { return false; }

	/**
	 * @brief Queues a heal order for a medic squad; its card must hold an IdHeal entry.
	 * @param TargetActor Allied squad unit to heal, together with the injured soldiers of its squad.
	 * @param bSetUnitToIdle Replace the current queue (no Shift held).
	 * @return NoError when the heal order was queued.
	 */
	virtual ECommandQueueError HealTarget(AActor* TargetActor, bool bSetUnitToIdle);

	/**
	 * @brief Card button of the HealingDisabled entry: ends the running heal order at once and is never queued.
	 * @return NoError when the card shows the cancel entry.
	 */
	virtual ECommandQueueError CancelHeal();

	/**
	 * @brief Queues the order that sends a squad into nearby cover and puts it on hold position once it is there.
	 * @param bSetUnitToIdle Replace the current queue (no Shift held).
	 * @return NoError when the order was queued; its card must hold an IdEnterCoverAndHold entry.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Commands")
	virtual ECommandQueueError EnterCoverAndHold(bool bSetUnitToIdle);

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "Commands")
	virtual ECommandQueueError ActivateShield(const bool bSetUnitToIdle);

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="Commands")
	virtual ECommandQueueError RegisterAsBlackboardIdle(const bool bSetUnitToIdle);

	// Enqueue: exit from current carrier/transport.
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="Commands")
	virtual ECommandQueueError ExitCargo(const bool bSetUnitToIdle);

	/**
	 * @brief helper to obtain owner location.
	 * @return The location of the actor implementing this interface.
	 */
	virtual FVector GetOwnerLocation() const =0;

	virtual AActor* GetOwnerActor() =0;

	/**
	 * @brief Helper to obtain the name of the owner.
	 * @return The name of the actor implementing this interface.
	 */
	virtual FString GetOwnerName() const =0;

	virtual void OnActorBeingTowed(AActor* TowingVehicle, class UVehicleTowComponent* TowComp);

	virtual void ExecuteDetachTowCommand();
	virtual void ExecuteCrewRepairCommand(ECrewRepairAbilityType Subtype);
	virtual void ExecuteHealCommand(AActor* TargetActor);
	// Not a queue command: called directly by CancelHeal.
	virtual void ExecuteCancelHealCommand();
	virtual void ExecuteEnterCoverAndHoldCommand();
	virtual void ExecuteActivateShieldCommand();
	
	/**
	 * @return The command data used by this unit. Like MoveToLocations and TargetActors.
	 */
	virtual UCommandData* GetIsValidCommandData() =0;
	

protected:
	// Called when the last command was terminated and the unit has no new commands in the queue.
	virtual void OnUnitIdleAndNoNewCommands();
	/**
	 * @brief Move the unit to the specified location.
	 * @param MoveToLocation The location to move to.
	 */
	virtual void ExecuteMoveCommand(const FVector MoveToLocation);

	/** @brief Stops all logic used for move commands..*/
	virtual void TerminateMoveCommand();

	/**
	 * @brief Used when a new immediate move replaces an active move before it can see the next queued move.
	 * This preserves locomotion so rapid movement commands do not create move-stop-move behaviour.
	 */
	virtual void TerminateMoveCommandForMovementReplacement();

	virtual void ExecuteReinforceCommand(AActor* ReinforcementTarget);
	virtual void TerminateReinforceCommand();

	virtual void ExecuteStopCommand();
	/**
	 * @brief Attack the specified target.
	 * @param TargetActor The actor to attack.
	 */
	virtual void ExecuteAttackCommand(AActor* TargetActor);

	/** @brief Run When the unit finished their attack command.*/
	virtual void TerminateAttackCommand();

	virtual void ExecuteAttackGroundCommand(const FVector GroundLocation);

	/** @brief Run When the unit finished their attack command.*/
	virtual void TerminateAttackGroundCommand();

	/**
	 * @brief Move the unit to the specified location.
	 * @param PatrolToLocation The location to move to.
	 */
	virtual void ExecutePatrolCommand(const FVector PatrolToLocation);

	virtual void TerminatePatrolCommand();

	/** @brief March-patrol between the current position and the location; finishes at once on non-squads. */
	virtual void ExecuteGrappleCommand(const FVector& Location);
	virtual void TerminateGrappleCommand() {}
	virtual bool CanExecuteWhilePerched(EAbilityID Ability) const { return true; }

	virtual void ExecuteMarchCommand(const FVector MarchToLocation);

	virtual void TerminateMarchCommand();

	/**
	 * @brief Force-reverse moves the unit to the specified location.
	 * @param ReverseToLocation The location to reverse move to.
	 */
	virtual void ExecuteReverseCommand(const FVector ReverseToLocation);

	/** @brief Run when the unit finished their turn towards command.*/
	virtual void TerminateReverseCommand();

	/**
	 * @brief Used when a new immediate move replaces an active reverse move before queue chaining is visible.
	 * This preserves locomotion so rapid movement commands do not create reverse-stop-move behaviour.
	 */
	virtual void TerminateReverseCommandForMovementReplacement();

	/**
	 * @brief Rotates the unit towards the specified rotator.
	 * @param RotateToRotator The rotator to rotate towards.
	 * @param IsQueueCommand Whether this command needs to call DoneExecutingCommand or is not called from queue
	 * but separately.
	 */
	virtual void ExecuteRotateTowardsCommand(const FRotator RotateToRotator, const bool IsQueueCommand);

	/** @brief Run when the unit finished their move command.*/
	virtual void TerminateRotateTowardsCommand();

	/**
	 * @brief Instruct the unit to build a structure at the provided location with the provided world rotation.
	 * @param BuildingLocation: The location of the builing.
	 * @param BuildingRotation: The world rotation of the building.
	 */
	virtual void ExecuteCreateBuildingCommand(const FVector BuildingLocation, const FRotator BuildingRotation);

	/** @brief Stops all logic used for move commands..*/
	virtual void TerminateCreateBuildingCommand();

	/** @brief Instruct the unit to convert back to a vehicle. */
	virtual void ExecuteConvertToVehicleCommand();

	/** @brief Stops all logic used for TerminateConvertToVehicleCommand.*/
	virtual void TerminateConvertToVehicleCommand();

	virtual void ExecuteHarvestResourceCommand(ACPPResourceMaster* TargetResource);

	virtual void TerminateHarvestResourceCommand();

	/** @param PlayerChosenDropOffActor The building of ReturnCargoToDropOff; null for the closest drop-off. */
	virtual void ExecuteReturnCargoCommand(AActor* PlayerChosenDropOffActor);
	virtual void TerminateReturnCargoCommand();

	virtual void ExecutePickupItemCommand(AItemsMaster* TargetItem);

	virtual void TerminatePickupItemCommand();

	virtual void ExecuteSwitchWeaponsCommand();
	virtual void TerminateSwitchWeaponsCommand();

	virtual void ExecuteScavengeObject(AActor* TargetObject);
	virtual void TerminateScavengeObject();

	virtual void ExecuteDigIn();
	virtual void TerminateDigIn();

	virtual void ExecuteBreakCover();
	virtual void TerminateBreakCover();

	virtual void ExecutePickUpBridge();
	virtual void TerminatePickUpBridge();

	virtual void ExecuteFireRockets();
	virtual void TerminateFireRockets();

	virtual void ExecuteCancelFireRockets();
	virtual void TerminateCancelFireRockets();


	/**
	 * @brief Executes the grenade throw ability for this squad.
	 * @param TargetLocation World target to throw the grenade towards.
	 */
	virtual void ExecuteThrowGrenadeCommand(const FVector TargetLocation, const EGrenadeAbilityType GrenadeAbilityType);
	virtual void TerminateThrowGrenadeCommand(const EGrenadeAbilityType GrenadeAbilityType);
	virtual void ExecuteCancelThrowGrenadeCommand(const EGrenadeAbilityType GrenadeAbilityType);
	virtual void TerminateCancelThrowGrenadeCommand(const EGrenadeAbilityType GrenadeAbilityType);

	virtual void ExecuteAimAbilityCommand(const FVector TargetLocation, const EAimAbilityType AimAbilityType);
	virtual void TerminateAimAbilityCommand(const EAimAbilityType AimAbilityType);
	virtual void ExecuteCancelAimAbilityCommand(const EAimAbilityType AimAbilityType);
	virtual void TerminateCancelAimAbilityCommand(const EAimAbilityType AimAbilityType);

	virtual void ExecuteAttachedWeaponAbilityCommand(const FVector TargetLocation,
	                                                 const EAttachWeaponAbilitySubType AttachedWeaponAbilityType);
	virtual void TerminateAttachedWeaponAbilityCommand(const EAttachWeaponAbilitySubType AttachedWeaponAbilityType);

	/**
	 * @brief Executes a turret swap ability subtype on the matching turret swap component.
	 * @param TurretSwapAbilityType Subtype currently active on the command card.
	 */
	virtual void ExecuteTurretSwapCommand(const ETurretSwapAbility TurretSwapAbilityType);

	/**
	 * @brief Terminates an in-flight turret swap command.
	 * @param TurretSwapAbilityType Subtype that was executing.
	 */
	virtual void TerminateTurretSwapCommand(const ETurretSwapAbility TurretSwapAbilityType);

	virtual void ExecuteRepairCommand(AActor* TargetActor);
	virtual void TerminateRepairCommand();

	virtual void ExecuteReturnToBase();
	virtual void TerminateReturnToBase();

	virtual void ExecuteRetreatCommand(const FVector RetreatLocation);
	virtual void TerminateRetreatCommand();

	virtual void ExecuteEnterCargoCommand(AActor* CarrierActor);
	virtual void TerminateEnterCargoCommand();

	virtual void ExecuteManAbandonedTeamWeaponCommand(AActor* TeamWeaponActor);
	virtual void TerminateManAbandonedTeamWeaponCommand();
	virtual void ExecuteTowActorCommand(AActor* TowTargetActor, const ETowedActorTarget TowSubtype);
	virtual void TerminateTowActorCommand();
	virtual void TerminateDetachTowCommand();
	/** @brief Queue termination of CrewRepair; the caller owns queue progression, so no DoneExecutingCommand. */
	virtual void TerminateCrewRepairCommand(ECrewRepairAbilityType Subtype);
	void TerminateCrewRepairCommandForCurrentQueue();
	virtual void TerminateHealCommand();
	virtual void TerminateEnterCoverAndHoldCommand();
	virtual void TerminateActivateShieldCommand();
	void ExecuteRegisterUnitAsBlackboardIdleCommand();
	void TerminateRegisterUnitAsBlackboardIdleCommand();

	virtual void ExecuteExitCargoCommand();
	virtual void TerminateExitCargoCommand();

	virtual void ExecuteCaptureCommand(AActor* CaptureTarget);
	virtual void TerminateCaptureCommand();

	virtual void ExecuteFieldConstructionCommand(const EFieldConstructionType FieldConstruction,
	                                             const FVector& ConstructionLocation,
	                                             const FRotator& ConstructionRotation, AActor* StaticPreviewActor);
	virtual void TerminateFieldConstructionCommand(EFieldConstructionType FieldConstructionType,
	                                               AActor* StaticPreviewActor);

	virtual void ExecuteResearchTechnologyCommand(ETechnology Technology);
	virtual void TerminateResearchTechnologyCommand(ETechnology Technology);

	virtual void NoQueue_ExecuteSetResourceConversionEnabled(const bool bEnabled);
	// Defaults to the untyped toggle: units with a single converter have nothing to filter.
	virtual void NoQueue_ExecuteSetResourceConversionTypeEnabled(const bool bEnabled, const int32 ConversionType);
	/**
	 * @brief Allows for custom unit-specific logic when the unit is reset for a new command.
	 * Logic common to all units like stopping behaviour trees and movement is handled by the CommandData struct.
	 */
	virtual void SetUnitToIdleSpecificLogic() =0;

	/**
	 * @brief An order was queued behind the running command because GetMustFinishActiveCommandBeforeNewOrder was
	 * true; the unit must end that command as soon as it may, so the order runs.
	 */
	virtual void OnNewOrderHeldBehindActiveCommand() {}


	// Util to stop behaviour trees on any IcommandUnit.
	virtual void StopBehaviourTree() =0;

	// Util to stop movement on any ICommand unit.
	virtual void StopMovement() =0;

	/**
	 * @brief Sets whether this queue is able to accept new commands.
	 * @note If set to true, then the queue is cleared of any 
	 */
	void SetCommandQueueEnabled(const bool bSetEnabled);

	/**
	 * @brief Will rotate towards the last saved movement rotation direction in the command data if the set flag is
	 * true, this means that the last command was a movement command of which the rotation direction was saved.
	 */
	void RotateTowardsFinalMovementRotation();

	/** @brief Used to disable the final movement rotation flag by hand which can be done if a unit ended in reverse,
	 * then we do not call the rotate to but need to reset it so it will not be executed after any future commands. */
	void ResetRotateTowardsFinalMovementRotation();

private:
	bool GetAreTechnologyRequirementsMet(const TArray<ETechnology>& RequiredTechnologies) const;
	UPlayerTechManager* GetPlayerTechManagerForOwner() const;
	// Called on DoneExecutingCommand.
	void TerminateCommand(EAbilityID AbilityToKill);
	ECommandQueueError StopPDMergeHost(AActor& Host);
	void SetPDMergeSourceIdle(UCommandData& Queue);
	void FinishPDMergeExecution(UCommandData& Queue);
	void TerminatePDMergeCommand();

	/**
	 * @brief Chooses full idle reset or movement-preserving replacement before adding an immediate move.
	 * @param UnitCommandData Command queue state that still contains the active command being replaced.
	 */
	void PrepareForImmediateMovementCommand(UCommandData* UnitCommandData);

	/**
	 * @brief SetUnitToIdle for an order that replaces the queue (bSetUnitToIdle). When the running command may not be
	 * interrupted, it keeps running instead and only the commands queued behind it are dropped, so the new order
	 * waits right behind it. System resets (towing, stuns, loading) call SetUnitToIdle and always interrupt.
	 */
	void SetUnitToIdleForNewOrder();

	/**
	 * @brief Routes active move/reverse termination through replacement hooks before the queue is cleared.
	 * @param CommandData Command queue state used to identify which movement command is currently active.
	 */
	void TerminateActiveMovementCommandForMovementReplacement(const UCommandData* CommandData);

	ECommandQueueError GetIsAbilityOnCommandCardAndNotOnCooldown(const EAbilityID AbilityToCheck);
};
