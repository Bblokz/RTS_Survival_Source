// Copyright (C) 2020-2025 Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "RTS_Survival/MasterObjects/SelectableBase/SelectableActorObjectsMaster.h"
#include "Materials/MaterialInstance.h"
#include "NiagaraSystem.h"
#include "RTS_Survival/UnitData/UnitAbilityEntry.h"
#include "RTS_Survival/Buildings/BuildingAttachments/BuildingAttachments.h"
#include "RTS_Survival/Collapse/DestroySpawnActorsParameters.h"
#include "RTS_Survival/Collapse/VerticalCollapse/RTSVerticalCollapseSettings.h"
#include "RTS_Survival/Weapons/AimOffsetProvider/AimOffsetProvider.h"
#include "RTS_Survival/GameUI/TrainingUI/Interface/Trainer.h"
#include "RTS_Survival/Weapons/Turret/TurretOwner/TurretOwner.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/AttachedWeaponAbilityComponent/AttachWeaponAbilityTypes.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/TurretSwapComponent/TurretSwapAbilityTypes.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BxpVatLoop/BxpVatLoopMeshes.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BxpPaidConstruction/BxpPaidConstruction.h"
#include "RTS_Survival/GameUI/Pooled_AnimatedVerticalText/InsufficientResourceText/InsufficientResourceText.h"
#include "RTS_Survival/RTSComponents/ExperienceComponent/ExperienceInterface/ExperienceInterface.h"

#include "BuildingExpansion.generated.h"

class UBuildingExpansionEnergyComponent;
class UBoxComponent;
class UNomadicDeployAnimationComponent;
class UNomadicDeployAnimationData;
class UResourceDropOff;
class UGlobalAbilitiesManager;
class UPitAdditionalTurretComponent;
class UResourceConverterComponent;
class UTurretSwapComp;
class USoundCue;
struct FBxpData;
class UCargo;
class UWeaponState;
struct FCollapseFX;
struct FCollapseForce;
struct FCollapseDuration;
struct FSwapToDestroyedMesh;
class UGeometryCollection;
class UBxpCraneRigComponent;
class UBxpAnimatedCraneComponent;
class UPlayerResourceManager;
class UBehaviour;
class URTSExperienceComp;
enum class EBuildingExpansionStatus : uint8;
enum class EBuildingExpansionType : uint8;
class RTS_SURVIVAL_API IBuildingExpansionOwner;
class RTS_SURVIVAL_API UTimeProgressBarWidget;

DECLARE_MULTICAST_DELEGATE(FOnBxpConstructed);
DECLARE_MULTICAST_DELEGATE(FOnBxpPackingUp);
DECLARE_MULTICAST_DELEGATE(FOnBxpCancelledPackingUp);

/**
 * What a client's copy of an expansion shows of the host's expansion in a networked match (the NetCopy_
 * functions of ABuildingExpansion): the status, how far the construction or the pack-up is, and the veterancy level.
 */
struct FBxpNetCopyLook
{
	EBuildingExpansionStatus Status = EBuildingExpansionStatus::BXS_NotUnlocked;
	bool bIsFieldDefense = false;
	// Being built or unpacked: the share that stands. Being packed up: the share that still stands.
	float Progress = 0.f;
	// The construction waits for its turn or its payment: the bar holds still.
	bool bIsWaiting = false;
	// INDEX_NONE without veterancy or before the first promotion.
	int32 VeterancyLevel = INDEX_NONE;
};

/**
 * @brief Used as an expansion-slot actor that constructs, packs, and unpacks functionality for a parent building.
 * These slots are stored in a TArray in the building expansion owner component called UBuildingExpansionOwnerComp.
 * To interact with this component accross multiple different derived actor classes we use the IBuildingExpansionOwner interface.
 *
 *@note Ensure the rts subtype is set on the bxp with the post init event
 * @note Bxps are spawned async using the ARTSAsyncSpawner class.
 * @note The previewmesh is loaded sync with game thread.
 * @note ITrainer: only a field defense builder (Global_GetIsFieldDefenseBuilderBxpType, the supply crane) gets a
 * trainer component, once it is built; every other expansion returns no trainer and shows no training menu.
 * @note IExperienceInterface: weapon pits and bunkers (FBxpVeterancy) get an experience component at BeginPlay, gain
 * experience from their weapons' kills and pay experience to whoever destroys them; other expansions get none.
 */
