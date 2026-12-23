// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Behaviour.h"
#include "Misc/TVariant.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/VehicleModules/VehicleModuleBalance.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/VehicleModules/VehicleModuleBehaviour.h"
#include "BehaviourComp.generated.h"

class UBehaviour;
class URTSComponent;
class UActionUIManager;
class UAnimatedTextWidgetPoolManager;
class UAnimatedIconWidgetPoolManager;
enum class EMutatorClass : uint8;
enum class ETankSubtype : uint8;

/** @brief Stores only the selected display payload and schedules only behaviours that actually repeat. */
struct FBehaviourCompAnimatedFeedbackState
{
	TWeakObjectPtr<UBehaviour> Behaviour;
	// Icons are first so icon-only entries never construct or copy a text string.
	TVariant<FBehaviourIconSettings, FBehaviourTextSettings> DisplaySettings;
	float RepeatIntervalSeconds = 0.f;
	double NextDisplayTimeSeconds = 0.0;
	// INDEX_NONE means infinite; other values count remaining displays after the initial one.
	int32 RemainingRepeats = 0;
};

USTRUCT()
struct FPendingBehaviourAdd
{
	GENERATED_BODY()
	
	UPROPERTY()
	TSubclassOf<UBehaviour> BehaviourClass = nullptr;
	bool bHasCustomLifetime = false;
	float CustomLifetimeSeconds = 0.f;
	// Optional setup of the new instance before stack rules run; kept so a queued add configures it too.
	TFunction<void(UBehaviour&)> ConfigureNewBehaviour;
};

/** @brief The exact behaviour instance owned by one vehicle module slot plus its latest desired state. */
USTRUCT()
struct FBehaviourCompModuleSlot
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<UVehicleModuleBehaviour> Instance = nullptr;

	UPROPERTY()
	TSubclassOf<UVehicleModuleBehaviour> DesiredClass = nullptr;

	UPROPERTY()
	FVehicleModuleBehaviourContext DesiredContext;
};

/**
 * @brief Component that owns and manages lifecycle of behaviours.
 */
UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class RTS_SURVIVAL_API UBehaviourComp : public UActorComponent
{
	GENERATED_BODY()

public:
	UBehaviourComp();

	/**
	 * @brief Add a new behaviour instance of the provided class.
	 * @param BehaviourClass Class to instantiate and add.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void AddBehaviour(TSubclassOf<UBehaviour> BehaviourClass);

	/**
	 * @brief Add a behaviour instance with a custom lifetime to align with external timing.
	 * @param BehaviourClass Class to instantiate and add.
	 * @param CustomLifetimeSeconds Override duration in seconds for timed behaviours.
	 */
	void AddBehaviourWithDuration(TSubclassOf<UBehaviour> BehaviourClass, const float CustomLifetimeSeconds);

	/**
	 * @brief Add a behaviour with a custom lifetime whose instance is set up before the stack rules run, so a Refresh
	 * copies the configured values (e.g. a per-weapon damage per second) onto the existing instance.
	 * @param BehaviourClass Class to instantiate and add.
	 * @param CustomLifetimeSeconds Override duration in seconds for timed behaviours.
	 * @param ConfigureNewBehaviour Called on the new instance right after creation; must not capture raw UObjects.
	 */
	void AddBehaviourWithDurationConfigured(TSubclassOf<UBehaviour> BehaviourClass, const float CustomLifetimeSeconds,
	                                        TFunction<void(UBehaviour&)> ConfigureNewBehaviour);

	/**
	 * @brief Remove a behaviour instance matching the provided class.
	 * @param BehaviourClass Class used to find a behaviour to remove.
	 */

	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void RemoveBehaviour(TSubclassOf<UBehaviour> BehaviourClass);

	/**
	 * @brief Swap an existing behaviour class for a new one.
	 * @param BehaviourClassToReplace Class used to find the behaviour that will be removed.
	 * @param BehaviourClassToAdd Class used to create the replacing behaviour.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void SwapBehaviour(TSubclassOf<UBehaviour> BehaviourClassToReplace, TSubclassOf<UBehaviour> BehaviourClassToAdd);

	/**
	 * @brief Rebuild all active behaviours by removing instances and re-adding their classes.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void RefreshAllBehaviours();

	/**
	 * @brief Debug draw current behaviours above the owning actor.
	 * @param DurationSeconds How long the debug string should persist.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void DebugDrawBehaviours(const float DurationSeconds) const;

	UFUNCTION(BlueprintCallable, NotBlueprintable)
	TArray<UBehaviour*> GetBehaviours() const { return M_Behaviours; }

	/** @return What the unit's panel lists. On a client this adds the host's effects, which only show and do nothing. */
	TArray<UBehaviour*> GetShownBehaviours() const;
	/** @brief Client: the effects the host's unit has, as their class identities. */
	void NetCopy_ShowEffects(TConstArrayView<uint8> Identities);
	TConstArrayView<uint8> NetCopy_GetEffects() const { return M_NetEffects; }

	/**
     * @brief Find the first behaviour instance with an exact matching class.
     * @param BehaviourClass Behaviour class to search for.
     * @return First matching behaviour, or nullptr when none exists / invalid input.
     */
	UFUNCTION(BlueprintCallable, NotBlueprintable)
	UBehaviour* GetBehaviourByClass(const TSubclassOf<UBehaviour>& BehaviourClass) const;

	/**
	 * @brief Find all behaviour instances with an exact matching class.
	 * @param BehaviourClass Behaviour class to search for.
	 * @return Array of matching behaviours (can be empty).
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable)
	TArray<UBehaviour*> GetBehavioursByClass(const TSubclassOf<UBehaviour>& BehaviourClass) const;

	/**
	 * @brief Forward a UI hover event to the matching behaviour instance.
	 * @param bIsHovering Whether the behaviour icon is hovered.
	 * @param BehaviourUIData UI data for the hovered behaviour widget.
	 */
	void OnBehaviourHovered(const bool bIsHovering, const FBehaviourUIData& BehaviourUIData);

	void RegisterActionUIManager(UActionUIManager* ActionUIManager);

	/**
	 * @brief Keeps at most one exact behaviour instance per vehicle module, bypassing class/stack matching so
	 * unrelated instances of the same class stay intact. Applied now, or at the next safe processing boundary.
	 * @param SlotIndex Fixed module slot of the owning tank.
	 * @param DesiredClass Behaviour of the module's current state; null removes the slot's instance silently.
	 * @param Context Module identity and state supplied to the behaviour before OnAdded.
	 */
	void SetModuleBehaviour(int32 SlotIndex, TSubclassOf<UVehicleModuleBehaviour> DesiredClass,
	                        const FVehicleModuleBehaviourContext& Context);

	/** @brief Removes only this module's instance, if any. */
	void RemoveModuleBehaviour(int32 SlotIndex);

	/**
	 * @brief Applies queued module slot changes unless behaviours are iterating; then they drain after the tick.
	 * @return True when every queued module change has been applied.
	 */
	bool CommitModuleBehaviourChanges();

	/** @brief Broadcast after queued module behaviour changes were applied at a safe boundary. */
	FSimpleMulticastDelegate& GetOnModuleBehavioursApplied() { return M_OnModuleBehavioursApplied; }

	/**
	 * Behaviours added at BeginPlay, for unit variants that keep a behaviour all game without wiring AddBehaviour in
	 * their event graph (e.g. Rus_Vehicle_IS-2_Soviet firing HEAT through BP_Beh_Permanent_SetHEATShells).
	 */
	UPROPERTY(EditDefaultsOnly, Category = "Behaviours")
	TArray<TSubclassOf<UBehaviour>> StartingBehaviours;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
	                           FActorComponentTickFunction* ThisTickFunction) override;

private:
#if WITH_DEV_AUTOMATION_TESTS
	friend struct FBehaviourAnimatedFeedbackTestAccess;
