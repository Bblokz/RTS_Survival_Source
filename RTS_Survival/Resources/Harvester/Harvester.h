// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"
#include "RTS_Survival/Resources/HarvesterCargoSlot/HarvesterCargoSlot.h"
#include "RTS_Survival/Resources/HarvesterPosition/HarvestLocation.h"
#include "RTS_Survival/Resources/ResourceComponent/ResourceComponent.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "Harvester.generated.h"


class UAnimatedTextWidgetPoolManager;
class UAsyncFindClosestResource;
class AAIController;
class IHarvesterInterface;
class UResourceDropOff;
struct FAIRequestID;
struct FPathFollowingResult;
enum EResourceValidation : uint8;
enum EHarvesterAIAction : uint8;
class ICommands;
class UGameResourceManager;
class UResourceComponent;
class UPlayerResourceManager;
class UAsyncFindClosestDropOff;
class AResourceUnloadStation;
class UW_HealthBar;
class UHealthComponent;
class ACPPResourceMaster;
enum class EUnloadEndReason : uint8;

/**
 * Harvester economy bonus (2026-11-24): the crane unload takes ~37 s, so harvesters carry and cut three times as much.
 * Applied in code on top of the Blueprint values (SetupHarvester cargo, tech capacity upgrades, the resource's
 * AmountPerHarvest), so every harvester gets it without data edits.
 * A harvester can opt its base cargo out with SetupHarvester's bUseExactCargoCapacity (Pz I).
 * 2026-12-09: cargo space doubled for every harvester (owner's eco change). The unload time does not change: each
 * station splits the cargo into a fixed number of chunks (TripsPerUnload / BarsPerUnload), so chunks get bigger.
 */
namespace HarvesterYield
{
	// Cargo capacity multiplier on SetupHarvester's MaxCargoPerResource and on capacity upgrades (x3, doubled 2026-12-09).
	constexpr int32 CargoCapacityMultiplier = 6;
	// Base cargo multiplier for harvesters that pass bUseExactCargoCapacity (Pz I): the 2026-12-09 doubling only.
	constexpr int32 ExactCargoCapacityMultiplier = 2;
	// Multiplier on the resource's AmountPerHarvest for every harvest operation (saw cut) (x3, doubled 2026-12-09 with
	// the cargo so a full load still takes the same number of cuts).
	constexpr int32 HarvestYieldMultiplier = 6;
}

/**
 * @brief What a harvester leaves on the ground when it dumps cargo it cannot deliver: a small resource of the cargo's
 * type holding exactly the dumped amount, which any harvester can mine later like a map field.
 */
USTRUCT(BlueprintType)
struct FHarvesterCargoPackSettings
{
	GENERATED_BODY()

	// A resource Blueprint of the cargo's type; use one without radixite growth, or the pack would grow more.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	TSoftClassPtr<ACPPResourceMaster> PackClass;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, meta = (ClampMin = "0.05"))
	float PackScale = 0.5f;
};

/** A harvest order that arrived while the harvester stood in a bay queue (OnHarvestOrderInterruptsCommand). */
struct FHarvesterQueueDumpOrder
{
	// The station whose queue it left; the reset clears the queue state before the order runs.
	TWeakObjectPtr<AResourceUnloadStation> Station;
	// Only the command started in this frame may use it: an order that was refused or held leaves nothing behind.
	uint64 Frame = MAX_uint64;
};

/**
 * A harvester's place in an unload station's queue (WaitForUnloadBay) and its failed tries to dock this trip.
 * A crane drop-off never takes cargo the instant way, so a harvester waits here until a bay is free.
 */
struct FHarvesterUnloadQueueState
{
	TWeakObjectPtr<AResourceUnloadStation> Station;
	int32 Slot = INDEX_NONE;
	// Asks the station for a bay every UnloadQueuePollSeconds while waiting.
	FTimerHandle PollTimer;
	// Docking attempts at the target drop-off that failed this trip (no path to the bay, slide too far). After
	// MaxUnloadRouteFailures the drop-off is blacklisted for a while and another one is searched.
	int32 RouteFailures = 0;
	// Times this trip the harvester left a busy station for a quicker free bay elsewhere (capped: no ping-pong).
	int32 Diverts = 0;
	// World time of the next look for a quicker free bay while queued (the poll runs more often than that).
	double NextDivertCheckSeconds = 0.0;
};

/** Unload progress shown in the owner's health bar (UW_HealthBar::ActionProgressBar) while a crane unloads it. */
struct FHarvesterUnloadProgressState
{
	FTimerHandle RefreshTimer;
	TWeakObjectPtr<UW_HealthBar> HealthWidget;
	// The owner's health component, kept visible (SetHealthBarForcedVisible) while the unload runs.
	TWeakObjectPtr<UHealthComponent> ForcedHealthComponent;
	int32 InitialCargo = 0;
	double StartSeconds = 0.0;
	float ExpectedSeconds = 0.f;
	// Never goes down while one unload runs.
	float Fill = 0.f;
	bool bIsActive = false;
	bool bIsShown = false;
	bool bHasReportedMissingBar = false;
};


/**
 * @brief Component used by harvester units to run harvesting commands and manage their resource cargo.
 * Works for every player: drop-offs are searched among those of the owner's player (URTSComponent). AI harvesters
 * run without orders through StartAutonomousHarvest.
 * @note SetupHarvester: call in Blueprint to configure supported resources, cargo capacity, and the owner's mesh.
 */
UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent), Blueprintable, BlueprintType)
class UHarvester : public UActorComponent
{
	GENERATED_BODY()

