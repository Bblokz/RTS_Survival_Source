// Copyright Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "AsyncBxpBatchRequest/AsyncBxpBatchRequest.h"
#include "AsyncBxpLoadingType/AsyncBxpLoadingType.h"
#include "Engine/StreamableManager.h"
#include "RTS_Survival/GameUI/BuildingExpansion/WidgetBxpOptionState/BxpOptionData.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/TrainerComponent.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"
#include "RTS_Survival/MasterObjects/ActorObjectsMaster.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "TrainingOptionClassSetup.h"

#include "RTSAsyncSpawner.generated.h"

#ifndef RTS_WITH_SHIPPING_MAP_TESTS
#define RTS_WITH_SHIPPING_MAP_TESTS 0
#endif

class UTrainerComponent;
class IBuildingExpansionOwner;
class ACPPController;
enum class EBuildingExpansionType : uint8;
class ABuildingExpansion;
class AActor;
enum class EEnemyDirector : uint8;
enum class EUnitVariant : uint8;
struct FEnemyDirectorUnitOverrides;
struct FUnitVariantSelection;
class UUnitVariantDataAsset;


USTRUCT()
struct FAsyncOptionQueueItem
{
	GENERATED_BODY()

	FTrainingOption TrainingOption;
	TWeakObjectPtr<UTrainerComponent> Trainer;
};

// Denotes what type of request is being made.
UENUM()
enum class EAsyncRequestType : uint8
{
	AReq_None,
	AReq_Bxp,
	AReq_Training
};

/** @brief Level-placed service that resolves configured unit types and asynchronously spawns their actor classes. */
UCLASS()
class RTS_SURVIVAL_API ARTSAsyncSpawner : public AActorObjectsMaster
{
	GENERATED_BODY()

public:
	ARTSAsyncSpawner(const FObjectInitializer& ObjectInitializer);

	/**
	 * @brief Cancels the active load request if there is one.
	 * @param RequestType specifies the type of request to cancel.
	 * @return Whether there was an active load request to cancel.
	 */
	bool CancelActiveLoadRequest(EAsyncRequestType RequestType);

	/**
	 * @brief Asynchronously spawns a building expansion of the specified type.
	 * @param BuildingExpansionTypeData The type of building expansion to spawn.
	 * @param BuildingExpansionOwner The owner of the building expansion.
	 * @param ExpansionSlotIndex The index of the expansion slot to spawn the expansion in.
	 * @param BxpLoadingType Whether the expansion is an unpacked expansion or not.
	 * @pre The BuildingExpansionType is set to the correct mapping in the BuildingExpansionMap.
	 * @return Whether the request was valid and the loading process was started.
	 */
	bool AsyncSpawnBuildingExpansion(
		const FBxpOptionData& BuildingExpansionTypeData,
		TScriptInterface<IBuildingExpansionOwner> BuildingExpansionOwner,
		const int ExpansionSlotIndex,
		const EAsyncBxpLoadingType BxpLoadingType);


	/**
	 * Starts the async spwaning process for the training option.
	 * @param TrainingOption The option to spawn.
	 * @param TrainerComponent The trainer that owns the option.
	 * @return Whether the request could be made successfully.
	 */
	bool AsyncSpawnTrainingOption(
		FTrainingOption TrainingOption,
		const TWeakObjectPtr<UTrainerComponent> TrainerComponent);

	/**
     * @brief Asynchronously spawns a training option at the specified location.
     * @param TrainingOption The training option to spawn.
     * @param Location The location where the unit should be spawned.
     * @param CallbackOwner The owner of the callback function.
     * @param SpawnID
     * @param OnSpawnedCallback The callback function to call when the unit is spawned.
     * @param OptionalRotation
     * @param OwningPlayerOverride Player the unit is spawned for, set before its BeginPlay; INDEX_NONE keeps the
     * owner of the unit's Blueprint.
     * @return Whether the request could be made successfully.
     */
	bool AsyncSpawnOptionAtLocation(
		const FTrainingOption TrainingOption,
		const FVector& Location,
		TWeakObjectPtr<UObject> CallbackOwner,
		const int32 SpawnID,
		TFunction<void(const FTrainingOption&, AActor* SpawnedActor, const int32 ID)> OnSpawnedCallback, const FRotator
		& OptionalRotation,
		const int32 OwningPlayerOverride = INDEX_NONE);

