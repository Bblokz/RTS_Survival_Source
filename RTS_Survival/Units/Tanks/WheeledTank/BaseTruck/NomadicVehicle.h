// Copyright Bas Blokzijl - All rights reserved.
#pragma once
#include "CoreMinimal.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/AINomadicVehicle.h"
#include "RTS_Survival/Buildings/BuildingExpansion/Interface/BuildingExpansionOwner.h"
#include "RTS_Survival/Player/ConstructionPreview/StaticMeshPreview/StaticPreviewMesh.h"
#include "RTS_Survival/Buildings/BuildingAttachments/BuildingAttachments.h"
#include "RTS_Survival/Game/GameState/GameResourceManager/GetTargetResourceThread/FGetAsyncResource.h"
#include "RTS_Survival/GameUI/TrainingUI/Interface/Trainer.h"
#include "RTS_Survival/RTSComponents/SelectionDecalSettings/SelectionDecalSettings.h"
// For the resource storage visualisation TMaps.
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/ResourceConversionHelper/FResourceConversionHelper.h"
#include "RTS_Survival/Resources/ResourceStorageOwner/ResourceStorageLevel.h"
#include "RTS_Survival/RTSComponents/CargoMechanic/Cargo/Cargo.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/TrackedTankMaster.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/TrainingPreviewHelpers/TrainingPreviewHelper.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#include "NomadicVehicle.generated.h"

#ifndef RTS_WITH_SHIPPING_MAP_TESTS
#define RTS_WITH_SHIPPING_MAP_TESTS 0
#endif

class UAircraftOwnerComp;
class UNomadicDeployAnimationComponent;
class UNomadicDeployAnimationData;
class UResourceDropOff;
class AResourceUnloadStation;
class UBoxComponent;
class UBuildRadiusComp;
class UPlayerBuildRadiusManager;
class UEnergyComp;
class UBuildingExpansionOwnerComp;
class UWallHoleDamageComponent;
// Forward declarations.
class UTimeProgressBarWidget;

DECLARE_MULTICAST_DELEGATE(FOnNomadConvertToBuilding);
DECLARE_MULTICAST_DELEGATE(FOnNomadConvertToVehicle);
DECLARE_MULTICAST_DELEGATE(FOnNomadFinishedConvertToBuilding);
DECLARE_MULTICAST_DELEGATE(FOnNomadCancelledConvertToVehicle);

UENUM()
enum class ENomadStatus
{
	Truck,
	Building,
	// Rotating to align with the building location.
	CreatingBuildingRotating,
	// Animating the truck expanding.
	CreatingBuildingTruckAnim,
	// Animating the building mesh construction.
	CreatingBuildingMeshAnim,
	CreatingTruck
};

USTRUCT(Blueprintable)
struct FNomadicCargoSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	int32 MaxSupportedSquads = 1;
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FVector CargoPositionsOffset = FVector::ZeroVector;
};


/**
 * @brief A vehicle that can deploy into a building and pack it up back into a vehicle.
 * @note ---------------------------------------------------------------
 * @note Follow the conversion path:
 * @note 1) StartBuildingConstruction BP: OnMoveTruckToBuildingLocationBP
 * @note The truck is now moved to the building location and the chasis teleported
 * @note 2) OnFinishedStandaloneRotation
 * @note The truck is now aligned with the building location.
 * @note 3) BP: BeginBuildingTruckAnimationMontage
 * @note This starts the montage animation in the blueprint.
 * @note 4) FinishTruckPhase BP: BPOnStartMeshAnimation
 * @note Now plays the baked VAT deploy of DeployAnimationData (UNomadicDeployAnimationComponent) with its smoke screen.
 * @note 5) FinishedConvertingToBuilding.
 * Creates building attachments and opens command queue again.
 * @note ---------------------------------------------------------------
 * @note Keeps the EAbilityID::IdCreateBuilding in the queue during the whole process.
 * @note Sets truck to StopCommandsUntilCancel after rotating in place for the corrrect building angle.
 * @note the building process is always cancelled with the terminate command that
 * @note is associated with the EAbilityID::IdCreateBuilding.
 * @note ---------------------------------------------------------------
 * @note for building acceptance radius see AAINomadicVehicle::ConstructionAcceptanceRad.
 * @note ---------------------------------------------------------------
 * @note For training make sure that the bp overwrites the gettraining component function.
 * @note ---------------------------------------------------------------
 * @note Energy, ResourceDropOff, and Radii Components are automatically set on PostInitializeComponents.
 * @note ---------------------------------------------------------------
 * @note ---- On Resource Storage ----
 * @note The resource visualisation is Restored once the vehicle finished converting into a building.
 * @note The resource visualisation is Destroyed once the vehicle finished converting into a truck.
 */