#endif

	/**
	 * @brief Apply a deferred refresh-all request made while behaviour ticking was active.
	 */
	void ProcessPendingRefreshAllBehaviours();
	void RemoveAllNonModuleBehaviours();

	// ---- Vehicle module slots ----
	bool IsModuleOwnedBehaviour(const UBehaviour* Behaviour) const;
	bool GetIsValidModuleSlotIndex(int32 SlotIndex) const;
	bool GetCanApplyModuleBehaviourChangesNow() const;
	void ApplyPendingModuleBehaviourSlots();
	void ApplyModuleBehaviourSlotsInMask(uint32 SlotMask);
	void ApplyModuleBehaviourSlot(int32 SlotIndex);
	void AddModuleBehaviourInstance(int32 SlotIndex);
	void ClearModuleSlotForRemovedInstance(const UBehaviour* RemovedBehaviour);
	// Refresh path: recreate every module instance from its desired class and context.
	void RecreateModuleBehaviourSlots();
	void ResetModuleBehaviourSlots();

	// One reflected slot per vehicle module instance; owns the module behaviour for garbage collection.
	UPROPERTY()
	FBehaviourCompModuleSlot M_ModuleBehaviourSlots[VehicleModuleBalance::MaxModuleInstances];

	// Slots whose desired state changed while behaviours were iterating; latest desired state wins.
	uint32 M_PendingModuleSlotMask = 0;

	bool bM_IsApplyingModuleBehaviours = false;

	// Refresh requested while ticking; module slots are recreated with the deferred refresh.
	bool bM_HasPendingModuleSlotRefresh = false;

	FSimpleMulticastDelegate M_OnModuleBehavioursApplied;
	/**
	 * @brief Execute all pending behaviour operations after a tick loop.
	 */
	void ProcessPendingOperations();
	/**
	 * @brief Apply queued behaviour additions deferred during ticking.
	 */
	void ProcessPendingAdds();
	/**
	 * @brief Apply queued behaviour removals deferred during ticking.
	 */
	void ProcessPendingRemovals();
	/**
	 * @brief Apply queued behaviour swaps deferred during ticking.
	 */
	void ProcessPendingSwaps();
	/**
	 * @brief Advance and queue expiry for timed behaviours.
	 * @param DeltaTime Time step for lifetime decrement.
	 * @param Behaviour Behaviour being evaluated.
	 * @param RemovalQueue Queue where expired behaviours are appended.
	 */
	void HandleTimedExpiry(const float DeltaTime, UBehaviour& Behaviour,
	                       TArray<TObjectPtr<UBehaviour>>& RemovalQueue) const;
	/**
	 * @brief Invoke tick on behaviours that opt into ticking.
	 * @param DeltaTime Time step for tick execution.
	 * @param Behaviour Behaviour being evaluated.
	 */
	void HandleBehaviourTick(const float DeltaTime, UBehaviour& Behaviour) const;
	/**
	 * @brief Determine whether ticking should be enabled based on behaviours.
	 * @return true when ticking is required; false otherwise.
	 */
	bool ShouldComponentTick() const;
	/**
	 * @brief Enable or disable ticking depending on current behaviour needs.
	 */
	void UpdateComponentTickEnabled();
	/** @brief Ticks as fast as the most demanding active behaviour asks for, or at the default interval. */
	void UpdateComponentTickInterval();
	float GetDesiredTickIntervalSeconds() const;
	// The interval the component was set up with (2 s unless a Blueprint changed it); behaviours may only shorten it.
	float GetDefaultTickIntervalSeconds() const;
	/**
	 * @brief Queue a behaviour class for addition after ticking finishes.
	 * @param BehaviourClass Behaviour class to add.
	 * @param CustomLifetimeSeconds Optional custom lifetime duration.
	 */
	void QueueAddBehaviour(const TSubclassOf<UBehaviour>& BehaviourClass,
	                       const TOptional<float>& CustomLifetimeSeconds,
	                       const TFunction<void(UBehaviour&)>& ConfigureNewBehaviour = nullptr);
	/**
	 * @brief Queue a behaviour class for removal after ticking finishes.
	 * @param BehaviourClass Behaviour class to remove.
	 */
	void QueueRemoveBehaviour(const TSubclassOf<UBehaviour>& BehaviourClass);
	/**
	 * @brief Queue a behaviour swap after ticking finishes.
	 * @param BehaviourClassToReplace Existing behaviour class to remove.
	 * @param BehaviourClassToAdd New behaviour class to add.
	 */
	void QueueSwapBehaviour(const TSubclassOf<UBehaviour>& BehaviourClassToReplace,
	                        const TSubclassOf<UBehaviour>& BehaviourClassToAdd);
	/**
	 * @brief Handle interactions with existing behaviours based on stack rules.
	 * @param NewBehaviour Newly created behaviour being added.
	 * @return true if handled without direct addition; false otherwise.
	 */
	bool TryHandleExistingBehaviour(UBehaviour* NewBehaviour);
	/**
	 * @brief Add a behaviour instance with optional lifetime overrides.
	 * @param BehaviourClass Class used to create the behaviour instance.
	 * @param CustomLifetimeSeconds Optional custom lifetime duration.
	 */
	void AddBehaviourInternal(const TSubclassOf<UBehaviour>& BehaviourClass,
	                          const TOptional<float>& CustomLifetimeSeconds,
	                          const TFunction<void(UBehaviour&)>& ConfigureNewBehaviour = nullptr);
	/**
	 * @brief Initialize and register a new behaviour instance.
	 * @param NewBehaviour Behaviour to initialize.
	 */
	void AddInitialisedBehaviour(UBehaviour* NewBehaviour);
	/**
	 * @brief Verify whether another behaviour can be stacked.
	 * @param MatchingBehaviours Current behaviours considered identical.
	 * @param NewBehaviour Behaviour being added.
	 * @return true if stacking is permitted; false otherwise.
	 */
	bool CanStackBehaviour(const TArray<TObjectPtr<UBehaviour>>& MatchingBehaviours,
	                       const UBehaviour* NewBehaviour) const;
	/**
	 * @brief Find behaviours matching the provided instance semantics.
	 * @param NewBehaviour Behaviour used for comparison.
	 * @return Array of matching behaviours.
	 */
	TArray<TObjectPtr<UBehaviour>> FindMatchingBehaviours(const UBehaviour* NewBehaviour) const;
	/**
	 * @brief Remove and destroy a behaviour instance.
	 * @param BehaviourInstance Behaviour slated for removal.
	 */
	void RemoveBehaviourInstance(UBehaviour* BehaviourInstance);
	/**
	 * @brief Spawn a behaviour object with this component as outer.
	 * @param BehaviourClass Class used to create the behaviour instance.
	 * @return New behaviour instance or nullptr when creation failed.
	 */
	UBehaviour* CreateBehaviourInstance(const TSubclassOf<UBehaviour>& BehaviourClass);
	/**
	 * @brief Remove all behaviours during cleanup.
	 */
	void ClearAllBehaviours();

	void NotifyActionUIManagerOfBehaviourUpdate();
	void BeginPlay_InitMutations();
	void BeginPlay_AddStartingBehaviours();
	const URTSComponent* GetOwnerRTSComponent() const;
	bool TryGetMutationClassForRTSComponent(const URTSComponent& RTSComponent, EMutatorClass& OutMutatorClass) const;
	bool TryGetMutationClassForTankSubtype(const ETankSubtype TankSubtype, EMutatorClass& OutMutatorClass) const;
	void AddRandomMutationFromMutators(const TArray<TSubclassOf<UBehaviour>>& Mutators);
	bool GetIsValidActionUIManager() const;
	bool GetIsValidAnimatedTextWidgetPoolManager() const;
	bool GetIsValidAnimatedIconWidgetPoolManager() const;
	bool EnsureAnimatedTextWidgetPoolManager();
	bool EnsureAnimatedIconWidgetPoolManager();
	void HandleBehaviourAddedFeedback(UBehaviour& Behaviour);
	void HandleBehaviourAddedText(UBehaviour& Behaviour);
	void HandleBehaviourAddedIcon(UBehaviour& Behaviour);
	void HandleBehaviourRemovedFeedback(const UBehaviour& Behaviour);
	void HandleAnimatedFeedbackTick();
	/**
	 * @brief Registers only successful displays with actual repeats; neither/one-shot behaviours need no state.
	 * @param State Weak subject, selected payload and remaining count; INDEX_NONE means infinite repeats.
	 */
	void RegisterAnimatedFeedbackState(FBehaviourCompAnimatedFeedbackState&& State);
	/**
	 * @brief Copies only due displays before callbacks so removal or owner destruction cannot invalidate iteration.
	 * @param StateIndex Current repeat slot, checked again before access.
	 * @param NowSeconds Shared world game time for this scheduler pass.
	 */
	void AdvanceAnimatedFeedbackState(const int32 StateIndex, const double NowSeconds);
	bool ShowAnimatedFeedback(const FBehaviourCompAnimatedFeedbackState& State);
	bool ShowAnimatedTextForOwner(const FBehaviourTextSettings& TextSettings);
	bool ShowAnimatedIconForOwner(const FBehaviourIconSettings& IconSettings);

	UPROPERTY()
	TArray<TObjectPtr<UBehaviour>> M_Behaviours;

	UPROPERTY()
	TArray<FPendingBehaviourAdd> M_PendingAdds;

	UPROPERTY()
	TArray<TSubclassOf<UBehaviour>> M_PendingRemovals;

	UPROPERTY()
	TArray<TSubclassOf<UBehaviour>> M_PendingSwapRemove;

	UPROPERTY()
	TArray<TSubclassOf<UBehaviour>> M_PendingSwapAdd;

	UPROPERTY()
	TArray<TSubclassOf<UBehaviour>> M_PendingRefreshBehaviourClasses;

	bool bM_IsTickingBehaviours = false;

	// Client: stand-ins for the host's effects. They are never added, so they change nothing about the unit.
	UPROPERTY()
	TArray<TObjectPtr<UBehaviour>> M_NetShown;
	TArray<uint8> M_NetEffects;
	FTimerHandle M_NetEffectsTimer;
	/** @brief Host: tells the client about the effects, once for all changes of a short while. */
	void NetNoteEffects();
	void NetSendEffects();
	/** @return Whether every identity had its class. */
	bool NetCopy_BuildShown();
	void NetCopy_RetryShown();
	void NetCopy_ClearShown();

	UPROPERTY()
	TWeakObjectPtr<UActionUIManager> M_ActionUIManager;

	bool bM_HasActionUIManagerRegistration = false;

	UPROPERTY()
	TWeakObjectPtr<UAnimatedTextWidgetPoolManager> M_AnimatedTextWidgetPoolManager;

	UPROPERTY()
	TWeakObjectPtr<UAnimatedIconWidgetPoolManager> M_AnimatedIconWidgetPoolManager;

	// One compact scheduler for both display types. Never stores both payloads for a behaviour.
	TArray<FBehaviourCompAnimatedFeedbackState> M_BehaviourAnimatedFeedbackStates;
};