	/**
	 * @brief AsyncSpawnOptionAtLocation for a unit an AI player makes: the class comes from that player's enemy
	 * director (UEnemyDirectorPlayersSubsystem) when it replaces the option, else from the spawner map, so two AIs
	 * with different directors can share this spawner.
	 * @param Player The player the unit is made for; picks the director. A player without one gets the map class.
	 * @param TrainingOption The training option to spawn.
	 * @param Location The location where the unit should be spawned.
	 * @param CallbackOwner The callback is skipped when this object is gone.
	 * @param SpawnID Handed back to the callback.
	 * @param OnSpawnedCallback Called with the spawned actor, or nullptr when spawning failed.
	 * @param OptionalRotation The spawn rotation.
	 * @param OwningPlayerOverride Owner set before BeginPlay, exactly as for AsyncSpawnOptionAtLocation; kept apart
	 * from Player because callers differ on who keeps the Blueprint's owner.
	 * @return Whether the request could be made successfully.
	 */
	bool AsyncSpawnOptionForPlayer(
		const int32 Player,
		const FTrainingOption TrainingOption,
		const FVector& Location,
		TWeakObjectPtr<UObject> CallbackOwner,
		const int32 SpawnID,
		TFunction<void(const FTrainingOption&, AActor* SpawnedActor, const int32 ID)> OnSpawnedCallback,
		const FRotator& OptionalRotation,
		const int32 OwningPlayerOverride = INDEX_NONE);

	/**
	 * @brief The class AsyncSpawnOptionForPlayer spawns, for callers that spawn by exact class.
	 * @param TrainingOption The unit type, keyed as the spawner keys it (harvesters as tanks).
	 * @param Player The player the unit is made for.
	 * @return The player's director class, else the mapped class; null when the spawner has no mapping.
	 */
	TSoftClassPtr<AActor> GetTrainingOptionClassForPlayer(const FTrainingOption& TrainingOption,
	                                                      const int32 Player) const;

	// Whether AsyncSpawnOptionAtLocation can spawn this option; lets a caller fail before it spawned anything else.
	bool GetHasClassForTrainingOption(const FTrainingOption& TrainingOption) const
	{
		return M_TrainingOptionMap.Contains(TrainingOption);
	}

	/** @brief Makes an option spawnable in this match only; a class the spawner's Blueprint already gives it stays. */
	void AddOptionIfMissing(const FTrainingOption& TrainingOption, const TSoftClassPtr<AActor>& UnitClass)
	{
		if (not M_TrainingOptionMap.Contains(TrainingOption))
		{
			AddTrainingOptionMapping(TrainingOption, UnitClass);
		}
	}

	/**
	 * @brief Spawns one exact class the way AsyncSpawnOptionAtLocation does, for callers that promise a specific unit
	 * variant whatever the option maps to for this player.
	 * @param AssetClass The class to load and spawn.
	 * @param TrainingOption Handed back to the callback and named in errors; does not choose the class.
	 * @param Location Where the unit is spawned.
	 * @param CallbackOwner The callback is skipped when this object is gone.
	 * @param SpawnID Handed back to the callback.
	 * @param OnSpawnedCallback Called with the spawned actor, or nullptr when spawning failed.
	 * @param OptionalRotation The spawn rotation.
	 * @param OwningPlayerOverride Player the unit is spawned for, set before its BeginPlay; INDEX_NONE keeps the
	 * owner of the unit's Blueprint.
	 * @return False when the load could not be started; the callback may have run with nullptr.
	 */
	bool AsyncSpawnClassAtLocation(
		const TSoftClassPtr<AActor>& AssetClass,
		const FTrainingOption TrainingOption,
		const FVector& Location,
		TWeakObjectPtr<UObject> CallbackOwner,
		const int32 SpawnID,
		TFunction<void(const FTrainingOption&, AActor* SpawnedActor, const int32 ID)> OnSpawnedCallback, const FRotator
		& OptionalRotation,
		const int32 OwningPlayerOverride = INDEX_NONE);