UCLASS()
class RTS_SURVIVAL_API ANomadicVehicle : public ATrackedTankMaster, public IBuildingExpansionOwner,
                                         public ITrainer
{
	GENERATED_BODY()

	friend struct FTrainingPreviewHelper;
	friend struct FResourceConversionHelper;

public:
	int32 NetCopy_ReadNomadMode(TArrayView<uint8> Out) const;
	void NetCopy_ApplyNomadMode(TConstArrayView<uint8> Data, float LateSeconds);
	/** @return Whether this vehicle spawned the actor onto its deployed building. */
	bool NetCopy_GetIsBuildingAttachment(const AActor& Actor) const;
	/** @brief Client: the item the host's building trained is done or was cancelled. */
	void NetCopy_ShowTrainingEnded(const FTrainingOption& Option, bool bFinished);
	ANomadicVehicle(const FObjectInitializer& ObjectInitializer);

	// Delegate called when converting to building.
	FOnNomadConvertToBuilding OnNomadConvertToBuilding;
	// Delegate called when converting to vehicle.
	FOnNomadConvertToVehicle OnNomadConvertToVehicle;
	// Delegate called once the building is fully expanded (also when the vehicle starts as a building).
	FOnNomadFinishedConvertToBuilding OnNomadFinishedConvertToBuilding;
	// Delegate called when packing up into a vehicle is cancelled and the building stays.
	FOnNomadCancelledConvertToVehicle OnNomadCancelledConvertToVehicle;

	UEnergyComp* GetEnergyComp() const;
	// Returns the building radius if available, otherwise 0.
	float GetBuildingRadius() const;

	/**
	 * @brief Starts the building construction process.
	 * 
	 * This function initiates the process of constructing a building by rotating the vehicle to the 
	 * correct orientation and preparing it for the building phase.
	 * 
	 * @note This function is the first step in the building construction sequence.
	 */
	void StartBuildingConstruction();

	virtual float GetBxpExpansionRange() const override;
	virtual FVector GetBxpOwnerLocation() const override;

	/** @return Whether this truck is movable and not a stationary base. */
	inline bool GetIsInTruckMode() const { return M_NomadStatus == ENomadStatus::Truck; }
	/** @return What a sale of this building sounds like; null when it has no sounds. */
	USoundCue* PickConstructionSound();

	virtual bool GetCanThrowCrewOnDeath() const override { return GetIsInTruckMode(); }

	// Trucks: one driver at most.
	virtual ECrewEscapeSizeClass GetCrewEscapeSizeClass() const override { return ECrewEscapeSizeClass::VerySmall; }

	virtual bool GetIsSovietCrew() const override;

	/**
	 * @brief Makes this truck come into the level as its building: it unfolds where it stands, without an order. Call
	 * between the deferred spawn and BeginPlay.
	 * @param Site Where the building stands; only its place and rotation count.
	 */
	void StartAsBuildingAt(const FTransform& Site);

	inline ENomadStatus GetNomadicStatus() const { return M_NomadStatus; }

	/**
	 * @brief The player sells this building (sell mode): it leaves without death effects (no wreck, explosion,
	 * announcer line or thrown crew). Its queue is cancelled with refunds, its expansions go with it and its storage
	 * leaves the player's storage at once. The sell price itself is paid by RTSSellRules, not here.
	 * @return Whether the building was torn down; only a standing, living building can be sold.
	 */
	bool SellBuilding();

	inline bool GetIsBeingSold() const { return bM_IsBeingSold; }

	/**
	 * @brief Adds or removes a turret that belongs to the expanded building (UNomadicBuildingTurretComponent), so it
	 * only takes the vehicle's turret commands while the building stands.
	 */
	void SetBuildingTurretRegistered(ACPPTurretsMaster* BuildingTurret, const bool bRegister);

	// While the truck drives to where it deploys, allied vehicles do not hold it up and idle ones are pushed aside.
	virtual EAlliedVehiclePassage GetAlliedVehiclePassage() const override;
	// The footprint of the building it deploys into is cleared of allies, not only its path.
	virtual float GetAlliedPushGoalClearRadius() const override;
	// Only a truck can drive off; a deployed or deploying base stays where it is.
	virtual bool GetCanBePushedAside() const override;
	inline UBuildRadiusComp* GetBuildRadiusComp() const { return M_RadiusComp.Get(); }

	/** @return The preview mesh of the building that this unit constructs. */
	inline UStaticMesh* GetPreviewMesh() const { return M_PreviewMesh; }

	/** @return The mesh the building mesh component gets on deploy; holds the training and drop-off sockets. */
	inline UStaticMesh* GetBuildingStaticMesh() const { return M_BuildingMesh; }

	/**
	 * @brief Gives this vehicle another building to unfold into, which rises without a baked deploy animation.
	 * @param NewBuilding Needs the sockets of the building it replaces.
	 * @param NewUIOffset Where the health bar goes, over the building's middle.
	 */
	void SetReplacementBuilding(UStaticMesh& NewBuilding, const FVector& NewUIOffset);
	/** @return How long the building takes to appear, after the truck has folded away. */
	float GetMeshAnimationSeconds() const { return M_MeshAnimationTime; }

	/** @return True when a reserved or deployed site should show its unloading bays during placement. */
	bool TryGetDropOffSiteTransform(FTransform& OutSite) const;

	void SetStaticPreviewMesh(AStaticPreviewMesh* NewStaticPreviewMesh);

	float GetTotalConstructionTime() const { return M_ConstructionMontageTime + M_MeshAnimationTime; }

	float GetTotalConvertToVehicleTime() const { return M_ConvertToVehicleTime; }

	/** @brief Applies building-only health upgrades immediately when deployed, otherwise stores them for conversion. */
	void ApplyBuildingHealthMultiplier(const float HealthMultiplier);

	/**
	 * @brief overwrite from IBuildingExpansionOwner.
	 * @return Whether the building is in a state in which expanding is possible.
	 */
	virtual bool IsBuildingAbleToExpand() const override final;

	/** @brief Replace the inherited forge setup once the Soviet HQ Blueprint has finished spawning. */
	void InitializeSovietHeadquarters();
	/** @brief As above, and gives it what the HQ of a player needs: storage for resources and a build radius. */
	void InitializePlayerSovietHeadquarters();
	/** @return Where the truck was told to unfold; where it stands once it has. */
	FTransform GetPlannedBuildingTransform() const;

	/** @return the Trainer component of this nomadic vehicle.
	 * Allowed to return null to indicate that this vehicle cannot train.
	 */
	virtual UTrainerComponent* GetTrainerComponent() override;

	UResourceDropOff* GetResourceDropOff() const { return M_ResourceDropOff; }

	void SetAINomadicVehicle(AAINomadicVehicle* NewAINomadicVehicle);

#if RTS_WITH_SHIPPING_MAP_TESTS || RTS_WITH_MAP_TESTS
	// Fast-forward setup for tests that do not exercise conversion timing.
	bool ShippingTest_ForceFinishConversionToBuilding();
	// The aircraft death test checks a wreck's pieces stay inside the airbase building.
	const UStaticMeshComponent* MapTest_GetBuildingMeshComponent() const { return BuildingMeshComponent; }
#endif

	void OnMoveToBuildingLocationSucceeded();
	void OnMoveToBuildingLocationFailed();

	// from IBuidling Expansion owner.
	virtual UStaticMeshComponent* GetAttachToMeshComponent() const override final;

	/** @return The unload crane this building spawns on its mesh once built; null for buildings without one. */
	TSubclassOf<AResourceUnloadStation> GetUnloadStationClass() const { return M_UnloadStationClass; }
	virtual TArray<UStaticMeshSocket*> GetFreeSocketList(const int32 ExpansionSlotToIgnore) const override final;

	virtual float GetUnitRepairRadius() override;

	inline UAircraftOwnerComp* GetAircraftOwnerComp() const { return M_AircraftOwnerComp; }

	/** @brief Forwards hits on the standing building to its procedural wall holes (UWallHoleDamageComponent), if any. */
	virtual float TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator,
	                         AActor* DamageCauser) override;