UCLASS()
class RTS_SURVIVAL_API ABuildingExpansion : public ASelectableActorObjectsMaster, public ITurretOwner, public IAimOffsetProvider,
                                            public ITrainer, public IExperienceInterface
{
	GENERATED_BODY()

	friend class UTurretSwapComp;
	friend class UEmbeddedTurretMountComponent;
	friend class UPitAdditionalTurretComponent;
	friend class UResourceConverterComponent;

public:
	virtual void NetCopy_PlayDeath(const FRTSNetDeathLook& Look, float LateSeconds) override;

	ABuildingExpansion(FObjectInitializer const& ObjectInitializer);

	virtual void GetAimOffsetPoints(TArray<FVector>& OutLocalOffsets) const override;
	
	virtual void PropagateNewTargetPreference(const ETargetPreference TargetPreference) override;
	ETargetPreference GetTargetPreference()const;
		

	// Called when the construction finished.
	FOnBxpConstructed OnBxpConstructed;
	// Called when the Bxp starts packing up.
	FOnBxpPackingUp OnBxpPackingUp;
	// Called when the Bxp starts packing up.
	FOnBxpCancelledPackingUp OnBxpCancelPackingUp;

	/**
	 * Opt-in baked VAT construction (built by Source/Tools/NomadicDeploy in its expansion mode): when set, construction,
	 * unpacking and pack-up play this deploy with its smoke screen instead of the construction material animation.
	 * Leave empty to keep the construction material animation. Field defenses play it along the construction queue.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "DeployAnimation")
	TObjectPtr<UNomadicDeployAnimationData> DeployAnimationData;

	// Added to this expansion's behaviour component when its construction finishes (its turrets and weapons stand by
	// then), e.g. the MG tower's range boost. Never added twice.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Behaviours")
	TArray<TSubclassOf<UBehaviour>> BehavioursWhenBuilt;

	/**
	 * Soviet walls (2026-12-21): the player's expansion carries the team colour in custom primitive data 4-7, where
	 * MF_TeamColor_WallStripe paints a stripe low on the wall. Off by default, because only expansions whose materials
	 * are made for it should get the colour. Follows owner changes. See Docs/Rendering/TeamColorShaders.md.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "TeamColor")
	bool bShowPlayerTeamColor = false;

	/**
	 * @brief Initializes the building expansion with necessary status. 
	 * @param NewOwner The owner of the building expansion.
	 * @param NewStatus The status of the building expansion.
	 * @pre The expansion was spawned async and the owner is set.
	 */
	void OnBuildingExpansionCreatedByOwner(const TScriptInterface<IBuildingExpansionOwner>& NewOwner, EBuildingExpansionStatus NewStatus);

	inline EBuildingExpansionType GetBuildingExpansionType() const { return M_BuildingExpansionType; };
	inline EBuildingExpansionStatus GetBuildingExpansionStatus() const { return M_StatusBuildingExpansion; };

	/**
	 * @brief Whether the expansion stands finished at its spot, so it may count towards tech unlocks.
	 * Placed-in-level and spawned-finished expansions keep their initial status and count as standing.
	 * @return False while looking for placement, being built, unpacking, packed up or looking to unpack.
	 */
	bool GetIsStanding() const;

	/** @brief Keeps components inactive through BeginPlay until staged construction starts. */
	void PrepareForStandaloneConstruction();

	inline TScriptInterface<IBuildingExpansionOwner> GetBuildingExpansionOwner() const { return M_Owner; }

	UStaticMeshComponent* GetBuildingMeshComponent() const { return BuildingMeshComponent; }

	/** @return The field defense queue of a built supply crane; null for every other expansion. */
	virtual UTrainerComponent* GetTrainerComponent() override { return M_FieldDefenseTrainer; }

	/**
	 * Unhides the building expansion and sets the location.
	 * @param Location The location to start the construction.
	 * @param Rotation The rotation of the building expansion.
	 * @param AttachedToSocketName The socket name this bxp is attached to. Should only be populated
	 * if the bxp is of construction type attached to socket.
	 * @note Either sets status to BXS_BeingBuild or BXS_BeingUnpacked.
	 */
	void StartExpansionConstructionAtLocation(
		const FVector& Location,
		const FRotator& Rotation,
		const FName& AttachedToSocketName);

	/**
	 * @brief A new expansion the player placed: built like StartExpansionConstructionAtLocation, but it pays its cost
	 * per construction second instead of at placement, the way a field defense queue item does. It stalls (and shows
	 * the "Not Enough" text) while the player is short, and the expansions of one owner build one at a time in the
	 * order they were placed.
	 * @param Location The location to start the construction.
	 * @param Rotation The rotation of the building expansion.
	 * @param AttachedToSocketName The socket this bxp is attached to; only for socket construction.
	 * @param ResourceManager The paying player's resources.
	 */
	void StartPaidExpansionConstructionAtLocation(
		const FVector& Location,
		const FRotator& Rotation,
		const FName& AttachedToSocketName,
		UPlayerResourceManager* ResourceManager);

	/** @return Whether this expansion pays while it is built and is not finished yet. */
	bool GetIsUnfinishedPaidConstruction() const;

	/** @return What this unfinished expansion has paid so far; a cancelled construction refunds this. */
	const TMap<ERTSResourceType, int32>& GetPaidConstructionCost() const { return M_PaidConstruction.GetPaidCost(); }

	/** @return Whether this expansion pays while it is built and was placed before the given queue order. */
	bool GetIsPaidConstructionAhead(const int64 QueueOrder) const;

#if RTS_WITH_MAP_TESTS
	/** @return Map tests: how much of a paid construction is paid for, 0..1; -1 when it does not pay while built. */
	float MapTest_GetPaidConstructionFraction() const;
#endif

	/**
	 * @brief Field defenses: builds this expansion at a spot the player planned from a trainer's queue. Unlike a
	 * regular expansion it has no expansion owner, and the queue item drives its progress through
	 * SyncFieldDefenseConstructionProgress instead of a construction timer.
	 * @param Location Where the planned preview stood.
	 * @param Rotation The rotation the player gave the preview.
	 */
	void StartFieldDefenseConstruction(const FVector& Location, const FRotator& Rotation);

	/**
	 * @brief Field defenses take up exactly the grid tiles the player planned, built or not: these tiles replace the
	 * meshes' collision (pit rim, gun barrel) as what this expansion reserves for building placement.
	 * @param TileCenters World XY centres of the planned footprint tiles.
	 * @param TileStep Centre-to-centre distance of the grid tiles.
	 * @param CenterHeight The world height around which the tiles are reserved.
	 */
	void ReservePlacementTiles(const TArray<FVector2D>& TileCenters, const float TileStep, const float CenterHeight);

#if RTS_WITH_MAP_TESTS
	const TArray<TObjectPtr<UBoxComponent>>& MapTest_GetPlacementTileBlockers() const { return M_PlacementTileBlockers; }
#endif

	/**
	 * @brief Keeps the progress bar and the construction animation at the progress of the queue item that builds
	 * this field defense, also while that queue is paused.
	 * @param TotalConstructionTime The training time of the queue item.
	 * @param ElapsedConstructionTime How much of that time the queue item has trained.
	 * @param bIsPaused Whether the queue is paused, for instance by insufficient resources.
	 */
	void SyncFieldDefenseConstructionProgress(
		const float TotalConstructionTime,
		const float ElapsedConstructionTime,
		const bool bIsPaused);

	/** @brief Completes a field defense once the queue item that builds it has finished training. */
	void FinishFieldDefenseConstruction();

	inline bool GetIsFieldDefense() const { return bM_IsFieldDefense; }

	/** @brief What the player paid for this field defense (its queue item's total); a sale refunds a share of it. */
	void SetPaidFieldDefenseCost(const TMap<ERTSResourceType, int32>& PaidCost) { M_PaidFieldDefenseCost = PaidCost; }

	/** @return What the player paid for this field defense; empty when it was not built from a queue item. */
	const TMap<ERTSResourceType, int32>& GetPaidFieldDefenseCost() const { return M_PaidFieldDefenseCost; }

	/** @return The storage this expansion adds to a drop off; it leaves with the expansion. */
	const TMap<ERTSResourceType, int32>& GetExtraResourceStorage() const { return M_ExtraResourceStorage; }

	/** @return The drop off that holds this expansion's extra storage, or null when none was applied. */
	UResourceDropOff* GetExtraStorageDropOff() const { return M_ExtraStorageDropOff.Get(); }

#if RTS_WITH_MAP_TESTS
	/** @return Map tests: how much construction time the progress bar shows as done; negative without a bar. */
	float MapTest_GetConstructionBarElapsedTime() const;
#endif

	/**
	 * @brief Starts building expansion animation.
	 * @param TotalTime How long until the animation must be complete
	 * @post The building mesh materials are cached.
	 */
	void StartPackUpBuildingExpansion(const float TotalTime);

	/**
	 * @brief Called when the owner cancels packing. This will restart the building expansion construction if the
	 * bxp was not completely constructed before packing.
	 */
	void CancelPackUpBuildingExpansion();

	/**
	 * @brief Sets status to packedUp and destroys this bxp!
	 */
	void FinishPackUpExpansion();

	inline EBuildingExpansionStatus GetStatus() const { return M_StatusBuildingExpansion; }
	TArray<UWeaponState*> GetAllWeapons() const;
	TArray<ACPPTurretsMaster*> GetTurrets() const;
	ACPPTurretsMaster* NetMountAt(int32 Index) const;

	// IExperienceInterface: only fighting expansions are worth experience; null without veterancy.
	virtual int32 GetExperienceWorth() const override;
	virtual URTSExperienceComp* GetExperienceComponent() const override { return M_ExperienceComponent; }
	// Test hook (-DefenseVeterancyTest): a kill by this expansion's own weapons, as its turrets report one.
	void Test_OnOwnWeaponKilledActor(AActor* KilledActor) { OnOwnWeaponKilledActor_GainExperience(KilledActor); }

	// ----------------------------- Networked match: the copy a client shows (BuildingExpansionNetCopy.cpp) ------
	/** @brief Host: what a client's copy of this expansion has to show now. Reads only. */
	void NetCopy_ReadLook(FBxpNetCopyLook& OutLook) const;
	/**
	 * @brief Client, on a host-driven copy only: shows the look the host told. Meshes, materials, the deploy
	 * animation, attachments and the rank only: no owner is told, nothing is paid, no bonus is given or taken.
	 */
	void NetCopy_ApplyLook(const FBxpNetCopyLook& Look);
	/** @brief Keep the owner's slot and socket paired with this runtime actor across baseline and delta updates. */
	void NetCopy_ReadHQSlot(TArray<uint8>& OutExtra) const;
	/** @return False while the owning building or its mesh is still arriving. */
	bool NetCopy_ApplyHQSlot(const TArray<uint8>& Extra);
	void NetCopy_ClearHQSlot();
	/** @brief Client: takes down what NetCopy_ApplyLook put up, before the copy is destroyed. */
	void NetCopy_PrepareRemoval();
	/** @return Whether the actor is one of the attachments this expansion spawned for itself; a copy spawns its own. */
	bool NetCopy_GetIsBuildingAttachment(const AActor& Actor) const;
	
protected:

	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void AddAdditionalHealth(const float AddedHp, const float AddedDamageReduction) const;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="AimOffset")
	TArray<FVector> AimOffsetPoints = {
		FVector(0, 0, 100), FVector(-50, 0, 100),
		FVector(0, 25, 100), FVector(0, -25, 100)
	};

	UFUNCTION(BlueprintCallable,NotBlueprintable)
	void SetupCollisionHitByEnemy(TArray<UPrimitiveComponent*> Primitives);
	
	UFUNCTION(BlueprintImplementableEvent)
	void BP_PostInit_SetupRTSSubtype();
	
	UPROPERTY(VisibleDefaultsOnly, BlueprintReadOnly, Category="Reference")
	UBehaviourComp* BehaviourComponent;
	
	bool GetIsValidBehaviourComponent() const;
	virtual void CheckForUpgrades();

	
	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void VerticalDestruction(
		const FRTSVerticalCollapseSettings& CollapseSettings,
		const FCollapseFX& CollapseFX);


	// for auxillary components that may be part of the building expansion.
	// NOTE: the main building mesh has collision set automatically with init function do not provide that mesh here!.
	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void SetupComponentCollisions(TArray<UMeshComponent*> MeshComponents,
	                              TArray<UGeometryCollectionComponent*> GeometryComponents, bool bStaticMeshesAffectNavMesh = false) const;

	
	UFUNCTION(BlueprintImplementableEvent)
	void BP_OnVerticalDestructionComplete();
	
	virtual void BeginDestroy() override;
	// Called when the game starts or when spawned
	virtual void BeginPlay() override;
	virtual void PostInitializeComponents() override;

	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	virtual void UnitDies(const ERTSDeathType DeathType) override;

	/**
	 * @brief Runs the Blueprint health handler, then keeps the building mesh and its slot materials when the expansion
	 * has procedural wall holes: older health graphs still swap to _At66/_At50/_At33 meshes or damaged materials on the
	 * notify levels (and play their explosions there); a swap would wipe the holes, so mesh and materials are put back.
	 */
	virtual void OnHealthChanged(const EHealthLevel PercentageLeft, const bool bIsHealing) override;

	/**
	 * @brief Destroy the bxp and spawn actors around the location.
	 * @param SpawnParams Defines what actors to spawn and where.
	 * @param CollapseFX Optional FX to play.
	 */
	virtual void DestroyAndSpawnActors(
		const FDestroySpawnActorsParameters& SpawnParams,
		FCollapseFX CollapseFX) override final;

	// DestroyAndSpawnActors leaves these classes out of whatever the death graph spawns, e.g. loot piles that would
	// block player buildings on the ruin (Rus barracks / cooling towers, 2026-11-18).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Death")
	TArray<TSoftClassPtr<AActor>> DeathSpawnClassesToSkip;

	// When above 0, overrides VfxLifetime of every CollapseFX the death graph passes in (VerticalDestruction,
	// CollapseMesh, DestroyAndSpawnActors). Soviet fuel tanks, megaphones and the container hut die with the looping
	// NS_Fire_Tank, which never ends on its own (8 s, 2026-11-22).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Death")
	float DeathVfxLifetime = 0.f;

	UFUNCTION(BlueprintImplementableEvent)
	void BP_OnUnitDies();

	/** @return True when the Blueprint implements BP_OnUnitDies; pits then die by it instead of the PitDefense sink. */
	bool GetHasBlueprintDeath() const;

	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void DisableAllWeapons();

	
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="SceneManipulation")
	void CollapseMesh(
		UGeometryCollectionComponent* GeoCollapseComp,
		TSoftObjectPtr<UGeometryCollection> GeoCollection,
		UMeshComponent* MeshToCollapse,
		FCollapseDuration CollapseDuration,
		FCollapseForce CollapseForce,
		FCollapseFX CollapseFX
	);

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="SceneManipulation")
	void CollapseMeshWithSwapping(
		FSwapToDestroyedMesh CollapseParameters,
		const bool bNoLongerBlockWeaponsPostCollapse = false,
		UNiagaraSystem* AttachSystem = nullptr,
		USoundCue* AttachSound = nullptr,
		const FVector AttachOffset = FVector::ZeroVector);

	/**
         * Setup all properties for the building expansion.
	 * @param NewConstructionMesh The mesh used during construction for animating.
	 * @param NewBuildingMesh The complete (high poly) mesh of the building.
	 * @param NewProgressBar The progress bar widget used to show the building progress.
	 * @param SmokeSystems The smoke systems used for the building expansion.
	 * @param NewAmountSmokes The amount of smoke systems used for the building expansion per material application.
	 * @param NewSmokeRadius The radius of the smoke systems used for the building expansion.
	 * @param NewConstructionAnimationMaterial The material used for the construction animation.
	 * @param NewBuildingExpansionType The type of building expansion.
	 * @param NewBuildingAttachments The attachments to spawn on the building expansion.
	 * @param bLetBuildingMeshAffectNavMesh
	 */
        UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "ReferenceCasts", meta = (BlueprintProtected = "true"))
        void InitBuildingExpansion(
		UStaticMesh* NewConstructionMesh,
		UStaticMesh* NewBuildingMesh,
		UTimeProgressBarWidget* NewProgressBar,
		TArray<UNiagaraSystem*> SmokeSystems,
		const int NewAmountSmokes,
		const float NewSmokeRadius,
		UMaterialInstance* NewConstructionAnimationMaterial,
		EBuildingExpansionType NewBuildingExpansionType,
		TArray<FBuildingAttachment> NewBuildingAttachments, const bool bIsStandAlone = false, const bool bLetBuildingMeshAffectNavMesh = false
	);

	UPROPERTY(VisibleDefaultsOnly, BlueprintReadOnly, Category = "Component")
	UStaticMeshComponent* BuildingMeshComponent;

	// To notify blueprint of construction state.
	UFUNCTION(BlueprintImplementableEvent, Category = "BuildingExpansion")
	void BP_OnStartBxpConstruction();

	// To notify blueprint of construction state.
	UFUNCTION(BlueprintImplementableEvent, Category = "BuildingExpansion")
	void BP_OnFinishedExpansionConstruction();

	// A weapon pit or bunker reached a veterancy level (0 = first promotion), after its rank icon and camo changed.
	UFUNCTION(BlueprintImplementableEvent, Category = "Veterancy")
	void BP_OnBxpLevelUp(const int32 Level);

	UFUNCTION(BlueprintImplementableEvent, Category = "BuildingExpansion")
	void BP_OnStartPackUpBxp();

	UFUNCTION(BlueprintImplementableEvent, Category = "BuildingExpansion")
	void BP_OnCancelledPackUpBxp();
	
	UFUNCTION(BlueprintImplementableEvent, Category = "BuildingExpansion")
	void BP_OnFinishedPackupBxp();

	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="Turrets")
	void SetTurretsToAutoEngage();

	UPROPERTY(BlueprintReadOnly, Category="ReferenceCasts")
	UCargo* CargoComponent;	

	/** @brief Adds the provided turret to the array keeping track of all turrets on this bxp. */
	UFUNCTION(BlueprintCallable)
	 void SetupTurret(ACPPTurretsMaster* NewTurret);

	void RemoveTurret(ACPPTurretsMaster* TurretToRemove);

	
	/** @brief Adds the provided HullWeapon to the array keeping track of all HullWeapons on this bxp. */
	UFUNCTION(BlueprintCallable)
	inline void SetupHullWeapon(UHullWeaponComponent* NewHullWeapon) { HullWeapons.Add(NewHullWeapon); }

	// Turret owner interface functions
	virtual void OnTurretInRange(ACPPTurretsMaster* CallingTurret) override final;
	virtual void OnTurretOutOfRange(const FVector TargetLocation, ACPPTurretsMaster* CallingTurret) override final;
	virtual void OnMountedWeaponTargetDestroyed(ACPPTurretsMaster* CallingTurret, UHullWeaponComponent* CallingHullWeapon, AActor* DestroyedActor, const bool
	                                            bWasDestroyedByOwnWeapons) override final;
	virtual void OnFireWeapon(ACPPTurretsMaster* CallingTurret) override;
	virtual void OnProjectileHit(const bool bBounced) override;
	virtual int32 GetOwningPlayer() override final;
	virtual FRotator GetOwnerRotation() const override final;
	/** @return False while placed, built, packed or unpacked: weapons only work on a finished (or level-placed) expansion. */
	virtual bool GetCanMountedWeaponsEngage() const override final;

	// ICommand functions
	virtual void ExecuteAttackCommand(AActor* TargetActor) override final;
	virtual void TerminateAttackCommand() override final;
	virtual void ExecuteAttackGroundCommand(const FVector GroundLocation) override final;
	virtual void TerminateAttackGroundCommand() override final;
	virtual void ExecuteAttachedWeaponAbilityCommand(const FVector TargetLocation,
	                                                 const EAttachWeaponAbilitySubType AttachedWeaponAbilityType) override final;
	virtual void TerminateAttachedWeaponAbilityCommand(const EAttachWeaponAbilitySubType AttachedWeaponAbilityType) override final;
	virtual void ExecuteTurretSwapCommand(const ETurretSwapAbility TurretSwapAbilityType) override final;
	virtual void TerminateTurretSwapCommand(const ETurretSwapAbility TurretSwapAbilityType) override final;
	virtual void NoQueue_ExecuteSetResourceConversionEnabled(const bool bEnabled) override final;

	UFUNCTION(BlueprintImplementableEvent, Category="Commands")
	void BP_ExecuteTurretSwapCommand(const ETurretSwapAbility TurretSwapAbilityType);

	UFUNCTION(BlueprintImplementableEvent, Category="Commands")
	void BP_TerminateTurretSwapCommand(const ETurretSwapAbility TurretSwapAbilityType);

	/** @brief Reacts when this expansion's resource converter enters its active state. */
	UFUNCTION(BlueprintImplementableEvent, Category="Resource Conversion")
	void BP_OnResourceConversionStarted();

	/** @brief Reacts when this expansion's active resource converter is stopped. */
	UFUNCTION(BlueprintImplementableEvent, Category="Resource Conversion")
	void BP_OnResourceConversionStopped();