	UFUNCTION(BlueprintCallable, Category = "ReferenceCasts")
	void InitRTSAsyncSpawner(ACPPController* PlayerController);

	/** Applies the selected director's sparse class replacements at most once for this spawner instance. */
	void ApplyEnemyDirectorUnitOverrides(const EEnemyDirector EnemyDirector);

	/**
	 * @brief Replaces the spawn class of every selected unit type with its variant class, so every later request
	 * spawns the variant. Runs after the director overrides so a variant wins on a shared key; that is reported.
	 * @param VariantDataAsset The asset the selections were clamped against.
	 * @param Selections Clamped selections; Base entries are skipped.
	 * @return The units whose variant could not be applied (reported); they keep spawning their base class.
	 */
	TArray<FTrainingOption> ApplyPlayerUnitVariants(const UUnitVariantDataAsset& VariantDataAsset,
	                                                const TArray<FUnitVariantSelection>& Selections);

	/**
	 * @brief Changes one unit type at runtime (cheat manager, future UI). Base restores the class the mapping held
	 * before the first variant override, so a mission can go back and forth.
	 * @param VariantDataAsset The asset that holds the variant class.
	 * @param Unit The unit type to change, keyed as the spawner keys it (harvesters as tanks).
	 * @param Variant The variant to spawn from now on.
	 * @return False when the unit type has no base mapping or the variant has no class in the asset.
	 */
	bool SetPlayerUnitVariant(const UUnitVariantDataAsset& VariantDataAsset, const FTrainingOption& Unit,
	                          const EUnitVariant Variant);

	/** @return The class currently mapped for the training option (after overrides), or a null soft pointer. */
	TSoftClassPtr<AActor> GetTrainingOptionClass(const FTrainingOption& TrainingOption) const;

	/** @return The class the training option had before any variant override, or a null soft pointer. */
	TSoftClassPtr<AActor> GetBaseTrainingOptionClass(const FTrainingOption& TrainingOption) const;

	/**
	 * @brief Resolves the class of any variant whatever this player picked; hand it to AsyncSpawnClassAtLocation.
	 * Units are keyed as the spawner keys them first (harvesters as tanks).
	 * @param VariantDataAsset The asset that holds the variant classes.
	 * @param Unit The unit as the training menu lists it.
	 * @param Variant Base gives the class the spawner held before any variant override.
	 * @return A null soft pointer when the spawner or the data asset has no class for it.
	 */
	TSoftClassPtr<AActor> GetUnitVariantClass(const UUnitVariantDataAsset& VariantDataAsset,
	                                          const FTrainingOption& Unit, const EUnitVariant Variant) const;

	/**
	 * Syncronously gets the preview mesh of the building expansion type.
	 * @param BuildingExpansionType The type of building expansion to get the preview mesh of.
	 * @return The static mesh pointer of the preview mesh.
	 * @pre The ExpansionType mapping is set to the correct preview mesh.
	 */
	UStaticMesh* SyncGetBuildingExpansionPreviewMesh(EBuildingExpansionType BuildingExpansionType);

	/** @brief Adds an expansion the Blueprint has no entry for; one that is there stays as it is. */
	void AddBuildingExpansionIfMissing(
		EBuildingExpansionType Type, const TSoftClassPtr<ABuildingExpansion>& ExpansionClass, UStaticMesh* PreviewMesh);

#if RTS_WITH_SHIPPING_MAP_TESTS
	bool ShippingTest_GetHasBxpPreviewMeshMapping(EBuildingExpansionType BuildingExpansionType) const;
	bool ShippingTest_GetHasBxpSpawnClassMapping(EBuildingExpansionType BuildingExpansionType) const;
	// Every unit type the spawner can train, for the unit roster test.
	TArray<FTrainingOption> ShippingTest_GetAllTrainingOptions() const;
#endif

	void CancelLoadRequestForTrainer(const TWeakObjectPtr<UTrainerComponent> TrainerComponent);