	friend struct FRTSNetStock;
	// Sets up the gathering of a tank that mines with bucket wheels (the KV-5 Quarryman).
	friend class UMiningWheelsComponent;

public:
	DECLARE_MULTICAST_DELEGATE_OneParam(FOnHarvestAnimation, bool /*bIsPlaying*/);
	// Fires beside the owner's Blueprint events, for components that show the work themselves.
	FOnHarvestAnimation OnHarvestAnimation;

	// A tank that fights and can also mine: no idle auto-harvest, and not a worker for the AI.
	void SetIsCombatUnit(const bool bIsCombatUnit) { bM_IsCombatUnit = bIsCombatUnit; }
	bool GetIsCombatUnit() const { return bM_IsCombatUnit; }

	/** @return True when the actor carries a harvester that only gathers, so not a fighting tank that can mine. */
	static bool GetIsWorker(const AActor* Actor);

	/** @return How full the cargo space of this resource is, 0 to 100. */
	int32 GetPercentageCapacityFilled(ERTSResourceType ResourceType) const;

	bool NetCopy_ReadHarvesting() const;
	void NetCopy_ApplyHarvesting(bool bWorking);
	/** @brief Guest only: the host starts the montage again for every cut, but only tells when the work starts and ends. */
	void NetCopy_RepeatHarvesting();
	/** @return How full the unload bar is, or a negative number while the harvester does not unload. */
	float NetCopy_GetUnloadFill() const { return M_UnloadProgress.bIsActive ? M_UnloadProgress.Fill : -1.f; }
	/** @brief Client: shows the host's unload bar; a negative fill takes it away. */
	void NetCopy_ShowUnloadFill(float Fill);
	// Sets default values for this component's properties
	UHarvester();


	/** @return the resource types this harvester can harvest. */
	TArray<ERTSResourceType> GetAllowedResourceTypes();

	inline bool GetIsAbleToHarvest() const { return bM_IsAbleToHarvest; }

	TWeakObjectPtr<UResourceComponent> GetTargetResource() const;

	UFUNCTION(BlueprintCallable, NotBlueprintable)
	inline ERTSResourceType GetTargetResourceType() const { return M_TargetResourceType; }

	/**
	 * @return The amount of the specific resource type that was last harvested by this harvester that is
	 * now in the capacity and can be dropped off.
	 * @note This function is used when searcing for a drop off as we need to know how much the harvester needs to
	 * drop off.
	 */
	int32 GetDropOffAmount();

	/**
	 * Setup the internal target used for the resource.
	 * @param NewTargetResource The resource to harvest.
	 * @return false if the resource is invalid or the harvester cannot harvest this type.
	 */
	bool SetTargetResource(TWeakObjectPtr<UResourceComponent> NewTargetResource);


	inline TObjectPtr<UGameResourceManager> GetGameResourceManager() const { return M_GameResourceManager; }

	void ExecuteHarvestResourceCommand(UResourceComponent* NewTargetResource);
	/**
	 * @brief Brings the cargo to a drop-off.
	 * @param PlayerChosenDropOffActor The building the player clicked: the harvester unloads there and waits in its bay
	 * queue however long, as long as it takes the cargo and has storage for it. Null: the closest drop-off.
	 */
	void ExecuteReturnCargoCommand(AActor* PlayerChosenDropOffActor = nullptr);

	/** @return The drop-off of this actor: a building's own component, or the drop-off an unload station fills. */
	static UResourceDropOff* GetDropOffOfActor(const AActor* Actor);

	/**
	 * @brief Distinguishes a full destination from an unrelated click before replacing the current order.
	 * @param DropOff The destination to check.
	 * @param bOutBlockedByCapacity True only when compatible cargo exists but none fits.
	 * @return The cargo this harvester would unload at DropOff when ordered there: the fullest type on board that the
	 * drop-off (active, same owner) takes and has storage for. Resource_None when it would take nothing.
	 */
	ERTSResourceType GetCargoTypeDeliverableTo(const UResourceDropOff& DropOff,
	                                            bool* bOutBlockedByCapacity = nullptr) const;

	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void OnHarvestAnimationFinished();

	// Called by owner to stop any harvesting logic.
	// Determines what needs to be done based on the current state of the harvester set by the last taken action.
	void TerminateHarvestCommand();

	/** @return The max capacity of the harvester for the targeted resource, if no resource target is set we return the first
	 * non zero field in the HarvesterCargoSpace
	 * @param OutCurrentAmount The amount of the resource currently in the cargo.
	 * @param OutResource
	 */
	int32 GetMaxCapacityForTargetResource(int32& OutCurrentAmount, ERTSResourceType& OutResource) const;

	/**
	 * @brief Increases one configured cargo slot after a researched tech is applied.
	 * @param ExtraCapacity How much capacity to add.
	 * @param ResourceType Which existing harvester resource slot receives the increase.
	 */
	void UpgradeCapacityForResource(int32 ExtraCapacity, ERTSResourceType ResourceType);

	// Kept for tech setup code that still uses the historical misspelling.
	void UpgradeCapcityForResource(int32 ExtraCapacity, ERTSResourceType ResourceType);

	void UpgradeHarvestingAnimationPlayRate(float NewHarvestingAnimationPlayRate);
	
	float GetHarvestAnimationPlayRate() const;

	/** @return Where the harvester carries its cargo (its hopper): the "Crystals" socket of its meshes. */
	FVector GetCargoWorldLocation() const;

	/**
	 * @brief Puts a pack with exactly this much cargo on the ground, as when a harvester dumps it.
	 * @param World Where.
	 * @param ResourceType The cargo's type.
	 * @param Amount What the pack holds.
	 * @param Location Near the ground; the pack is moved onto it.
	 * @return The pack, or null when the type has no pack class or the spawn failed.
	 */
	static ACPPResourceMaster* SpawnPack(UWorld& World, ERTSResourceType ResourceType, int32 Amount,
	                                     const FVector& Location);