private:

	UFUNCTION()
	void OnVerticalDestructionComplete();

	// ----------------------------- Field defense queue (ITrainer) --------------------------

	// Created when a field defense builder finishes construction; the HQ's field defense tabs, see
	// UTrainingLayoutSubsystem::BuildFieldDefenseSubSectionsOfHeadquarters.
	UPROPERTY()
	TObjectPtr<UTrainerComponent> M_FieldDefenseTrainer;

	/** @brief Gives a built field defense builder of the human player its own queue; once, on finished construction. */
	void InitFieldDefenseTrainer();

	// The queue builds pits at their planned spots, so the expansion itself has nothing to show or reserve.
	virtual void OnTrainingItemAddedToQueue(const FTrainingOption& AddedOption) override {}
	virtual void OnTrainingProgressStartedOrResumed(const FTrainingOption& StartedOption) override {}
	virtual void OnTrainingCancelled(const FTrainingOption& CancelledOption, const bool bRemovedActiveItem) override {}
	virtual void OnTrainingComplete(const FTrainingOption& CompletedOption, AActor* TrainedUnit) override {}

	void PlayExpansionDeath();

	/**
	 * @brief Takes the expansion out of the game unit manager's lists and subtype counters (target search, global
	 * abilities that need an expansion type, missions) when it dies or is destroyed; safe to call twice.
	 */
	void DeregisterFromGameUnitManager() const;

	/** @return A copy of CollapseFX that carries DeathVfxLifetime when this class sets one. */
	FCollapseFX GetCollapseFXWithDeathVfxLifetime(const FCollapseFX& CollapseFX) const;

	FBxpData GetBxpData(const EBuildingExpansionType BxpSubType, ABuildingExpansion* BxpRequesting) const;

	UPROPERTY()
	UBuildingExpansionEnergyComponent* M_BuildingExpansionEnergyComponent;

	bool GetHasValidEnergyComponent() const;

	void OnInit_FindEnergyComponent(const int32 MyEnergy);
	void PostInit_GetCargoComponent();
	// Important: no rts error report as not all bxps are expected to have cargo!
	bool GetHasValidCargoComponent()const;

	void DisableCargoComponent()const;

	// Turrets mounted on this building expansion.
	UPROPERTY()
	TArray<TWeakObjectPtr<ACPPTurretsMaster>> M_TTurrets;

	// The Hull Weapons mounted on this bxp.
	UPROPERTY()
	TArray<UHullWeaponComponent*> HullWeapons;

	bool GetIsValidHullWeapon(const UHullWeaponComponent* HullWeapon) const;

	// The mesh used during construction for animating.
	UPROPERTY()
	UStaticMesh* M_ConstructionMesh;

	// The complete (high poly) mesh of the building.
	UPROPERTY()
	UStaticMesh* M_BuildingMesh;

	// The materials authored on the mesh component when the building mesh is the component's own mesh; finishing
	// construction puts them back so a constructed building looks like a level-placed one (empty: mesh defaults).
	UPROPERTY()
	TArray<TObjectPtr<UMaterialInterface>> M_AuthoredBuildingMaterials;

	// The progress bar widget used to show the building progress.
	UPROPERTY()
	TWeakObjectPtr<UTimeProgressBarWidget> M_ProgressBarWidget;

	float M_BuildingTime;

	UPROPERTY()
	TArray<UNiagaraSystem*> M_SmokeSystems;

	int M_AmountSmokes;
	float M_SmokeRadius;

	// The material applied to the expansion for construction animation.
	UPROPERTY()
	UMaterialInstance* M_ConstructionAnimationMaterial;

	// We use the interface to talk to the bxp component.
	UPROPERTY()
	TScriptInterface<IBuildingExpansionOwner> M_Owner;

	EBuildingExpansionType M_BuildingExpansionType;

	EBuildingExpansionStatus M_StatusBuildingExpansion;

	UPROPERTY()
	FTimerHandle M_BuildingTimerHandle;

	UPROPERTY()
	TArray<FBuildingAttachment> M_BuildingAttachments;

	UPROPERTY()
	TArray<TWeakObjectPtr<AActor>> M_SpawnedAttachments;

	// Storage this expansion adds to its owner's drop off while it is built (FBxpData::ExtraResourceStorage).
	TMap<ERTSResourceType, int32> M_ExtraResourceStorage;

	// The drop off holding the extra storage. Set only while the storage is applied (an unset pointer is the normal
	// state, not an error), so the storage is taken back exactly once.
	UPROPERTY()
	TWeakObjectPtr<UResourceDropOff> M_ExtraStorageDropOff;

	void ApplyExtraResourceStorage();
	void RemoveExtraResourceStorage();
	UResourceDropOff* GetOwnerResourceDropOff() const;

	// The fraction of their price the player's field defenses cost while this expansion is built
	// (FBxpData::FieldDefenseCostMlt; 1 = no effect).
	float M_FieldDefenseCostMlt = 1.f;

	// Set while the discount is registered with the game state, so it is taken back exactly once.
	bool bM_IsFieldDefenseDiscountRegistered = false;

	void ApplyFieldDefenseDiscount();
	void RemoveFieldDefenseDiscount();

	// The fraction of their cooldown the player's commander abilities take to recharge while this expansion is built
	// (FBxpData::GlobalAbilityCooldownMlt; 1 = no effect).
	float M_GlobalAbilityCooldownMlt = 1.f;

	// Set while the cooldown bonus is registered with the player's global abilities manager, so it is taken back once.
	int32 M_CooldownBonusOwner = INDEX_NONE;

	void ApplyGlobalAbilityCooldownBonus();
	void RemoveGlobalAbilityCooldownBonus();

	// The fraction of their reload time the owner's Panzerwerfers take while this expansion is built
	// (FBxpData::PanzerwerferReloadMlt; 1 = no effect).
	float M_PanzerwerferReloadMlt = 1.f;

	// Set while this expansion is a source in UPanzerwerferReloadBonusSubsystem, so it is taken back exactly once.
	bool bM_IsPanzerwerferReloadBonusRegistered = false;

	void ApplyPanzerwerferReloadBonus();
	void RemovePanzerwerferReloadBonus();

	// Whether tanks the owning building trains while this expansion is built get add-on skirts
	// (FBxpData::bTrainedTanksGetSchuerzen).
	bool bM_TrainedTanksGetSchuerzen = false;

	// Set while this expansion is a source in USchuerzenRackBonusSubsystem, so it is taken back exactly once.
	bool bM_IsSchuerzenRackBonusRegistered = false;

	void ApplySchuerzenRackBonus();
	void RemoveSchuerzenRackBonus();
	/** @return The actor of the building this expansion stands on (the nomadic building), or null. */
	AActor* GetBuildingExpansionOwnerActor() const;

	// Looping rigid-piece VAT meshes (components tagged VatLoop): shown while built, hidden during construction and
	// pack-up, frozen on death.
	UPROPERTY()
	FBxpVatLoopMeshes M_VatLoopMeshes;

	// Optional procedural crane (the supply crane): its moving parts follow the same states as the VAT loop meshes and
	// it works while this expansion's field defense queue counts down. Null on every expansion without one.
	UPROPERTY()
	TObjectPtr<UBxpCraneRigComponent> M_CraneRig;

	// Optional skeletal crane (the Soviet construction crane): same states as the crane rig; whoever gives it work calls
	// UBxpAnimatedCraneComponent::SetWorking. Null on every expansion without one.
	UPROPERTY()
	TObjectPtr<UBxpAnimatedCraneComponent> M_AnimatedCrane;

	// The built mesh without the moving crane parts, from the crane rig or the animated crane; null without a crane.
	UStaticMesh* GetCraneBuiltBuildingMesh() const;

	void CraneRig_Init();
	void CraneRig_ShowAtRest() const;
	void CraneRig_HideAtRest() const;
	void CraneRig_Freeze() const;

	void OnFinishedExpansionConstruction();

	// Goes through the attachments array and spanws the actors at the sockets.
	void SpawnBuildingAttachments();

	// Destroys all spawned attachments.
	void DestroyBuildingAttachments();

	/**
	 * @brief Sets the status of the building expansion and propagates the status to the owner.
	 * Will also update game UI if needed.
	 * @param NewStatus The new status of the building expansion.
	 */
	void SetStatusAndPropagateToOwner(const EBuildingExpansionStatus NewStatus);

	void OnNewConstructionLocationPropagateStatus(
		const EBuildingExpansionStatus NewStatus,
		const FRotator& NewRotation,
		const FName& NewSocketName);


	// Cache for original materials of the building mesh
	// Always empty by calling ResetCachedMaterials as the index also needs to be reset!
	UPROPERTY()
	TArray<UMaterialInterface*> M_CachedOriginalMaterials;

	// Timer handle for reapplying materials
	FTimerHandle MaterialReapplyTimerHandle;

	// The current material index to reapply a material to.
	UPROPERTY()
	int32 M_MaterialIndex;

	// Keeps track of how much time has elapsed when the construction was interrupted by packing up the owner.
	// Is set to zero upon completion of the construction.
	float M_TimeElapsedWhenConstructionCancelled;

	// To save original materials of the building mesh.
	void CacheOriginalMaterials();

	// Set all materials on the construction mesh to the construction material.
	void ApplyConstructionMaterial() const;

	// Called by timer to reapply original materials one by one.
	void ApplyCachedMaterials();

	// To stop reapplying materials and finish building.
	void FinishReapplyingMaterials();

	// Also resets the class-global material index in addition to the dynamic cache array.
	void ResetCachedMaterials();

	/**
	 * Creates random smoke systems in the radius of the building expansion.
	 * @param AmountSystemsToSpawn 
	 */
	void CreateSmokeSystems(const int AmountSystemsToSpawn) const;

	void CreateRandomSmokeSystemAtTransform(const FTransform Transform) const;

	/**
	 * @brief Will cache the building materials, apply construction materials to all slots
	 * and start the construction animation
	 * @param BuildingTime The time it takes for the animation to complete.
	 * @param bCacheOriginalMaterials Always leave this at true, unless we cancelled packing up after cancelling construction.
	 * @post Will eventually call OnFinishedExpansionConstruction if the status is set to beingbuild.
	 */
	void StartConstructionAnimation(
		const float BuildingTime,
		const bool bCacheOriginalMaterials = true);

	/**
	 * @brief Start the procedural mesh animation over all material slots.
	 * @param Interval In seconds, how long between animating each slot.
	 * @param bStartAtMaterialZero If true, the first material slot will be animated first for a regular bottom up animation
	 * if false, we start with the last material slot for a top down animation (when packing up).
	 * @post Calls On finished construction if the status indicates this was a construction animation.
	 * Otherwise we wait for the owner to finalise packing up all expansions.
	 */
	void StartAnimationTimer(const float Interval, const bool bStartAtMaterialZero);

	// The actor specifically targeted by this bxp.
	UPROPERTY()
	AActor* M_TargetActor;

	// Whether this bxp is a stand alone building that has no owner.
	bool bM_IsStandAlone;

	// Set when a trainer's field defense queue item builds this bxp; such a bxp has no expansion owner and its
	// construction progress comes from the queue item instead of the material reapply timer.
	bool bM_IsFieldDefense = false;

	// A field defense's planned footprint tiles, one box per row run; while set, only these boxes count for placement.
	UPROPERTY()
	TArray<TObjectPtr<UBoxComponent>> M_PlacementTileBlockers;

	// The queue item's total when this field defense was built; the sell price is based on what was really paid
	// (a Requisition Office discount may have ended since).
	UPROPERTY()
	TMap<ERTSResourceType, int32> M_PaidFieldDefenseCost;

	// ---------------- Paid construction (new expansions pay per construction second) ----------------
	UPROPERTY()
	FBxpPaidConstruction M_PaidConstruction;

	// Pays the next construction second, once per second.
	FTimerHandle M_PaidConstructionTimerHandle;

	// The red "Not Enough <Resource>!" text over this expansion while the payments stall.
	FInsufficientResourceText M_PaidConstructionShortfallText;

	// Pays the next second when it is this expansion's turn; stalls and shows the shortfall text when short.
	void PaidConstruction_Tick();

	// @return Whether no earlier placed expansion of the same owner still has payments to make.
	bool PaidConstruction_GetIsTurn() const;

	// Moves the progress bar and the construction animation (materials or VAT deploy) to the paid progress.
	void PaidConstruction_SyncProgress(const bool bIsPaused);

	// The last second is paid: material constructions finish now, a VAT deploy finishes when it reaches the end.
	void PaidConstruction_OnFullyPaid();

	/**
	 * @brief A pack-up that ends before the construction was paid off does not leave a packed expansion (it would
	 * unpack for free): the payments are refunded and the slot is freed.
	 * @return True when this expansion was such a construction and is now destroyed.
	 */
	bool PaidConstruction_TryRefundOnPackUpFinished();

	// The placement common to every new or unpacked construction: status, transform, construction mesh, nav.
	void PlaceForConstruction(const FVector& Location, const FRotator& Rotation, const FName& AttachedToSocketName);

	/**
	 * @brief Puts the cached original materials back on the first slots, the field defense version of the
	 * timed construction animation.
	 * @param MaterialCount How many slots, counted from slot zero, show their original material afterwards.
	 */
	void RevealCachedMaterialsUpTo(const int32 MaterialCount);

	void OnBxpStandAlone();

	void SetAllTurretsDisabled();

	// Blueprints arm their turrets in BeginPlay, before construction starts; entering an unfinished status disarms them.
	void DisableWeaponsIfUnfinished();

	void SetMeshToBuildingMesh();
	void SetMeshToConstructionMesh();

	/**
	 * @brief Checks the provided world paramter for validity.
	 * @param World The world to check. 
	 * @param FunctionName At what function we call for this check.
	 * @return true if the world is valid.
	 */
	bool EnsureWorldIsValid(const UWorld* World, const FString& FunctionName) const;

	/**
	 * 
	 * @param TargetActor The main target actor for this building expansion. 
	 * @param KilledActor The actor killed by the turret of the building expansion.
	 * @return 
	 */
	bool DidKillTargetActorOrTargetNoLongerValid(AActor* TargetActor, AActor* KilledActor);

	bool GetIsValidBuildingMeshComponent() const;
	bool GetIsValidProgressBarWidget() const;
	bool GetIsValidConstructionMesh() const;
	bool GetIsValidBuildingMesh() const;
	bool GetIsValidConstructionAnimationMaterial() const;

	void StartFinishMaterialsTimer(const float TotalTime);

	void OnTurretTargetDestroyed(ACPPTurretsMaster* CallingTurret, AActor* DestroyedActor);
	void OnHullWeaponKilledActor(UHullWeaponComponent* CallingHullWeapon, AActor* DestroyedActor);

	void OnInitBuildingExpansion_SetupCollision(const bool bLetBuildingComponentAffectNavmesh) const;
	void OnInit_CacheAuthoredBuildingMaterials();
	void PostInit_SetupAbilitiesAndConverter();
	void PostInit_SetupAbilities();