    /** 
     * Begins loading (and immediately spawning) a whole batch of expansions.
     * Once all are done, calls OnInstantPlacementBxpsSpawned on the owner.
     */
	void AsyncBatchLoadInstantPlaceExpansions(
		TArray<EBuildingExpansionType> TypesToLoad,
		TArray<int32> BxpItemIndices, const TScriptInterface<IBuildingExpansionOwner>& BuildingExpansionOwner, TArray<
			FBxpOptionData> BxpTypesAndConstructionRules);

	/**
	 * @brief Loads and spawns the expansion of a trainer's field defense. Runs beside the player's own expansion
	 * placement request, so the two never cancel each other, and several trainers may load at once.
	 * @param BxpType The field defense to spawn.
	 * @param OnSpawnedCallback Receives the spawned expansion, or null when loading or spawning failed; called once,
	 * possibly before this function returns when the class is loaded already.
	 * @return False when the type has no expansion class; the callback is then not called.
	 */
	bool AsyncSpawnFieldDefenseExpansion(
		const EBuildingExpansionType BxpType,
		TFunction<void(ABuildingExpansion* SpawnedExpansion)> OnSpawnedCallback);


protected:
	virtual void BeginPlay() override;

	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	virtual void PostInitializeComponents() override;


	// Associates the building expansion type with the class to spawn using a hashmap.
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Async Spawning")
	TMap<EBuildingExpansionType, TSoftClassPtr<ABuildingExpansion>> BuildingExpansionMap;

	//--------------------------- TRAINING OPTION SETUP (Blueprint‐facing) --------------------

	// Tanks – split by weight class and faction for better overview.
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Async Spawning|Training|Tank|Light|Rus")
	TArray<FTankTrainingOptionSetup> SetupLightRusVehicles;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Async Spawning|Training|Tank|Light|Ger")
	TArray<FTankTrainingOptionSetup> SetupLightGerVehicles;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Async Spawning|Training|Tank|Medium|Rus")
	TArray<FTankTrainingOptionSetup> SetupMediumRusVehicles;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Async Spawning|Training|Tank|Medium|Ger")
	TArray<FTankTrainingOptionSetup> SetupMediumGerVehicles;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Async Spawning|Training|Tank|Heavy|Rus")
	TArray<FTankTrainingOptionSetup> SetupHeavyRusVehicles;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Async Spawning|Training|Tank|Heavy|Ger")
	TArray<FTankTrainingOptionSetup> SetupHeavyGerVehicles;

	// Infantry squads – split by faction.
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Async Spawning|Training|Squad|Rus")
	TArray<FSquadTrainingOptionSetup> SetupRusSquads;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Async Spawning|Training|Squad|Ger")
	TArray<FSquadTrainingOptionSetup> SetupGerSquads;

	// Nomadics – split by faction.
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Async Spawning|Training|Nomadic|Rus")
	TArray<FNomadicTrainingOptionSetup> SetupRusNomadics;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Async Spawning|Training|Nomadic|Ger")
	TArray<FNomadicTrainingOptionSetup> SetupGerNomadics;

	// Aircraft – split by faction.
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Async Spawning|Training|Aircraft|Rus")
	TArray<FAircraftTrainingOptionSetup> SetupRusAircraft;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Async Spawning|Training|Aircraft|Ger")
	TArray<FAircraftTrainingOptionSetup> SetupGerAircraft;


	// Associates the building expansion type with the associated preview mesh using a hashmap.
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Async Spawning")
	TMap<EBuildingExpansionType, UStaticMesh*> BxpPreviewMeshMap;

private:
	friend struct FRTSPlacementValidator;
	struct FAsyncSpawnCallbackEntry
	{
		TWeakObjectPtr<UObject> CallbackOwner;
		TFunction<void(const FTrainingOption&, AActor* SpawnedActor, const int32 ID)> OnSpawnedCallback;
	};

	// Associates the concrete training option with the class to spawn using a hashmap.
	TMap<FTrainingOption, TSoftClassPtr<AActor>> M_TrainingOptionMap;

	bool bM_HasAppliedEnemyDirectorUnitOverrides = false;

	// Used to load assets asynchronously.
	FStreamableManager M_StreamableManager;

	UPROPERTY()
	ACPPController* M_PlayerController;

	bool EnsurePlayerControllerIsValid() const;

	// Rebuilds M_TrainingOptionMap from all blueprint setup arrays.
	void SetupTrainingOptionsFromConfig();