	/** @return The mesh with the cargo socket (the hull), or null when no mesh has one. */
	const UMeshComponent* GetCargoMeshComponent() const;

	/** @return How much of the resource being unloaded is still on board. */
	int32 GetCraneCargoAmount() const;

	/** @return The resource being unloaded on board as a share of its cargo capacity, in [0, 1] (0 without capacity). */
	float GetCraneCargoFillFraction() const;

	/**
	 * @brief An unload-station crane dropped one load of this harvester's cargo into a bin: credit it now.
	 * @param ChunkAmount The load's amount (capped at what is on board).
	 * @param TextLocation Where the "+ amount" pop-up appears.
	 * @param bOutStorageFull True when the bin could not take the whole load.
	 * @return The amount credited.
	 */
	int32 Crane_DeliverChunk(int32 ChunkAmount, const FVector& TextLocation, bool& bOutStorageFull);

	/** @brief The unload station ended this harvester's unload; it continues harvesting or finds another drop-off. */
	void Crane_OnUnloadEnded(EUnloadEndReason Reason);

	/**
	 * @return True while the harvester waits in this station's queue for a free bay (WaitForUnloadBay). The station
	 * purges queue entries that stop reporting this, so a harvester that leaves the queue any other way never blocks it.
	 */
	bool GetIsQueuedAtUnloadStation(const AResourceUnloadStation& Station) const;

	/**
	 * @return True while the harvester drives to this station for a bay and has not queued yet. The station counts it
	 * in its wait estimates (RegisterInboundHarvester) only while this holds.
	 */
	bool GetIsDrivingInToUnloadStation(const AResourceUnloadStation& Station) const;

	/**
	 * @brief A Return Cargo order that would interrupt the running command. A harvester already queued for a bay is
	 * returning its cargo: it first looks for a free bay at another drop-off that is quicker than waiting (and drives
	 * there); otherwise it keeps its place in the queue and shows "Waiting for Drop-Off". Any other harvester runs the
	 * order; if it was the player's, a "Waiting for Drop-Off: Storage Full" reply skips the spam guard.
	 * @param PlayerChosenDropOffActor The building the order names, if any: queued at another drop-off, the order runs.
	 * @return True when the order was absorbed this way and must not reset the harvester.
	 */
	bool TryAbsorbReturnCargoOrderWhileQueued(const AActor* PlayerChosenDropOffActor = nullptr);

	/**
	 * @brief A harvest order is about to interrupt the running command. Notes whether the harvester waits in a bay
	 * queue now: if the order is for another resource type, the cargo on board is dumped there and the harvester goes
	 * straight to the new resource (ExecuteHarvestResourceCommand) instead of queueing again.
	 */
	void OnHarvestOrderInterruptsCommand();

	/** @return True while the harvester stands in an unload station's queue for a free bay (not while driving in). */
	bool GetIsWaitingInUnloadQueue() const;
	/** @return The waiting station or the station being approached. OutBayIndex is set only for a live claim. */
	const AResourceUnloadStation* GetUnloadPreviewStation(int32& OutBayIndex) const;

	const AResourceUnloadStation* GetWaitingUnloadStation() const
	{
		return GetIsWaitingInUnloadQueue() ? M_UnloadQueue.Station.Get() : nullptr;
	}

	/** @return Whether the unload progress bar shows now; OutFill is its fill (0..1). */
	bool MapTest_GetUnloadProgress(float& OutFill) const;

	/** @brief Test hook: fill one cargo slot without harvesting. */
	void MapTest_SetCargo(ERTSResourceType ResourceType, int32 Amount);
	/** @return What is on board of the type; 0 when the harvester has no slot for it. */
	int32 MapTest_GetCargo(const ERTSResourceType ResourceType) const
	{
		const FHarvesterCargoSlot* Slot = M_CargoSpace.Find(ResourceType);
		return Slot ? Slot->CurrentAmount : 0;
	}
	EHarvesterAIAction MapTest_GetHarvestStatus() const { return M_HarvestStatus; }
	float MapTest_GetHarvesterRadius() const { return M_HarvesterRadius; }
	/** @return How often this harvester unloaded the instant way (drop-offs without a crane for the cargo). */
	int32 MapTest_GetInstantDropOffCount() const { return M_InstantDropOffCount; }
	/** @return The waiting slot while queued for a bay; INDEX_NONE otherwise (also while still driving in). */
	int32 MapTest_GetUnloadQueueSlot() const { return M_UnloadQueue.Slot; }
	/** @return Where a pack dumped from Station's queue would go now (GetCargoPackLocation). */
	FVector MapTest_GetQueueDumpPackLocation(const AResourceUnloadStation& Station) const
	{
		return GetCargoPackLocation(&Station);
	}
	UResourceDropOff* MapTest_GetTargetDropOff() const { return M_TargetDropOff.Get(); }
	/** @return The last pack this harvester left with dumped cargo (TryDumpCargoForPendingResourceSwitch), or null. */
	ACPPResourceMaster* MapTest_GetLastCargoPack() const { return M_LastCargoPack.Get(); }
	/** @return How often the watchdog had to end a harvest animation (0 when montages end on their own). */
	int32 MapTest_GetWatchdogFinishCount() const { return M_HarvestWatchdogFinishCount; }