protected:
	virtual void NetCopy_PlayDeath(const FRTSNetDeathLook& Look, float LateSeconds) override;
	virtual void UnitDies(const ERTSDeathType DeathType) override;
	virtual EAnnouncerVoiceLineType OverrideAnnouncerDeathVoiceLine(const EAnnouncerVoiceLineType OriginalLine) const override final;
	/**
	 * @brief Initializes the NomadicVehicle.
	 * @param NewPreviewMesh The mesh used to choose the building location.
	 * @param NewBuildingMesh The actual high poly mesh of the building.
	 * @param NewConstructionAnimationMaterial Only used for the airbase roof while packing up (UAircraftOwnerComp).
	 * @param SmokeSystems Unused since the VAT deploy (DeployAnimationData carries the effects); kept for the BP nodes.
	 * @param NewConstructionFrames The amount of frames in the construction animation.
	 * @param NewConstructionMontageTime The amount of time spend on montage.
	 * @param NewMeshAnimationTime The amount of time spend on mesh animation.
	 * @param NewConvertToVehicleTime How long it takes to convert from a building back to a vehicle.
	 * @param NewAmountSmokesCovertToVehicle Unused since the VAT deploy; kept for the BP nodes.
	 * @param NewAttachmentsToSpawn The attachments to spawn once the building is constructed.
	 * @param NewNiagaraAttachmentsToSpawn The niagara attachments to spawn once the building is constructed.
	 * @param NewSoundAttachmentsToSpawn The sound attachments to spawn once the building is constructed.
	 * @param NewConversionSmokeRadius Unused since the VAT deploy; kept for the BP nodes.
	 * @param NewConversionProgressBar The progress bar to display the conversion progress which is a derived blueprint
	 * of which the cpp class is UTimeProgressBarWidget.
	 * @param NewTruckUIOffset The offset to apply to the truck UI elements when converting to a vehicle.
	 * @param NewSelectionDecalSettings To define decal size, offset and materials when switching between truck and building.
	 * @param NewExpansionBuildRadius
	 * @param NewBuildingMeshComponent
	 * @param NewBuildingNavModifiers
	 * @note Truck selection materials are set on the selection component.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "ReferenceCasts")
	void InitNomadicVehicle(UStaticMesh* NewPreviewMesh, UStaticMesh* NewBuildingMesh,
	                        UMaterialInstance* NewConstructionAnimationMaterial,
	                        TArray<UNiagaraSystem*> SmokeSystems,
	                        const float NewConstructionFrames,
	                        const float NewConstructionMontageTime,
	                        const float NewMeshAnimationTime,
	                        const float NewConvertToVehicleTime,
	                        const int NewAmountSmokesCovertToVehicle,
	                        TArray<FBuildingAttachment> NewAttachmentsToSpawn,
	                        TArray<FBuildingNiagaraAttachment> NewNiagaraAttachmentsToSpawn,
	                        TArray<FBuildingSoundAttachment> NewSoundAttachmentsToSpawn,
	                        TArray<FBuildingNavModifierAttachment> NewBuildingNavModifiers,
	                        const float NewConversionSmokeRadius,
	                        UTimeProgressBarWidget* NewConversionProgressBar,
	                        const FVector NewTruckUIOffset,
	                        const FSelectionDecalSettings NewSelectionDecalSettings,
	                        const float NewExpansionBuildRadius,
	                        TArray<USoundCue*> NewConstructionSounds, UStaticMeshComponent* NewBuildingMeshComponent);


	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	bool bStartAsConvertedToBuilding = false;

	// With bStartAsConvertedToBuilding: the building faces the way the actor was placed. Off, its mesh faces world yaw 0
	// however the actor was turned, which is how the buildings already on the maps were laid out.
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	bool bKeepPlacedRotationAsBuilding = false;

	// Baked VAT deploy mesh + smoke screen of this building (Source/Tools/NomadicDeploy). Without it the building
	// simply appears after the mesh animation time.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "DeployAnimation")
	TObjectPtr<UNomadicDeployAnimationData> DeployAnimationData;

	UFUNCTION(BlueprintCallable, NotBlueprintable)
	UStaticMeshComponent* AddStaticMeshCompToBuildingMesh(const FName SocketName, UStaticMesh* Mesh);

	// Settings used on the cargo component when we setup the cargo component after converting to building.
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FNomadicCargoSettings CargoSettings;

	virtual void BeginPlay() override;
	virtual void CheckForUpgrades() override;
	virtual void BeginDestroy() override;
	virtual void PostInitializeComponents() override;

	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void SetupMountCollision(UMeshComponent* MountMesh);

	// From IBuildingExpansionOwner.
	virtual UBuildingExpansionOwnerComp& GetBuildingExpansionData() const override final;
	virtual void OnBuildingExpansionDestroyed(ABuildingExpansion* BuildingExpansion, const bool bDestroyedPackedExpansion) override;
	virtual void OnExpansionResourceConversionChanged() override;

	virtual void NoQueue_ExecuteSetResourceConversionEnabled(const bool bEnabled) override;
	virtual void NoQueue_ExecuteSetResourceConversionTypeEnabled(const bool bEnabled, const int32 ConversionType) override;
	virtual void ExecuteMoveCommand(const FVector MoveToLocation) override;
	virtual void OnUnitIdleAndNoNewCommands() override final;
	virtual void TerminateMoveCommand() override;

	// Static Mesh for the building representation
	UPROPERTY()
	UStaticMeshComponent* BuildingMeshComponent;

	UFUNCTION(BlueprintCallable, BlueprintPure)
	UStaticMeshComponent* GetBuildingMeshComponent() const { return BuildingMeshComponent; }

	/**
	 * @brief Creates a building with the provided rotation at the provided location.
	 * @param BuildingLocation The location to place the building.
	 * @param BuildingRotation The Rotation to place the building with.
	 */
	virtual void ExecuteCreateBuildingCommand(
		const FVector BuildingLocation,
		const FRotator BuildingRotation) override final;


	/** @brief Stops the building creation command and associated logic. */
	virtual void TerminateCreateBuildingCommand() override final;

	virtual void ExecuteConvertToVehicleCommand() override final;

	virtual void TerminateConvertToVehicleCommand() override final;

	/**
	 * @brief Legacy blueprint hook kept for compatibility with old setup; C++ now owns the move-to-building step.
	 * @param BuildingLocation The location to place the building.
	 * @param BuildingRotation The Rotation to place the building with.
	 */
	UFUNCTION(BlueprintImplementableEvent)
	void CreateBuildingAtLocationBP(
		const FVector BuildingLocation,
		const FRotator BuildingRotation);

	/**
	 * @brief Called when the truck has completed moving to the building location and is now getting ready to rotate towards the
	 * direction of the building. (before montage is played)
	 * @param BuildingLocation The location where the building will be placed.
	 */
	UFUNCTION(BlueprintImplementableEvent)
	void OnMoveTruckToBuildingLocationBP(const FVector BuildingLocation);

	/** @brief Signals the start of building construction in the blueprint. */
	UFUNCTION(BlueprintImplementableEvent, BlueprintCallable, Category = "BuildingInConstruction")
	void BeginBuildingTruckAnimationMontage();

	// Stops the montage of the truck expanding.
	UFUNCTION(BlueprintCallable, BlueprintImplementableEvent, Category = "BuildingInConstruction")
	void BPStopTruckAnimationMontage();

	// Kept for existing Blueprint graphs. The game timer owns the transition even if the montage ends early.
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "BuildingInConstruction")
	void OnTruckMontageFinished();

	// Called When the truck starts the material animation
	UFUNCTION(BlueprintImplementableEvent, Category = "BuildingInConstruction")
	void BPOnStartMeshAnimation();

	virtual void Tick(float DeltaSeconds) override;

	/**
	 * @brief Handles actions after standalone rotation is completed.
	 * 
	 * This function is called when the vehicle has finished rotating to the correct orientation for building. 
	 * It then starts the animation and progress bar for building construction.
	 * 
	 * @note This function is the second step in the building construction sequence.
	 */
	virtual void OnFinishedStandaloneRotation() override final;

	/**
	 * @brief Handles logic when the mesh animation was stopped due to cancel building.
	 * Sets truck attachments to visible if needed.
	 */
	UFUNCTION(BlueprintImplementableEvent, BlueprintCallable, Category = "Truck")
	void OnMeshAnimationCancelled();

	// The play rate on the montage.
	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure, Category = "BuildingInConstruction")
	float GetConstructionTimeInPlayRate() const;

	// For any bp specific logic like attached crystals.
	UFUNCTION(BlueprintImplementableEvent, Category = "ConvertToBuilding")
	void BP_OnFinishedConvertingToBuilding();

	// For any bp specific logic like attached crystals.
	UFUNCTION(BlueprintImplementableEvent, Category = "ConvertToBuilding")
	void BP_OnStartedConvertingToVehicle();

	// For any bp specific logic like attached crystals.
	UFUNCTION(BlueprintImplementableEvent, Category = "ConvertToBuilding")
	void BP_OnCancelledConvertingToVehicle();

	UFUNCTION(BlueprintImplementableEvent, Category="ConvertToTruck")
	void BP_OnFinishedConvertingToVehicle();

	UPROPERTY(BlueprintReadOnly)
	UBuildingExpansionOwnerComp* BuildingExpansionComponent;

	virtual void SetupChassisMeshCollision() override;

	// ------------------------------ Trainer functions ------------------------------
	/**
	 * @brief Called when the progress of training of an option is started or resumed
	 * @param StartedOption What is being trained.
	 */
	virtual void OnTrainingProgressStartedOrResumed(const FTrainingOption& StartedOption) override;
	// Called when a new option is added to the queue.
	virtual void OnTrainingItemAddedToQueue(const FTrainingOption& AddedOption) override;

	UFUNCTION(BlueprintImplementableEvent, Category = "Trainer")
	void BpOnTrainingProgressStartedOrResumed(const FTrainingOption& StartedOption);

	/**
	 * @brief Called when training of an option is completed.
	 * @param CompletedOption What is completed.
	 * @param SpawnedUnit The unit that was spawned.
	 */
	virtual void OnTrainingComplete(
		const FTrainingOption& CompletedOption,
		AActor* SpawnedUnit) override;

	UFUNCTION(BlueprintImplementableEvent, Category = "Trainer")
	void BPOnTrainingComplete(const FTrainingOption& CompletedOption);


	/**
	 * @brief Called when the training of an option is cancelled.
	 * @param CancelledOption The option that was cancelled.
	 * @param bRemovedActiveItem
	 */
	virtual void OnTrainingCancelled(const FTrainingOption& CancelledOption, const bool bRemovedActiveItem) override;

	UFUNCTION(BlueprintImplementableEvent, Category = "Trainer")
	void BPOnTrainingCancelled(const FTrainingOption& CancelledOption);

	// ------------------------------ End Trainer functions ------------------------------

	UPROPERTY(BlueprintReadOnly, VisibleDefaultsOnly)
	AAINomadicVehicle* AINomadicVehicle;

	bool GetIsValidAINomadicVehicle() const;
	void MoveToBuildingLocationForConstruction();
	void CancelBuildingConstructionAfterMoveFailure();

	UPROPERTY()
	FVector M_PendingBuildingLocation = FVector::ZeroVector;

	UPROPERTY()
	FRotator M_PendingBuildingRotation = FRotator::ZeroRotator;

	UPROPERTY()
	int32 M_BuildingMoveFailureCount = 0;

	// True from the create building order until the truck reaches the building location or the order ends.
	bool bM_IsMovingToBuildingLocation = false;

	UFUNCTION(BlueprintImplementableEvent, Category="OnSpawn")
	void BPOnRTSUnitSpawned(const bool bSetDisabled);


	// ------------------------------ Harvesting and Resources ------------------------------

	virtual void
	OnResourceStorageChanged(int32 PercentageResourcesFilled, const ERTSResourceType ResourceType) override;


	/**
	 * @brief Setup to enable resource storage visualization on this nomadic vehicle
	 * @param HighToLowLevelsPerResource Mapping from resource to levels of storage for that resource.
	 * @param ResourceToSocketMap Mapping from resource to the socket at wich the resource's storage needs to be placed.
	 *
	 * @note For each resource type supported HighToLowLevelsPerResource contains the array of levels from high to low
	 * for that resource, Where each level is an integer determining the percentage of resources
	 * filled at which the mesh is placed.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void InitResourceStorageLevels(
		TMap<ERTSResourceType, FResourceStorageLevels> HighToLowLevelsPerResource,
		TMap<ERTSResourceType, FName> ResourceToSocketMap);


	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void SetupNomadicHealthData(FResistanceAndDamageReductionData TruckHealthData,
	                            FResistanceAndDamageReductionData BuildingHealthData,
	                            const float TruckMaxHealth,
	                            const float BuildingMaxHealth);

private:

	FResistanceAndDamageReductionData M_TruckHealthData;
	FResistanceAndDamageReductionData M_BuildingHealthData;
	float M_TruckMaxHealth;
	float M_BuildingMaxHealth;
	
	/** For each resource type supported this map contains the array of levels from high to low for that resource,
	*  Where each level is an integer determining the percentage of resources filled at which the mesh is placed.
	* @note The resource visualisation is Restored once the vehicle finished converting into a building.
	* @note The resource visualisation is Destroyed once the vehicle finished converting into a truck.
	*/
	UPROPERTY(Transient)
	TMap<ERTSResourceType, FResourceStorageLevels> M_HighToLowLevelsPerResource;

	// Maps the resource type provided to the mesh component to place the storage level for that resource.
	TMap<ERTSResourceType, TWeakObjectPtr<UStaticMeshComponent>> M_ResourceLevelComponents;

	// Provides the socket name for the resource on the Building Mesh.
	TMap<ERTSResourceType, FName> M_ResourceToSocketMap;

	
	/**
	 * @brief Updates the resource visuals for the provided resource type, May create a new mesh component to hold the resource visual.
	 * @param ResourceType The type of resource to update the visuals for.
	 * @param PercentageResourcesFilled The percentage of resources filled.
	 */
	void UpdateResourceVisualsForType(const ERTSResourceType ResourceType, const int32 PercentageResourcesFilled);
	/**
	 * @brief Sets the mesh on the resource storage visualization component.
	 * @param Mesh The mesh to use.
	 * @param ResourceType What type of resource to set the mesh for.G
	 */
	void SetResourceMeshVisual(UStaticMesh* Mesh, const ERTSResourceType ResourceType);

	/**
	 * @brief Called by SetResourceMeshVisual if the component is not valid; creates a component on the BuildingMesh
	 * for the provided type.
	 * @param ResourceType The type to create the component for.
	 */
	void CreateResourceStorageMeshComponent(const ERTSResourceType ResourceType);
	/**
	 * @brief Destroys all resource storage mesh components.
	 * @pre The resource storage visuals need to be destroyed.
	 */
	void DestroyAllResourceStorageMeshComponents();

	/**
	 * @brief Updates each resource storage visualisation component with the mesh accruing to the percentage filled.
	 * @pre The resource visualisation was destroyed and needs to be restored.
	 * @note Does not create a mesh component for a resource of which the percentage filled is 0.
	 */
	void RestoreResourceStorageVisualisation();


	void DestroyStaticPreviewMesh();

	// The mesh used as building preview.
	UPROPERTY()
	UStaticMesh* M_PreviewMesh;

	// The complete (high poly) mesh of the building.
	UPROPERTY()
	UStaticMesh* M_BuildingMesh;

	// Whether the vehicle is a stationary base or movable.
	UPROPERTY()
	ENomadStatus M_NomadStatus;
	void NetCopy_ShowConversion(float Elapsed);
	/** @brief Guns, decoration, attachments and the unload crane of the deployed building on a network guest. */
	void NetCopy_ShowBuildingParts();
	/** @brief Selection ring, health bar and garrison of a truck that became a building or a truck again. */
	void NetCopy_ShowBuildingForm();
	/** @brief The button under the unit panel: deploy, cancel, pack up. Only for the player who owns the truck. */
	void NetCopy_ShowConversionButton();
	bool bM_NetBuildingForm = false;
	bool bM_NetCargoOpen = false;
	bool GetIsValidBuildingMesh() const;
	bool GetIsValidConversionProgressBar() const;

	// A reference to the static preview that is placed when the building location is determined.
	UPROPERTY()
	TObjectPtr<AStaticPreviewMesh> M_StaticPreviewMesh;

	// The transform of the preview mesh used to place the building.
	UPROPERTY()
	FTransform M_BuildingTransform;

	// The material used to animate the building construction.
	UPROPERTY()
	UMaterialInstance* M_ConstructionAnimationMaterial;

	// Amount of time spend on montage.
	UPROPERTY()
	float M_ConstructionMontageTime;

	// Amount of time spend on mesh animation.
	UPROPERTY()
	float M_MeshAnimationTime;

	// How many frames are in the montage.
	UPROPERTY()
	float M_ConstructionFrames;

	// How long it takes to convert from a building back to a vehicle.
	UPROPERTY()
	float M_ConvertToVehicleTime;

	// Stores the command card index from which move was removed when fully converted to building.
	int32 M_CachedMoveAbilityIndex = INDEX_NONE;

	// Tracks whether M_CachedMoveAbilityIndex currently contains a valid move index.
	bool bM_HasCachedMoveAbilityIndex = false;

	// Stores the command card index from which reverse move was removed when fully converted to building.
	int32 M_CachedReverseMoveAbilityIndex = INDEX_NONE;

	// Tracks whether M_CachedReverseMoveAbilityIndex currently contains a valid reverse-move index.
	bool bM_HasCachedReverseMoveAbilityIndex = false;

	// Disables those components that are immediately disabled when the truck starts converting again.
	void OnStartConvertToVehicle_HandleInstanceSpecificComponents();

	// On cancelling converting to vehicle; handle instance component logic. for training cargo, reinforcements and drop off.
	void OnCancelledConvertToVehicle_HandleInstanceSpecificComponents();

	/**
	 * @brief Disables the building component and enables the vehicle mesh.
	 */
	void OnFinishedConvertingToVehicle();

	void OnFinishedConvertingToVehicle_HandleInstanceSpecificComponents();

	// Once fully converted to vehicle, restore move at the exact same command card index.
	void RestoreMoveAbilityAfterFinishedConvertingToVehicle();

	FTimerHandle M_TruckPhaseTimer;
	int32 M_TruckMontageInstanceId = INDEX_NONE;

	void FinishTruckPhase();
	void CancelTruckPhase();
	int32 GetActiveChassisMontageId() const;
	void SyncTruckMontage() const;

	

	/**
	 * @brief Finishes the conversion to building process.
	 * 
	 * This function is called when the building construction is fully completed. It stops the progress bar, 
	 * enables the command queue, and creates building attachments.
	 * 
	 * @note This function is the fourth and final step in the building construction sequence.
	 */
	void OnFinishedConvertingToBuilding();

	// Renables the components that are only supposed to work when the vehicle is in building mode.
	void OnFinishedConvertToBuilding_HandleInstanceSpecificComponents();

	// Once fully converted to building, remove move from the command card and cache its previous index.
	void RemoveMoveAbilityAfterFinishedConvertingToBuilding();

	// Unpacks the airbase if this vehicle has aircraft logic.
	void OnFinishedConvertToBuilding_UnpackAirbase();

	// Plays the baked VAT deploy / pack-up of DeployAnimationData on M_DeployMeshComponent.
	UPROPERTY()
	TObjectPtr<UNomadicDeployAnimationComponent> M_DeployAnimationComponent;

	// Shows the VAT deploy mesh while the building deploys or packs up; the building mesh is hidden meanwhile.
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> M_DeployMeshComponent;

	bool GetIsValidDeployAnimationComponent() const;

	// Step 4 entry: the deploy animation reached the full building.
	void OnDeployAnimationFinished();

	// The pack-up animation reached the truck.
	void OnPackUpAnimationFinished();

	// Pending removal of the building attachments at pack-up start: they go only once the deploy's end-of-deploy
	// cover bursts (progress ~0.985) have fired again on the way down, so they vanish inside the smoke.
	FTimerHandle M_PackUpAttachmentRemovalTimerHandle;

	// Destroys the building attachments now, or a few percent into the pack-up when a deploy animation plays.
	void ScheduleAttachmentRemovalForPackUp();

	// True (and the pending removal cancelled) when the attachments were still waiting to be removed.
	bool CancelPendingAttachmentRemoval();

	void CancelBuildingMeshAnimation();

	// Attaches all the attachments to the building mesh.
	void CreateBuildingAttachments();

	// Spawns the unload crane (when set) on the building mesh and links it to the resource drop-off.
	void CreateUnloadStation();

	// Optional crane that unloads harvesters at this building's drop-off (the HQ's loop crane, BP_HQUnloadStation).
	// Spawned with the other building attachments and removed with them on pack-up.
	UPROPERTY(EditDefaultsOnly, Category="Resources|Unload Station", meta=(AllowPrivateAccess="true"))
	TSubclassOf<AResourceUnloadStation> M_UnloadStationClass;

	// Optional: shell holes in the building mesh. Only fed while the building stands, never as a truck.
	UPROPERTY()
	TObjectPtr<UWallHoleDamageComponent> M_WallHoleDamage;

	/**
	 * @brief Goes through the array of BuildingAttachments and spawns them.
	 * @pre assumes BuildingMeshComponent is valid.
	 */
	void CreateChildActorAttachments();

	/**
	 * @brief Goes through the array of Niagara attachments and spawns them.
	 * @pre Assumes BuildingMeshComponent is valid.
	 */
	void CreateNiagaraAttachments();

	/**
	 * @brief Goes through the array of sound attachments and spawns them.
	 * @pre Assumes BuildingMeshComponent is valid.
	 */
	void CreateSoundAttachments();

	// Destroys all building attachments.
	void DestroyAllBuildingAttachments();

	// Built and building expansions stand on this building's sockets; they die with it instead of floating on as
	// armed orphans (packed expansions are kept with the truck's data and are not touched).
	void KillBuildingExpansionsOnDeath();

	// The spawned attachments to destroy when the building is destroyed.
	UPROPERTY()
	TArray<AActor*> M_SpawnedAttachments;

	// Array collection of attachments to spawn once the building is constructed.
	UPROPERTY()
	TArray<FBuildingAttachment> M_AttachmentsToSpawn;

	// Array collection of niagara attachments to spawn once the building is constructed.
	UPROPERTY()
	TArray<FBuildingNiagaraAttachment> M_NiagaraAttachmentsToSpawn;

	// Array collection of sound attachments to spawn once the building is constructed.
	UPROPERTY()
	TArray<FBuildingSoundAttachment> M_SoundAttachmentsToSpawn;

	UPROPERTY()
	TArray<FBuildingNavModifierAttachment> M_NavModifierAttachmentsToSpawn;

	// Keeps track of the currently attached nav modifiers.
	UPROPERTY()
	TArray<UBoxComponent*> M_AttachedNavModifiers;

	/** Creates nav modifier attachments */
	void CreateNavModifierAttachments();

	/** Destroys nav modifier attachments */
	void DestroyNavModifierAttachments();

	// Keeps track of the currently attached niagara particle systems.
	UPROPERTY()
	TArray<UNiagaraComponent*> M_SpawnedNiagaraSystems;

	// Keeps track of the currently attached sound cues.
	UPROPERTY()
	TArray<UAudioComponent*> M_SpawnedSoundCues;

	UPROPERTY()
	UTimeProgressBarWidget* M_ConversionProgressBar;

	/**
	 * @brief Applies local offset to the truck UI elements depending on the conversion.
	 * @param bMoveToBuildingPosition If true move the UI elements to the truck position,
	 * otherwise move them to the building position.
	 */
	void MoveTruckUIWithLocalOffsets(const bool bMoveToBuildingPosition);

	/** AI owners only: removes trees, doodads and overlapping capturable objects from the building footprint. */
	void StartBuildingConstruction_ClearAIFootprint() const;

	void OnConvertToBuilding_PlacePackedBxps();

	// The offset the user wants from the base of the building mesh.
	FVector M_DesiredTruckUIOffset;

	// Stores the locations of the truck UI elements.
	TPair<FVector, FVector> M_TruckUIElementLocations;

	UPROPERTY()
	FSelectionDecalSettings M_SelectionDecalSettings;

	FName M_TrainingSpawnSocketName;

	// May not be set if the vehicle does not provide a build radius.
	UPROPERTY()
	TObjectPtr<UBuildRadiusComp> M_RadiusComp;

	// The build radius manager of the owner's controller that holds M_RadiusComp; not set for an owner without
	// player state (AI, neutral), whose radius is nobody's build zone.
	TWeakObjectPtr<UPlayerBuildRadiusManager> M_BuildRadiusManagerRegisteredWith;

	// May not be set if the vehicle does not consume nor provide energy in building mode. 
	UPROPERTY()
	TObjectPtr<UEnergyComp> M_EnergyComp;

	// May not be set if hte vehicle does not use squad reinforcement.
	UPROPERTY()
	TObjectPtr<UReinforcementPoint> M_ReinforcementPoint;

	// The drop off component that can be added to grandchild derived blueprints, is automatically set on
	// PostInitializeComponents.
	UPROPERTY()
	UResourceDropOff* M_ResourceDropOff;

	// May not be set if the vehicle does not consume nor provide energy in building mode. 
	UPROPERTY()
	TObjectPtr<UTrainerComponent> M_TrainerComponent;

	// May not be set if the vehicle does not use cargo/garrison of infantry.
	UPROPERTY()
	TObjectPtr<UCargo> M_CargoComp;

	// Used to disable the cargo UI at begin play when the nomadic vehicle has not setup the cargo component yet as the building mesh
	// is not known. Runs for every nomadic vehicle: the HQs have a garrison health bar but no cargo component.
	void HideCargoUI();
	


	void AdjustSelectionDecalToConversion(const bool bSetToBuildingPosition) const;

	/**
	 * @brief Handles physics, visibility, collision and overlaps for the chaos vehicle.
	 * @param bDisable Whether to disable or enable the chaos vehicle mesh.
	 */
	void SetDisableChaosVehicleMesh(const bool bDisable);

	/**
	 * @brief Sets the training to enabled if this nomadic vehicle has a training component.
	 * @param bSetEnabled Whether to enable training.
	 * @post If we have a training component the training UI is hidden when we are primary selected.
	 * @post The flag is set on the training component and the queue paused if disabled.
	 */
	void SetTrainingEnabled(const bool bSetEnabled);
	// Enable or disable the cargo for garrison on this vehicle.
	void SetCargoEnabled(const bool bSetEnabled) const;

	void AdjustMaxHealthForConversion(const bool bSetToTruckMaxHealth) const;

	UPROPERTY()
	float M_ExpansionBuildRadius;

	UPROPERTY()
	TArray<USoundCue*> M_ConstructionSounds;

	int32 M_LastPlayedSoundIndex;

	void PlayRandomConstructionSound();

	// Activate or Deactivates the resource drop off component if this vehicle has one.
	void SetResourceDropOffActive(const bool bIsActive) const;
	// Activate or Deactivate the energy component if this vehicle has one.
	void SetEnergyComponentActive(const bool bIsActive) const;
	// Activate or Deactive the radius component if this vehicle has one.
	void SetRadiusComponentActive(const bool bIsActive) const;
	// Activate or Deactivate the reinforcement point if this vehicle has one.
	void SetReinforcementPointActive(const bool bIsActive) const;

	void StartAsConvertedBuilding();

	UPROPERTY()
	UAircraftOwnerComp* M_AircraftOwnerComp = nullptr;

	// Set once SellBuilding starts its teardown; the building is gone at the end of that call.
	bool bM_IsBeingSold = false;

	// Expansions leave first, while the drop off still holds their extra storage (see SellBuilding).
	void SellBuilding_RemoveExpansions();
	void SellBuilding_StopBuildingComponents();
	// Validation helper (rule 0.5)
	bool GetIsValidAircraftOwnerComp() const;
	UPROPERTY()
	FTrainingPreviewHelper M_TrainingPreviewHelper;
	bool UseTrainingPreview() const;
	void AnnounceConversion() const;
};