	// Helper per unit type.
	void AddTrainingOptionsForTankArray(const TArray<FTankTrainingOptionSetup>& SetupArray);
	void AddTrainingOptionsForSquadArray(const TArray<FSquadTrainingOptionSetup>& SetupArray);
	void AddTrainingOptionsForNomadicArray(const TArray<FNomadicTrainingOptionSetup>& SetupArray);
	void AddTrainingOptionsForAircraftArray(const TArray<FAircraftTrainingOptionSetup>& SetupArray);

	/**
	 * @brief Adds a mapping entry if valid and unique.
	 *        Logs and skips invalid / duplicate mappings.
	 */
	void AddTrainingOptionMapping(
		const FTrainingOption& TrainingOption,
		const TSoftClassPtr<AActor>& UnitClass);

	void ApplyEnemyDirectorUnitOverrides(const FEnemyDirectorUnitOverrides& UnitOverrides);

	/**
	 * @brief Shared request checks of the option spawn entries; reports why an option cannot spawn.
	 * @param TrainingOption The option a caller asked for.
	 * @param FunctionName The entry point named in the report.
	 * @return False for a None option or one the spawner map does not hold.
	 */
	bool GetIsSpawnableTrainingOption(const FTrainingOption& TrainingOption, const TCHAR* FunctionName) const;

	/**
	 * @brief Preserves the base spawner configuration by replacing only a mapping that already exists.
	 * @param TrainingOption Existing unit type and subtype whose spawn class should change.
	 * @param UnitClass Replacement class supplied by the director Data Asset.
	 */
	void ApplyTrainingOptionOverride(
		const FTrainingOption& TrainingOption,
		const TSoftClassPtr<AActor>& UnitClass);

	// Dispatches one selection to the map that holds its unit kind.
	bool ApplyUnitVariant(const UUnitVariantDataAsset& VariantDataAsset, const FTrainingOption& Unit,
	                      const EUnitVariant Variant);
	bool ApplyTrainingOptionVariant(const UUnitVariantDataAsset& VariantDataAsset, const FTrainingOption& Unit,
	                                const EUnitVariant Variant);
	bool ApplyBuildingExpansionVariant(const UUnitVariantDataAsset& VariantDataAsset,
	                                   const EBuildingExpansionType BxpType, const EUnitVariant Variant);
	void ApplyBxpVariantPreviewMesh(const UUnitVariantDataAsset& VariantDataAsset,
	                                const EBuildingExpansionType BxpType, const EUnitVariant Variant);
	void RestoreBasePreviewMesh(const EBuildingExpansionType BxpType);

	// The class (and BXP preview mesh) each key held before its first variant override; restored for Base.
	// Written only when the key is absent, so applying a second variant never overwrites the remembered base.
	TMap<FTrainingOption, TSoftClassPtr<AActor>> M_PreVariantTrainingOptionClasses;
	TMap<EBuildingExpansionType, TSoftClassPtr<ABuildingExpansion>> M_PreVariantBuildingExpansionClasses;
	UPROPERTY()
	TMap<EBuildingExpansionType, TObjectPtr<UStaticMesh>> M_PreVariantBxpPreviewMeshes;

	// Keys the director overrides replaced; a variant on one of these is applied but reported as a collision.
	TSet<FTrainingOption> M_DirectorOverriddenOptions;


	// StreamableHandle that is currently loading bxp assets.
	// invalidating this handle will cancel the loading process.
	TSharedPtr<FStreamableHandle> M_CurrentBxpLoadingHandle;

	/** @return Whether the bxp owner is valid and the bxp type is not none. */
	bool IsBxpLoadRequestValid(
		EBuildingExpansionType BuildingExpansionType,
		const TScriptInterface<IBuildingExpansionOwner>& BuildingExpansionOwner) const;