	/**
	 * @brief Keeps this harvester working with no player order (AI harvesters): finds the nearest non-empty field of
	 * the type, runs the normal harvest command on it, moves on to the next nearest field when one runs dry, and
	 * while there is no field (or no drop-off for its cargo) tries again every AutonomousHarvestRetrySeconds.
	 * Safe to call before BeginPlay. A later player order ends it only for that order: once idle it resumes.
	 * @param ResourceType The resource to harvest; must be one of the harvester's cargo slots.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="Harvester")
	void StartAutonomousHarvest(ERTSResourceType ResourceType);

	/** @brief Stops the autonomous loop; the running harvest command (if any) goes on until it ends. */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="Harvester")
	void StopAutonomousHarvest();

	bool GetCanHarvestResource(ERTSResourceType ResourceType) const { return M_CargoSpace.Contains(ResourceType); }
	ERTSResourceType GetAutonomousResourceType() const { return M_AutonomousResourceType; }

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="Harvester")
	bool GetIsHarvestingAutonomously() const { return M_AutonomousResourceType != ERTSResourceType::Resource_None; }

	/** @return The owning player of the harvester unit (its RTS component); 1 when it has none. */
	uint8 GetOwningPlayer() const;

protected:
	// Called when the game starts
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override; 
	/**
	 * 
	 * @param NewAllowedResources What resource types this harvester can harvest.
	 * @param MaxCargoPerResource The maximum amount of each resource type that can be stored in the cargo.
	 * @param AcceptanceRadiusResource For movement; the acceptance radius to reach the location. (TODO) 
	 * @param OwnerMeshComponent The mesh component of the owner of this component.
	 * @param HarvesterRadius The radius from the harvester location to the end of the tools; Used to determine the right
	 * harvesting position.
	 * @param bUseExactCargoCapacity True to use MaxCargoPerResource times HarvesterYield::ExactCargoCapacityMultiplier
	 * instead of HarvesterYield::CargoCapacityMultiplier. Capacity upgrades are still multiplied.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void SetupHarvester(
		TArray<ERTSResourceType> NewAllowedResources,
		TMap<ERTSResourceType, int32> MaxCargoPerResource,
		const float AcceptanceRadiusResource,
		UMeshComponent* OwnerMeshComponent,
		const float HarvesterRadius = 100,
		const bool bUseExactCargoCapacity = false
	);

	UPROPERTY(BlueprintReadOnly, VisibleDefaultsOnly)
	TWeakObjectPtr<UResourceComponent> TargetResource;
	
	UPROPERTY(BlueprintReadOnly, VisibleDefaultsOnly)
	float HarvestingAnimationPlayRate = 1.f;

	// Per cargo type: the pack left behind when the player orders another resource and no drop-off takes this cargo.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Harvester|Cargo Pack")
	TMap<ERTSResourceType, FHarvesterCargoPackSettings> CargoPackSettings;


private:
	// Set in the Blueprint as well, because the AI may judge the unit before the mining component sets it.
	UPROPERTY(EditDefaultsOnly, Category="Harvester")
	bool bM_IsCombatUnit = false;

	enum class EDropOffMoveDestination : uint8
	{
		DropOffPoint,
		BackupLocation
	};

	void HarvestAIExecuteAction(EHarvesterAIAction Action);

	// Calls DoneExecutingCommand(EAbilityID::IdHarvestResource) on the owner to finish the harvest command.
	void FinishHarvestCommand();

	void FinishReturnCargoCommand() const;

	/**
	 * @brief to check if we can harvest the currently targeted resource.
	 * @return Resource validation status that indicates whether we can harvest the resource.
	 */
	EResourceValidation GetCanHarvestResource();

	EHarvesterAIAction M_HarvestStatus;

	/**
	 * @brief Translates the resource validation provided into the action to take for the harvester AI.
	 * @param ResourceValidation The validation status of the resource.
	 * @return Will move to drop off if invalid resource but has some resources in cargo. Will only terminate
	 * if the resource is invalid and there is no cargo.
	 */
	EHarvesterAIAction ResourceValidationIntoAction(EResourceValidation ResourceValidation);

	/** @return Resource that is most full in cargo space, resource none if all empty. */
	ERTSResourceType GetResourceTypeOfMostFullCargo();

	/**
	 * @brief Initiates movement towards the target resource.
	 */
	void HarvestAIAction_MoveToTargetResource();

	//
	void OnUnableToMoveToResource(const ECannotMoveToResource Reason);

	// Plays the animation for the harvester.
	void HarvestAIAction_PlayHarvesterAnimation();

	/**
	 * @brief Callback function for when the move to the target resource is finished.
	 * @param RequestID The ID of the move request.
	 * @param Result The result of the path following.
	 */
	void OnMoveToTargetResourceFinished(FAIRequestID RequestID, const FPathFollowingResult& Result);

	/**
	 * @brief Asynchronously starts the request to get the closest resource to harvest.
	 */
	void HarvestAIAction_AsyncGetResource();

	/**
	* @brief Callback function to handle the result of the asynchronous request to get the closest resource.
	* @param Resources The closest resource found.
	*/
	void AsyncOnReceiveResource(TArray<TWeakObjectPtr<UResourceComponent>> Resources);

	/**
	 * @brief Asynchronously starts the request to get the closest resource drop-off.
	 */
	void HarvestAIAction_AsyncGetDropOff();

	/**
	 * @brief Callback function to handle the result of the asynchronous request to get the closest drop-off.
	 * @param DropOffs The closest drop-offs found.
	 */
	void AsyncOnReceivedDropOffs(const TArray<TWeakObjectPtr<UResourceDropOff>>& DropOffs);

	/**
	 * @brief Initiates movement towards the closest resource drop-off.
	 */
	void HarvestAIAction_MoveToDropOff();

	/**
	 * @brief Centralizes drop-off move requests so a failed primary destination can safely switch to its backup.
	 * @param TargetLocation The location supplied to the AI move request.
	 * @param MoveDestination Whether this request targets the normal drop-off point or its backup.
	 * @return Whether movement started or the harvester was already within the acceptance radius.
	 */
	bool TryRequestMoveToDropOffLocation(
		const FVector& TargetLocation,
		EDropOffMoveDestination MoveDestination);

	// Requests the projected backup once, then preserves the existing unstuck behavior if that also fails.
	void HandleDropOffNavigationFailure();

	// Retries the destination that failed before recovery so a backup is not replaced by the original drop-off point.
	void RetryDropOffNavigationAfterRecovery();

	/**
	 * @brief Callback function for when the move to the drop-off is finished.
	 * @param RequestID The ID of the move request.
	 * @param Result The result of the path following.
	 */
	void OnMoveToDropOffFinished(FAIRequestID RequestID, const FPathFollowingResult& Result);

	/** @return Whether the harvester location is within acceptance radius of GoalLocation. */
	bool GetIsHarvesterCloseEnoughToGoal(const FVector& GoalLocation) const;

	/** @return Whether the current drop-off destination is within its destination-specific acceptance radius. */
	bool GetIsHarvesterCloseEnoughToCurrentDropOffGoal() const;
	/** @return Whether the target drop-off sends bay-less harvesters to its unload station's overflow point. */
	bool GetIsTargetDropOffUsingOverflowPoint() const;

	/** @return The projected backup point when active; otherwise the current normal drop-off point. */
	FVector GetCurrentDropOffReferenceLocation() const;


	// Harvests the target resource.
	void HarvestAIAction_HarvestTargetResource();

	void HarvestAIAction_DropOffResources();

	void OnDroppedOffAllTargetResources();

	/**
	 * @brief The player ordered another resource but no drop-off takes the cargo on board (storage full): the cargo is
	 * left on the ground as a harvestable pack so the harvester starts on the new order at once.
	 * @return Whether the cargo was dumped and the harvester moved on to the pending resource.
	 */
	bool TryDumpCargoForPendingResourceSwitch(const AResourceUnloadStation* QueueStation = nullptr);

	/**
	 * @brief Spawns the pack for the dumped cargo beside the harvester.
	 * @param ResourceType The cargo's type.
	 * @param Amount Exactly what the pack holds.
	 * @return The pack, or null when the type has no pack class or the spawn failed.
	 */
	ACPPResourceMaster* SpawnCargoPack(const ERTSResourceType ResourceType, const int32 Amount,
	                                   const AResourceUnloadStation* QueueStation);

	/** @brief Editor builds: finishes compiling the pack's meshes so the rescale cannot finish them mid nav update. */
	static void FinishPackMeshCompilation(const AActor& Pack);

	/**
	 * @return A free spot on the ground beside the harvester: away from the drop-off it last went to, or, dumped from
	 * QueueStation's queue, across that station's waiting line and clear of its waiting slots and bay approaches.
	 */
	FVector GetCargoPackLocation(const AResourceUnloadStation* QueueStation) const;

	/**
	 * @brief Pack directions for a dump from Station's queue (across its waiting line, the side away from the station
	 * first) and the spots the pack must keep clear of (waiting slots, bay approaches).
	 */
	void GetQueueDumpPackCandidates(const AResourceUnloadStation& Station, const FVector& HarvesterLocation,
	                                TArray<FVector>& OutDirections, TArray<FVector>& OutKeepClear) const;

	void ShowCargoDumpedText(const FVector& PackLocation, const ERTSResourceType ResourceType, const int32 Amount) const;

	/** @brief Fills CargoPackSettings with the default radixite crystal and metal barrels (constructor). */
	void InitDefaultCargoPackSettings();

	// Where the last drop-off attempt went; the pack is placed away from it so it does not block the unload bays.
	FVector M_LastDropOffLocation = FVector::ZeroVector;

	UPROPERTY()
	TWeakObjectPtr<ACPPResourceMaster> M_LastCargoPack;

	bool GetIsValidOwnerHarvesterInterface() const;


	void UnstuckHarvesterTowardsLocation(
		const FVector& HarvesterLocation,
		const FVector& GoalLocation,
		const EHarvesterAIAction ActionOnUnstuck);

	void OnFinishedUnStuck(FAIRequestID RequestID, const FPathFollowingResult& Result);

	/**
	 * @brief Attempts to teleport the harvester in the direction of the provided GoalLocation.
	 *
	 * We take a 200 unit vector in the diretion of the goal from the harvester and teleport to the projected location
	 * of that direction. If the projection fails we attempt to teleport 200 units in the direction directly.
	 * If both options fail, execute FinishHarvestCommand.
	 * @param HarvesterLocation Where the harvester is.
	 * @param GoalLocation Where the harvester tries to move.
	 * @param ActionOnTeleportSuccessful Whether we are moving towards the resource or the drop off.
	 * @note With the new implementation we track what we teleport **towards** (resource vs drop-off),
	 *       allow at most **one** teleport per current goal, and blacklist that goal if a second teleport
	 *       would be required.
	 */
	void TeleportHarvesterTowardsLocation(
		const FVector& HarvesterLocation,
		const FVector& GoalLocation,
		const EHarvesterAIAction ActionOnTeleportSuccessful);

	/** @return Whether we successfully teleported the harvester to the location. */
	bool TryTeleportHarvesterToLocation(const FVector& TeleportLocation);


	TArray<ERTSResourceType> M_AllowedResources;

	UPROPERTY(Transient)
	TObjectPtr<UPlayerResourceManager> M_PlayerResourceManager;

	/** @return Whether the AI controller can safely be used. */
	bool GetIsValidAIController();

	// AI controller of the owner of this component.
	UPROPERTY()
	AAIController* M_AIController;

	// Whether the owner of this component can currently harvest.
	bool bM_IsAbleToHarvest;

	ERTSResourceType M_TargetResourceType;
	// Set when we click a resource to harvest but first need to drop off cargo of a different resource type.
	ERTSResourceType M_TargetResourceTypeAfterDropOff = ERTSResourceType::Resource_None;


	UPROPERTY()
	UMeshComponent* M_OwnerMeshComponent;


	/** @return Whether the resource is valid and if it contains resources. */
	bool GetIsTargetResourceHarvestable() const;
	/** @return Whether the target drop off is valid, active, and if it has non-zero capacity left for the target resource. */
	bool GetHasTargetDropOffCapacity() const;

	// Maps each supported resource type to a cargoslot which has a current amount, max capacity and the resource type.
	TMap<ERTSResourceType, FHarvesterCargoSlot> M_CargoSpace;

	UPROPERTY()
	TObjectPtr<UGameResourceManager> M_GameResourceManager;

	float M_ResourceAcceptanceRadius;
	float M_HarvesterRadius;

	FVector GetHarvesterLocation() const;

	// How long it takes to harvest.
	float M_HarvestingTime;

	UPROPERTY()
	TWeakObjectPtr<UResourceDropOff> M_TargetDropOff;

	// The drop-off the player clicked for this trip: every drop-off search returns it while it is usable
	// (TryUsePlayerChosenDropOff), so the harvester waits for its bays instead of going to a closer one.
	UPROPERTY()
	TWeakObjectPtr<UResourceDropOff> M_PlayerChosenDropOff;

	/** @return True when the player-chosen drop-off can take the cargo and the harvester now heads there. */
	bool TryUsePlayerChosenDropOff();

	/**
	 * @brief Return cargo replacing a running harvest step (driving to a field): that move's finish callback stays bound
	 * otherwise, and when the drop-off move aborts it, it sends the harvester back to the field.
	 */
	void StopRunningHarvestLogicForReturnCargo();

	FVector M_CurrentDropOffMoveGoal;
	EDropOffMoveDestination M_DropOffMoveDestination;

	TWeakInterfacePtr<ICommands> M_CommandOwner;
	TWeakInterfacePtr<IHarvesterInterface> M_IOwnerHarvesterInterface;


	// Returns whether the harvester has no more cargo space left for the provided resource type.
	bool GetIsCargoFull(const ERTSResourceType ResourceType) const;

	/**
	 * @brief Adds the resources to the cargo space of the harvester.
	 * @param Amount How much of the resource was harvested.
	 * @param ResourceType The type of resource harvested.
	 * @return Whether the cargo is full after adding, also true if the resource type is not in the cargo space.
	 */
	bool AddHarvestedResourcesToCargo(int32 Amount, ERTSResourceType ResourceType);

	/** @return Cargo space max - cargo space current amount for target resource */
	int32 SpaceLeftForTargetResource();

	void RotateTowardsTargetLocation(const FVector& TargetLocation);

	// Sets both the target resource as well as the target resource type to zero.
	void ResetHarvesterTargets();

	/**
	 * @brief Cargo of another type than the new resource goes to a drop-off first, or is dumped beside the harvester
	 * when DumpAtQueueOf is set (the order came while it waited in that station's bay queue).
	 * @return True when the harvester now deals with that cargo (drop-off trip, or dumped and on to the resource).
	 */
	bool CheckHasOtherCargo(TWeakObjectPtr<UResourceComponent> NewTargetResource,
	                        const AResourceUnloadStation* DumpAtQueueOf);

	// This is set after we obtained the target location for harvesting; we keep track of this to
	// deregister this point from the resource once this harvester is done harvesting and another harvester can take that
	// stop instead.
	FHarvestLocation M_OccupiedHarvestingLocation;


	const TArray<FVector> DebugOffsets = {
		FVector(0, 0, 0), FVector(0, 0, 75), FVector(0, 0, 150), FVector(0, 0, 225),
		FVector(0, 0, 300), FVector(0, 0, 375)
	}; // FVector(0,0,450), FVector(0,0,525), FVector(0,0,600), FVector(0,0,675};
	mutable int32 DebugOffsetIndex = 0;
	mutable int32 AmountDebugs = 0;

	inline void HarvestDebug(FString Message, FColor Color) const
	{
		if constexpr (DeveloperSettings::Debugging::GHarvestResources_Compile_DebugSymbols)
		{
			Message = FString::FromInt(AmountDebugs) + " " + Message;
			DrawDebugString(GetWorld(), GetHarvesterLocation() + FVector(0, 0, 400) + DebugOffsets[DebugOffsetIndex],
			                Message, nullptr, Color, 15.f,
			                false);
			DebugOffsetIndex = (DebugOffsetIndex + 1) % DebugOffsets.Num();
			++AmountDebugs;
		}
	}

	// Reset the occupied harvesting location on the resource that owns the reservation.
	void ResetHarvesterLocation();

	UPROPERTY()
	TWeakObjectPtr<UResourceComponent> M_OccupiedResource;

	void OnCargoNotFullAfterHarvesting();

	void SetupPlayerResourceManagerReference(const UWorld* World);
	void SetupGameResourceManagerReference(const UWorld* World);

	TArray<TWeakObjectPtr<UResourceComponent>> M_NotReachableResources;

	void OnHarvestedAddReturnCargoAbility() const;
	void OnCargoEmptyRemoveReturnCargoAbility()const;

	// Used to check very so many seconds to see if the harvester can return cargo or harvest resources
	// after it became idle.
	FTimerHandle M_CheckHarvesterIdleTimer;

	// Will try to find resources of the previously targeted resource type if possible or execute return cargo
	// if the harvester does have cargo.
	void CheckHarvesterIdle();

	/* ---- Autonomous harvest (AI harvesters, StartAutonomousHarvest) ---- */

	// The resource the autonomous loop keeps harvesting; Resource_None when the loop is off. Kept apart from
	// M_TargetResourceType, which the harvest state machine resets and overwrites (return cargo, drop-off order).
	ERTSResourceType M_AutonomousResourceType = ERTSResourceType::Resource_None;

	// Set by StartAutonomousHarvest: the next attempt starts harvesting even when the unit runs another command.
	bool bM_AutonomousStartPending = false;

	FTimerHandle M_AutonomousHarvestTimer;

	/* ---- Harvest animation watchdog ---- */
	// The owner's Blueprint reports the end of the harvest montage (OnHarvestAnimationFinished). If that never comes
	// (montage interrupted, mesh not ticking), the harvester would stand at the field forever: finish it from here.
	FTimerHandle M_HarvestAnimationWatchdog;
	// The watchdog only runs where the harvester is simulated. A guest's copy remembers what the host told it.
	bool bM_NetHarvesting = false;
	bool bM_HasLoggedHarvestWatchdog = false;
	int32 M_HarvestWatchdogFinishCount = 0;
	void StartHarvestAnimationWatchdog();
	void StopHarvestAnimationWatchdog();
	void OnHarvestAnimationWatchdog();

	// Far from the camera the owner's URTSOptimizer stops its skeletal meshes, so the harvest montage would never end.
	// While the montage plays the optimizer keeps montages ticking.
	void SetOwnerKeepsMontagesTicking(const bool bKeepTicking) const;

	/** @brief Every retry interval: an idle autonomous harvester returns its cargo or looks for the nearest field. */
	void TickAutonomousHarvest();
	void AutonomousHarvest_AsyncFindResource();
	void AsyncOnReceiveResourceForAutonomous(const TArray<TWeakObjectPtr<UResourceComponent>>& Resources);
	bool GetIsValidCommandOwner();

	/** @return Whether this harvester belongs to the human (player 1); only then it shows the human's feedback. */
	bool GetIsOwnedByHumanPlayer() const;
	bool GetIsHarvesterIdle() const;
	void IdleHarvester_AsyncFindTargetResource();
	// If a valid resource was found and the harvester is still idle then we issue a command through the
	// ICommands interface to start harvesting resources again starting with the found resource.
	void AsyncOnReceiveResourceForIdle(
		TArray<TWeakObjectPtr<UResourceComponent>> Resources) const;

	// ---------- NEW: Teleport guards + blacklists ----------
	/** @brief Resource goals we already teleported towards once (per 30s window). */
	TSet<TWeakObjectPtr<UResourceComponent>> M_TeleportedOnce_Resource;
	/** @brief DropOff goals we already teleported towards once (per 30s window). */
	TSet<TWeakObjectPtr<UResourceDropOff>>   M_TeleportedOnce_DropOff;

	/** @brief Resources we must not pick again until blacklists are cleared. */
	TSet<TWeakObjectPtr<UResourceComponent>> M_ResourceBlacklist;
	/** @brief DropOffs we must not pick again until blacklists are cleared. */
	TSet<TWeakObjectPtr<UResourceDropOff>>   M_DropOffBlacklist;

	FTimerHandle M_BlacklistClearTimer;

	/**
	 * @brief Clear both blacklists and the "teleported once" sets.
	 * Runs every 30s.
	 */
	void ClearHarvestBlacklists();

	/** @return Whether ignored drop-offs were cleared so the harvester can immediately retry. */
	bool TryClearIgnoredDropOffsForImmediateRetry();

	/**
	 * @brief Consume the teleport allowance for the current goal, or blacklist if we already teleported once.
	 * @param ActionGroup The context (resource vs drop-off).
	 * @return true  -> teleport is allowed now (first and only time for this goal in the current window).
	 *         false -> goal was blacklisted (do not teleport; pick a new goal).
	 */
	bool ConsumeTeleportAllowanceOrBlacklist(const EHarvesterAIAction ActionGroup);

	void OnNoDropOffsFound_DisplayMessage();

	/**
	 * @brief Green "Waiting for Drop-Off" over the harvester (human player only): it has a drop-off for its cargo and
	 * waits for a free bay there, or for room in a full storage (bStorageFull).
	 * @param bForce Skip the spam guard: the player just ordered Return Cargo and must see why nothing changes.
	 */
	void ShowWaitingForDropOffText(bool bStorageFull, bool bForce);

	/** @return True when an active drop-off of this harvester's player takes the cargo type but has no room left. */
	bool GetHasFullDropOffForCargo(ERTSResourceType ResourceType) const;

	float M_LastWaitingForDropOffMessageTime = -1000.f;

	// Set by OnHarvestOrderInterruptsCommand while the harvester waits in a bay queue; the next harvest command uses it.
	FHarvesterQueueDumpOrder M_QueueDumpOrder;

	// The last Return Cargo order came from the player (not the harvester's own idle check): its storage-full reply
	// skips the spam guard. Consumed by the drop-off search it started.
	bool bM_PlayerOrderedReturnCargo = false;
	// True while the harvester orders Return Cargo itself (idle check, autonomous loop).
	bool bM_IssuingOwnReturnCargo = false;

	// keeps track of when the last message was so we do not spam.
	float M_LastNoDropOffMessageTime = 0.f;


	bool GetIsValidAnimatedTextWidgetPoolManager() const;
	void BeginPlay_SetupAnimatedTextWidgetPoolManager();
	UPROPERTY()
	TWeakObjectPtr<UAnimatedTextWidgetPoolManager> M_AnimatedTextWidgetPoolManager;

	/* ---- Crane unload at an unload station (the HQ's loop crane) ---- */

	// The station whose bay this harvester holds while it lines up, reverses in and is unloaded.
	UPROPERTY()
	TWeakObjectPtr<AResourceUnloadStation> M_UnloadStation;

	int32 M_UnloadBayIndex = INDEX_NONE;

	// Health bar progress while the crane unloads; from docking until the unload ends or the bay is released.
	FHarvesterUnloadProgressState M_UnloadProgress;

	/** @brief Shows the health bar's ActionProgressBar and refreshes it until StopUnloadProgressBar. */
	void StartUnloadProgressBar();
	void StopUnloadProgressBar();
	void OnUnloadProgressBarRefresh();
	void ShowUnloadProgressFill();
	/** @return The fill from the cargo already credited and the time against the station's expected unload time. */
	float GetUnloadProgressFill() const;
	/** @return The owner's health widget when it has an ActionProgressBar; null while it does not exist yet. */
	UW_HealthBar* GetUnloadProgressHealthWidget();

	FHarvesterUnloadQueueState M_UnloadQueue;

	// Instant drop-offs (HarvestAIAction_DropOffResources) this harvester made; tests check crane cargo never does.
	int32 M_InstantDropOffCount = 0;

	FTimerHandle M_ReverseIntoBayTimeout;
	// Watches the reverse into the bay: when the harvester stands still (sandbags, a unit in the way), the guided slide
	// takes over at once instead of after the full timeout. Movement, not distance to the dock: the reverse path may
	// first swing away from the bay.
	FTimerHandle M_ReverseProgressTimer;
	FVector M_ReverseLastMovedLocation = FVector::ZeroVector;
	float M_ReverseLastMovedYaw = 0.f;
	float M_ReverseSecondsWithoutProgress = 0.f;
	FTimerHandle M_DockAlignTimer;
	FTransform M_DockAlignStart;
	FTransform M_DockAlignTarget;
	float M_DockAlignElapsed = 0.f;
	float M_DockAlignDuration = 0.f;

	/**
	 * @return True when the target drop-off's crane unloads this cargo: the harvester now heads for a reserved bay or
	 * waits in the station's queue. False: the drop-off takes the cargo the old way (no crane, or no bin for it).
	 */
	bool TryStartUnloadStationRoute();
	/** @return The target drop-off's station when its crane unloads the cargo type; never unload those instantly. */
	AResourceUnloadStation* GetTargetDropOffCraneStation() const;
	void HarvestAIAction_MoveToUnloadBayApproach();
	/** @return The bay approach moved onto this harvester's navmesh; Approach itself when nothing is found near it. */
	FVector GetUnloadApproachOnNavMesh(const FVector& Approach) const;
	/** @return Location moved onto this harvester's navmesh within Extent; Location itself when none is found. */
	FVector ProjectOntoHarvesterNavMesh(const FVector& Location, const FVector& Extent) const;
	/** @brief Joins the target station's queue, drives to its waiting slot and asks for a bay until one is free. */
	void HarvestAIAction_WaitForUnloadBay();
	void JoinUnloadQueue(AResourceUnloadStation& Station);
	/** @return Within UnloadClaimRadius of the station: close enough to claim a bay or a queue place. */
	bool GetIsNearUnloadStation(const AResourceUnloadStation& Station) const;
	void MoveToUnloadWaitingSlot();
	void PollUnloadBayWhileWaiting();
	/** @return Whether the drop-off takes this cargo now: active, has a bin and room for it, not blacklisted. */
	bool GetIsUsableDropOffForCargo(const UResourceDropOff& DropOff) const;
	/**
	 * @brief Compares drop-offs by when the cargo could start unloading, so harvesters spread over the free bays.
	 * @return Estimated drive time to the drop-off plus the station's bay wait (none for drop-offs without a crane).
	 */
	float GetEstimatedSecondsUntilUnloadAt(const UResourceDropOff& DropOff) const;
	/** @return The harvester's top speed (cm/s) from its path follower; a typical harvester speed when it has none. */
	float GetEstimatedDriveSpeed() const;
	/**
	 * @brief All bays of the target station are taken: leaves for another crane drop-off of this player when that one
	 * is reached sooner than a bay frees up here, by at least a margin, within MaxDivertDistanceCm, a few times per trip.
	 * @param bPlayerOrdered The player clicked Return Cargo: a smaller margin, as they ask for the quicker drop-off.
	 * @return True when the harvester left the queue and now heads for the other drop-off.
	 */
	bool TryDivertToQuickerDropOff(bool bPlayerOrdered);
	/** @return The crane drop-off reached and unloaded within MaxSeconds (the quickest), or null. */
	UResourceDropOff* FindQuickerCraneDropOff(float MaxSeconds) const;
	/** @brief Throttled TryDivertToQuickerDropOff for queued harvesters; a harvester that just arrived checks at once. */
	bool TryDivertWhileWaitingForBay(bool bIsInQueue);
	/** @brief Leaves the station's queue and stops asking for a bay (the harvester's own state; no movement change). */
	void LeaveUnloadQueue();
	/**
	 * @brief The harvester could not get into its reserved bay. It gives the bay back and queues again; after
	 * MaxUnloadRouteFailures in one trip it tries another drop-off. It never unloads the instant way instead.
	 */
	void OnUnloadRouteFailed(const FString& Reason);
	void OnMoveToUnloadBayApproachFinished(FAIRequestID RequestID, const FPathFollowingResult& Result);
	void HarvestAIAction_ReverseIntoUnloadBay();
	void OnReverseIntoUnloadBayFinished(FAIRequestID RequestID, const FPathFollowingResult& Result);
	void OnReverseIntoUnloadBayTimedOut();
	void CheckReverseIntoUnloadBayProgress();
	void StartDockAlignment();
	void TickDockAlignment();
	void OnDockedAtUnloadBay();
	void SetForceReverse(bool bReverse);
	void StopUnloadMovement();
	/** @brief Stops the bay manoeuvre and gives the bay back. */
	void AbandonUnloadStation();
	void ReleaseUnloadBay();
	bool GetIsValidUnloadStation() const;
};