#if RTS_WITH_MAP_TESTS
	void MapTest_CheckGuestExpansionAbilities();
#endif
	EBuildingExpansionResourceConversionState GetSavedResourceConversionState() const;
	void SetSavedResourceConversionState(EBuildingExpansionResourceConversionState ResourceConversionState) const;

	void DebugDisplayMessage(const FString& Message) const;

	void AttemptAttachSpawnSystem(const FSwapToDestroyedMesh& CollapseParameters, UNiagaraSystem* AttachSystem);

	// ---------------- VAT deploy (DeployAnimationData) ----------------
	// Created in game worlds only when DeployAnimationData is set, so expansions without it carry no extra components.
	UPROPERTY()
	TObjectPtr<UNomadicDeployAnimationComponent> M_DeployAnimationComponent;

	// Shows the VAT deploy mesh while the expansion builds or packs up; the building mesh is hidden meanwhile.
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> M_DeployMeshComponent;

	// Removes the building attachments shortly after a pack-up starts, under the deploy's cover smoke.
	FTimerHandle M_PackUpAttachmentRemovalTimerHandle;

	// Set when a pack-up interrupted the construction; a cancelled pack-up then resumes the construction.
	bool bM_DeployPackUpInterruptedConstruction = false;

	void PostInit_CreateDeployAnimation();

	// Whether construction and pack-up play the VAT deploy instead of the construction material animation.
	bool GetUsesDeployAnimation() const;

	/**
	 * @brief Plays the deploy toward the built expansion and runs the progress bar along with it.
	 * @param StartProgress 0 for a new construction; the shown progress when a cancelled pack-up resumes it.
	 */
	void StartDeployAnimationConstruction(const float StartProgress);

	void StartDeployAnimationPackUp(const float TotalTime);
	void CancelDeployAnimationPackUp();
	void OnDeployAnimationConstructionFinished();
	void OnDeployAnimationPackUpFinished();

	// Death mid-animation: the collapse needs the real (building) mesh component visible.
	void StopDeployAnimationForDeath();

	void AddBehavioursWhenBuilt();

	// Field defenses (MG tower): the deploy follows the construction queue's progress instead of a timer; they never
	// pack up, so GetUsesDeployAnimation stays false for them.
	bool GetFieldDefenseUsesDeployAnimation() const;
	void StartFieldDefenseDeployAnimation();

	/**
	 * @brief Lets the field defense deploy play on to where the queue will be shortly, or holds it while paused, so it
	 * moves smoothly between the queue's once-a-second syncs.
	 * @param ConstructionProgress The queue's progress 0..1.
	 * @param TotalConstructionTime Seconds the whole construction takes.
	 * @param bIsPaused Holds the deploy at its shown progress when true.
	 */
	void SyncFieldDefenseDeployAnimation(const float ConstructionProgress, const float TotalConstructionTime,
	                                     const bool bIsPaused);

	// The deploy reached its end before the queue finished: the building mesh shows until the queue completes it.
	void OnFieldDefenseDeployReachedEnd();
	void FinishFieldDefenseDeployAnimation();

	// Built expansions: delays the attachment removal and BP_OnStartPackUpBxp (which hides turrets / extra meshes)
	// until the deploy's cover smoke at progress 1 has built up.
	void ScheduleAttachmentRemovalForPackUp(const float TotalTime);

	void OnPackUpCoverSmokeStands();

	// @return Whether a removal was still pending (the attachments still stand).
	bool CancelPendingAttachmentRemoval();

	// ----------------------------- Veterancy (weapon pits and bunkers) --------------------------
	virtual void OnUnitLevelUp(const int32 Level, const EVeterancyIconSet IconSetUsed) override;

	// Created at runtime and only for fighting expansions, so factories and storage show no experience bar.
	UPROPERTY()
	TObjectPtr<URTSExperienceComp> M_ExperienceComponent;

	void BeginPlay_SetupVeterancy();

	/** @brief With bShowPlayerTeamColor: writes the owner's team colour now and again whenever the owner changes. */
	void BeginPlay_SetupTeamColor();

	/**
	 * @brief Gives a fighting expansion its experience component once: listed defenses at BeginPlay, an unlisted one
	 * that has weapons at its first kill (as a medium defense).
	 * @return Whether the expansion has an initialised experience component afterwards.
	 */
	bool TryEnsureVeterancy();
	bool GetHasAnyWeapon() const;
	// Passes a kill by this expansion's own weapons to its experience component.
	void OnOwnWeaponKilledActor_GainExperience(AActor* KilledActor);
private:
	void NetCopy_ShowUnfinished(const FBxpNetCopyLook& Look, const bool bIsPackUp);
	void NetCopy_ShowBuilt();
	/** @brief Reveals the slots that stand and puffs smoke when their number changes, as the host's construction does. */
	void NetCopy_ShowSlots(const float Progress);
	void NetCopy_SyncBar(const FBxpNetCopyLook& Look) const;
	void NetCopy_ShowLevel(const int32 Level);
	void NetCopy_SetMeshWithItsMaterials(UStaticMesh* Mesh);
	// Client copy only: what NetCopy_ApplyLook showed last. Never touched in a standalone game or on a host.
	EBuildingExpansionStatus M_NetCopyShownStatus = EBuildingExpansionStatus::BXS_NotUnlocked;
	int32 M_NetCopyShownLevel = INDEX_NONE;
	int32 M_NetCopySlotsShown = INDEX_NONE;
	bool bM_NetCopyHasShownStatus = false;
	bool bM_NetCopyShowsUnfinished = false;
	bool bM_NetCopyShowsPackUp = false;
};