	/**
	 * @brief Handles the loaded hard reference to a bxp.
	 * will attempt to spawn the bxp and propagate to the player controller using OnBuildingExpansionSpawned.
	 * @param AssetPath Path to the asset to load.
	 * @param BuildingExpansionTypeData The type of building expansion to spawn.
	 * @param BuildingExpansionOwner The owner of the building expansion.
	 * @param ExpansionSlotIndex The index of the expansion slot to spawn the expansion in.
	 * @param BxpLoadingType The expansion is an unpacked expansion or not.
	 * @note Makes no callback when the assset fails to spawn.
	 */
	void OnAsyncBxpLoadComplete(
		FSoftObjectPath AssetPath,
		const FBxpOptionData BuildingExpansionTypeData,
		TScriptInterface<IBuildingExpansionOwner> BuildingExpansionOwner,
		const int ExpansionSlotIndex,
		const EAsyncBxpLoadingType BxpLoadingType);

	void OnFailedAssetOrClassLoadBxp(
		const UObject* LoadedAsset,
		const UClass* AssetClass,
		const EBuildingExpansionType ExpansionType) const;

	/** @brief Notifies the playercontroller that the building expansion was spawned. */
	void OnBuildingExpansionSpawned(
		AActor* SpawnedActor,
		TScriptInterface<IBuildingExpansionOwner> BuildingExpansionOwner,
		const FBxpOptionData& BxpConstructionRulesAndType,
		const int ExpansionSlotIndex,
		const EAsyncBxpLoadingType BxpLoadingType) const;

	/**
	 * @brief Called after the loading of the training option is complete for AsyncSpawnOptionAtLocation.
	 * @param AssetPath The path of the loaded asset.
	 * @param TrainingOption The option that was loaded.
	 * @param Location The location where the unit should be spawned.
	 * @param ID The external spawn id to forward to the caller.
	 * @param SpawnRequestId The internal request id used to find the callback.
	 * @param SpawnRotation
	 * @param OwningPlayerOverride Player the unit is spawned for; INDEX_NONE keeps the owner of its Blueprint.
	 */
	void OnAsyncSpawnOptionAtLocationComplete(
		const FSoftObjectPath& AssetPath,
		const FTrainingOption TrainingOption,
		const FVector& Location,
		const int32 ID,
		const int32 SpawnRequestId, const FRotator& SpawnRotation,
		const int32 OwningPlayerOverride);

	/**
	 * @brief Spawns the loaded unit class of AsyncSpawnOptionAtLocation, for the player of the request when it
	 * names one, so the unit registers, collides and fights as that player from its first frame.
	 * @param World Game world.
	 * @param AssetClass Loaded unit class.
	 * @param Location Spawn location.
	 * @param SpawnRotation Spawn rotation.
	 * @param OwningPlayerOverride Player to spawn for; INDEX_NONE keeps the owner of the unit's Blueprint.
	 * @return The spawned unit with its default controller, or null when spawning failed.
	 */
	AActor* SpawnOptionAtLocationForOwner(
		UWorld& World,
		UClass* AssetClass,
		const FVector& Location,
		const FRotator& SpawnRotation,
		const int32 OwningPlayerOverride) const;

	bool IsTrainerNotInQueue(const TWeakObjectPtr<UTrainerComponent> TrainerComponent);

	void LoadNextTrainingOptionInQueue();

	/**
	 * Checks the validity of the trainer and the option provided
	 * @param TrainingOption The option to spawn.
	 * @param TrainerComponent The trainer that owns the option.
	 * @return Wheter it is safe to spawn the option.
	 */
	bool IsSpawnOptionValid(const FTrainingOption TrainingOption,
	                        const TWeakObjectPtr<UTrainerComponent> TrainerComponent) const;


	/**
	 * @brief Called after the loading of the training option is complete.
	 * Invalides the M_CurrentTrainingOptionLoadingHandle.
	 * @param AssetPath The path of the loaded asset.
	 * @param TrainingOption The option that was loaded.
	 * @param TrainerComponent The owner of the training option.
	 */
	void HandleAsyncTrainingLoadComplete(
		const FSoftObjectPath AssetPath,
		FTrainingOption TrainingOption,
		TWeakObjectPtr<UTrainerComponent> TrainerComponent);

	/**
	 * @brief Notifies the trainer that the trained unit is spawned.
	 * Also hides and disables collision on the spawned actor.
	 * The spawned actor is propagated to the trainer.
	 * @param SpawnedActor The actor that was spawned.
	 * @param TrainerComponent The trainer that trained this actor.
	 * @param TrainingOption The option that was trained.
	 * @pre The actor is valid.
	 */
	void OnTrainingOptionSpawned(
		AActor* SpawnedActor,
		TWeakObjectPtr<UTrainerComponent> TrainerComponent,
		const FTrainingOption& TrainingOption) const;

	/**
	 * @brief Ensures a queued spawn callback is invoked once for each request.
	 * @param SpawnRequestId The internal request id for the spawn.
	 * @param TrainingOption The training option that was requested.
	 * @param SpawnedActor The actor that was spawned, or nullptr when spawning failed.
	 * @param ID The external spawn id to forward.
	 */
	void InvokeSpawnCallback(
		const int32 SpawnRequestId,
		const FTrainingOption& TrainingOption,
		AActor* SpawnedActor,
		const int32 ID);


	// StreamableHandle that is currently loading training option assets.
	TSharedPtr<FStreamableHandle> M_CurrentTrainingOptionLoadingHandle;

	TQueue<FAsyncOptionQueueItem> M_TrainingQueue;

	/**
	 * @brief Pre-spawns a trained unit at its trainer's spawn point, hidden and without collision from its first frame,
	 * so it can never show or touch mission triggers anywhere else (it used to appear at this spawner, at the origin).
	 * @param AssetPath Loaded class of the unit to spawn.
	 * @param TrainerComponent Trainer the unit is held at until its training completes.
	 * @return The spawned unit, or nullptr when the class could not be resolved or spawned.
	 */
	AActor* AttemptSpawnTrainedAsset(const FSoftObjectPath& AssetPath, const UTrainerComponent& TrainerComponent) const;

	// Where a trained unit waits hidden until it is released: the trainer's spawn point, else the trainer's owner.
	static FTransform GetTrainedUnitPreSpawnTransform(const UTrainerComponent& TrainerComponent);

	// Before the unit's construction and BeginPlay: hidden, no collision, and a squad keeps soldiers it spawns hidden.
	static void HoldTrainedActorHiddenBeforeSpawnFinishes(AActor& DeferredActor);


	// Callbacks used to the player profile loader to indicate when a unit has been spawned.
	// Stored by request id to ensure each spawn attempt triggers a callback.
	TMap<int32, FAsyncSpawnCallbackEntry> M_SpawnCallbacks;

	int32 M_NextSpawnOptionRequestId = 0;



	//--------------------------- BATCH BXP LOADING ------------------------------------

	// Counter for assigning unique IDs to each batch request.
	int32 M_NextInstantPlacementRequestId = 0;

	// All outstanding “instant-placement” requests, keyed by that ID.
	UPROPERTY(Transient)
	TMap<int32, FInstantPlacementBxpBatch> M_InstantPlacementRequests = {};

	// Called when a batch’s async load finishes.
	void OnBatchBxpLoadComplete(int32 RequestId);

	// Extracts and removes the batch struct for a given RequestId.
	bool ExtractAndRemoveBatch(int32 RequestId, FInstantPlacementBxpBatch& OutBatch);

	// Attempts to resolve the class & spawn one Bxp, or returns nullptr.
	// Logs any errors along the way.
	ABuildingExpansion* BatchBxp_TryResolveAndSpawnBxp(EBuildingExpansionType Type) const;

	// Helper to look up the soft‐class and resolve it to UClass*
	UClass* ResolveExpansionClass(EBuildingExpansionType Type) const;

	// Helper to actually SpawnActor<AActor> and cast to ABuildingExpansion.
	ABuildingExpansion* BatchBxp_SpawnExpansionActor(UClass* Cls) const;

	//--------------------------- FIELD DEFENSE LOADING ------------------------------------

	int32 M_NextFieldDefenseRequestId = 0;

	// Field defense loads still in flight, keyed by request id; ended in EndPlay.
	TMap<int32, TSharedPtr<FStreamableHandle>> M_FieldDefenseLoadHandles;

	void OnFieldDefenseExpansionLoaded(
		const int32 RequestId,
		const EBuildingExpansionType BxpType,
		const TFunction<void(ABuildingExpansion* SpawnedExpansion)>& OnSpawnedCallback);
};
