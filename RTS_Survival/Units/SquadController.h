// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "NavigationSystem.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "Engine/StreamableManager.h"
#include "Engine/AssetManager.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/TargetPreference/TargetPreference.h"
#include "RTS_Survival/Interfaces/RTSInterface/RTSUnit.h"
#include "RTS_Survival/RTSComponents/ExperienceComponent/ExperienceInterface/ExperienceInterface.h"
#include "RTS_Survival/RTSComponents/HealthInterface/HealthBarOwner.h"
#include "RTS_Survival/UnitData/ArmorAndResistanceData.h"
#include "RTS_Survival/Units/SquadControllerDataCallback/SquadControllerDataCallback.h"
#include "RTS_Survival/Units/Squads/SquadPathFinding/SquadPathFindingError.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnitPlannedPosition.h"
#include "RTS_Survival/Units/Squads/SquadWeaponSwitch/SquadWeaponSwitch.h"
#include "UObject/ObjectKey.h"
#include "SquadController.generated.h"

enum class ERTSAggroBehaviour :uint8;
enum class EVeterancyIconSet : uint8;
class USquadTargetAcquisition;
class UFowComp;
class USpatialVoiceLinePlayer;
class UBehaviourComp;
class RTS_SURVIVAL_API UFieldConstructionAbilityComponent; 
class UWeaponState;
enum class EWeaponName : uint32;
class USquadHealthComponent;
class UCargo;
class UCargoSquad;
class URTSExperienceComp;
enum class ESquadSubtype : uint8;
class AItemsMaster;
class ASquadUnit;
class UWidgetComponent;
class UGrenadeComponent;
class ACPPController;
class AWeaponPickup;
class UReinforcementPoint;
class UHealthComponent;
class URTSComponent;
class AScavengeableObject;
struct FSquadWeaponSwitch;
class USquadUnitHealthComponent;
class USquadReinforcementComponent;
class UMedicComponent;
enum class EHealAbilityType : uint8;
class USoundBase;
class USoundAttenuation;
class USoundConcurrency;
class ATeamWeapon;
class ATeamWeaponController;
enum class ERTSDeathType : uint8;
class ASquadController;

// Will only start to exe the action once the squad is fully loaded.
/**
 * @brief Keeps a squad from asking for the same walk towards its attack target over and over.
 * A soldier whose target is out of range asks for that walk on every weapon update, three times a second. When
 * the target cannot be reached the walk never starts, and without this the squad would search for a path that
 * does not exist on every one of those updates. Attempts that brought the squad closer are never delayed.
 */
USTRUCT()
struct FSquadRangeClosingGuard
{
	GENERATED_BODY()

	// No new attempt before this time; pushed further out with every attempt that made no progress.
	float NextAttemptWorldSeconds = 0.0f;
	float BackoffSeconds = 0.0f;

	// How far the squad was from the target at the last attempt, and where the target was.
	float DistanceAtLastAttempt = TNumericLimits<float>::Max();
	FVector TargetLocationAtLastAttempt = FVector::ZeroVector;

	// The last attempt found no path for any soldier. Such a target is only tried again after the full wait,
	// or when it has moved a long way.
	bool bLastAttemptSetNobodyWalking = false;
};

USTRUCT()
struct FSquadStartGameAction
{
	GENERATED_BODY()
	FSquadStartGameAction();

	void InitStartGameAction(const EAbilityID InAbilityID,
	                         AActor* InTargetActor,
	                         const FVector& InTargetLocation,
	                         ASquadController* InMySquad);

	void OnUnitDies(UWorld* World);

	EAbilityID StartGameAction;

	UPROPERTY()
	FTimerHandle ActionTimer;

	UPROPERTY()
	AActor* TargetActor = nullptr;

	UPROPERTY()
	FVector TargetLocation = FVector::ZeroVector;

protected:
	UPROPERTY()
	TWeakObjectPtr<ASquadController> M_MySquad = nullptr;

	void TimerIteration();
	bool GetIsValidSquadController() const;
	bool GetIsSquadFullyLoaded() const;
	bool ExecuteStartAbility() const;
};

USTRUCT(BlueprintType)
struct FDamageSquadGameStart
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Squad|GameStart")
	int32 AmountSquadUnitsInstantKill = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Squad|GameStart")
	int32 AmountSquadUnitsPercentageDamage = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Squad|GameStart")
	float PercentageLifeLeft = 0.0f;

	void ApplyStartDamageToSquad(const TArray<ASquadUnit*>& SquadUnits) const;

protected:
	USquadUnitHealthComponent* GetValidSquadUnitHealthComponent(const ASquadUnit* SquadUnit) const;
	void KillSquadUnits(const TArray<ASquadUnit*>& SquadUnits, const int32 UnitsToKill) const;
	void DamageUnitsToPercentage(const TArray<ASquadUnit*>& SquadUnits, const int32 UnitsToDamage, int32 InstantKilledUnits) const;
};
// Work around to set the spawn location for the squad from the trainer.
USTRUCT()
struct FSquadSpawnLocation
{
	GENERATED_BODY()

	bool bIsSetByTrainer = false;

	FVector SpawnLocation = FVector::ZeroVector;
	
};

DECLARE_MULTICAST_DELEGATE(FOnWeaponPickup);
DECLARE_MULTICAST_DELEGATE_OneParam(FOnSquadFullyLoaded, ASquadController*);
// Fired after a reinforced squad re-applied its data values to every soldier (new soldiers included).
DECLARE_MULTICAST_DELEGATE(FOnSquadReinforcementDataApplied);

// A soldier's weapon killed something, whether or not it was what he aimed at. Host and single player only.
DECLARE_MULTICAST_DELEGATE_OneParam(FOnSquadWeaponKill, AActor* /*KilledActor*/);

USTRUCT()
struct FTargetPickupItemState
{
	GENERATED_BODY()

	FTargetPickupItemState();

	void Reset()
	{
		M_TargetPickupItem = nullptr;
		bIsBusyPickingUp = false;
	}

	UPROPERTY()
	AItemsMaster* M_TargetPickupItem = nullptr;

	UPROPERTY()
	bool bIsBusyPickingUp = false;
};

USTRUCT()
struct FTargetScavengeState
{
	GENERATED_BODY()

	FTargetScavengeState();

	void Reset()
	{
		M_TargetScavengeObject = nullptr;
		bIsBusyScavenging = false;
	}

	UPROPERTY()
	AScavengeableObject* M_TargetScavengeObject = nullptr;

	// To notify the controller of the first squad unit that reaches the scavengable object.
	// Further  squad units that reach will not trigger the start scavenging logic as by then this
	// bool has been set to true.
	UPROPERTY()
	bool bIsBusyScavenging = false;
};

USTRUCT()
struct FTargetManAbandonedTeamWeaponState
{
	GENERATED_BODY()

	FTargetManAbandonedTeamWeaponState();

	void Reset()
	{
		M_TargetTeamWeapon = nullptr;
		bM_IsBusyManningTeamWeapon = false;
	}

	UPROPERTY()
	ATeamWeapon* M_TargetTeamWeapon = nullptr;

	// Becomes true once the squad started the reman flow to prevent repeated retries from move complete callbacks.
	UPROPERTY()
	bool bM_IsBusyManningTeamWeapon = false;
};

USTRUCT()
struct FRepairState
{
	GENERATED_BODY()

	FRepairState();

	void Reset()
	{
		M_TargetRepairObject = nullptr;
	}

	UPROPERTY()
	AActor* M_TargetRepairObject = nullptr;
};

USTRUCT()
struct FCaptureState
{
	GENERATED_BODY()

	FCaptureState();

	void Reset()
	{
		M_TargetCaptureActor = nullptr;
		bIsCaptureInProgress = false;
	}

	UPROPERTY()
	AActor* M_TargetCaptureActor = nullptr;

	// True once a capture has started (units have been committed).
	UPROPERTY()
	bool bIsCaptureInProgress = false;
};

USTRUCT(BlueprintType)
struct FPickupSoundSettings
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Pickup Sound")
	TObjectPtr<USoundBase> PickupSound = nullptr;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Pickup Sound")
	TObjectPtr<USoundAttenuation> PickupSoundAttenuation = nullptr;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Pickup Sound")
	TObjectPtr<USoundConcurrency> PickupSoundConcurrency = nullptr;
};


USTRUCT()
struct FSquadLoadingStatus
{
	GENERATED_BODY()
	bool bM_HasInitializedData = false;
	bool bM_HasFinishedLoading = false;
	int32 M_AmountOfSquadUnitsToLoad = 0;
};

/**
 * @brief Keeps the squad health bar above one living, visible soldier: the squad centre often lies over empty ground
 * when the men spread over cover. Owned by ASquadController and updated from its tick.
 */
USTRUCT()
struct FSquadHealthBarAnchor
{
	GENERATED_BODY()

	// The soldier the bar stands above; kept until he dies, leaves the squad or is hidden (fog, cargo, drop).
	UPROPERTY()
	TWeakObjectPtr<ASquadUnit> M_AnchorUnit;

	// The bar's offset above the controller root as the health component created it; captured once.
	FVector M_BarOffset = FVector::ZeroVector;
	bool bM_HasCapturedOffset = false;

	// Last world location the anchor gave the bar; a switch to another soldier glides from here.
	FVector M_LastBarLocation = FVector::ZeroVector;
	FVector M_BlendStartLocation = FVector::ZeroVector;
	float M_BlendElapsedSeconds = 0.f;
	bool bM_IsBlending = false;

	// True while the anchor places the bar, so it can be put back on the controller when anchoring stops.
	bool bM_IsAnchored = false;
};

/**
 * @brief Per-soldier destinations of one player-planned move, waiting for the move command at the same location.
 * The command queue only stores a location, so the squad matches a starting move to its plan by that location.
 */
struct FSquadPlannedMove
{
	FVector CommandLocation = FVector::ZeroVector;
	TArray<FSquadUnitPlannedDestination> UnitDestinations;
};

/**
 * Call set SquadVisionRange to start the Fow on the squad units. 
 */
UCLASS()
class RTS_SURVIVAL_API ASquadController : public AActor, public ICommands,
                                          public IRTSUnit, public IExperienceInterface,
                                          public IHealthBarOwner
{
	GENERATED_BODY()

public:
	friend struct FSquadWeaponSwitch;
	friend struct FPDMergeOrdersTestAccess;
	// Shipping global ability test runner (RTS_WITH_ALL_GLOBAL_ABILITIES): reads the unit list.
	friend struct FAllGlobalAbilitiesTestAccess;
	friend class RTS_SURVIVAL_API AWeaponPickup;
	friend class RTS_SURVIVAL_API AScavengeableObject;
	friend class RTS_SURVIVAL_API URepairComponent;
	friend class RTS_SURVIVAL_API UCargoSquad;
	friend class RTS_SURVIVAL_API UGrenadeComponent;
	friend class RTS_SURVIVAL_API USquadReinforcementComponent;
	// Map test: re-runs the reinforcement data re-init (OnSquadFullyReinforced) on a promoted squad.
	friend class RTS_SURVIVAL_API UInfantryVeterancyTestSubsystem;
	friend class RTS_SURVIVAL_API UFieldConstructionAbilityComponent;
	friend class RTS_SURVIVAL_API USquadAimAbilityComponent;
	ASquadController();
	
	ETargetPreference GetSquadTargetPreference();
	virtual void SetTargetPreference(const ETargetPreference TargetPreference);
	
	void SetAggroStance(const ERTSAggroBehaviour NewStance) const;
	ERTSAggroBehaviour GetEngagementStance() const;
	

	virtual bool GetIsSquadUnit() override final;

	virtual void UnstuckSquadMoveUp(const float ZOffset) override;


	virtual TArray<UWeaponState*> GetWeaponsOfSquad();
	virtual float GetSquadRange();

	/**
	 * @brief Raises every soldier's max health (keeping their health percentage) and keeps the bonus through
	 * reinforcements; technologies stack by multiplying.
	 * @param HealthMultiplier Positive factor, e.g. 1.15 for +15%.
	 */
	void ApplyTechMaxHealthMultiplier(const float HealthMultiplier);
	float GetTechMaxHealthMultiplier() const { return M_TechMaxHealthMultiplier; }

	/**
	 * @brief Veterancy stat bonus for the whole squad: scales every soldier's max health (keeping their health
	 * percentage), walk speed and vision, and keeps the bonus through reinforcements. Bonuses stack by multiplying;
	 * pass the inverse factors to take a bonus off again.
	 * @param HealthMultiplier Positive factor on max health, 1 = unchanged.
	 * @param WalkSpeedMultiplier Positive factor on max walk speed, 1 = unchanged.
	 * @param VisionMultiplier Positive factor on vision radius, 1 = unchanged.
	 */
	void ApplyExperienceStatMultipliers(const float HealthMultiplier, const float WalkSpeedMultiplier,
	                                    const float VisionMultiplier);

	virtual bool GetIsUnitInCombat() const override;

	UBehaviourComp* GetBehaviourComponentOfSquad() const;

	// The part of its maximum health a soldier of this squad may lose in a short time before it gets stressed;
	// zero until the squad's data is loaded, which means never.
	float GetStressTolerance() const { return M_StressTolerance; }

	/**
     * @brief Pure runtime count of current alive/valid squad units.
     * Uses the current squad array without compacting or mutating it.
     *
     * @return Number of currently valid squad units.
     */
    int32 GetCurrentAliveSquadUnitCountPure() const;

	int32 GetSquadUnitAmount();

	void SetSquadSpawnLocation(const FVector& SpawnLocation);
	/**
	 * @brief Request squad move using the controller's coordinated pathing for a specific ability.
	 * @param MoveToLocation Destination to move.
	 * @param AbilityID Ability context for completion callbacks.
	 */
	virtual void RequestSquadMoveForAbility(const FVector& MoveToLocation, EAbilityID AbilityID);

	/**
	 * @brief Where a soldier ends an ability move, the way GeneratePaths_Assign spreads them, for previews.
	 * @param SquadPathEnd Last point of the squad's path; the first soldier stops exactly there.
	 * @param UnitOrder Index of the soldier among the valid squad units, in GetSquadUnitsChecked order.
	 * @return Ground location on the navmesh where that soldier would stand.
	 */
	FVector GetPredictedAbilityMoveDestination(const FVector& SquadPathEnd, int32 UnitOrder) const;

	/**
	 * @brief Runs the same path query an ability move would, without moving anyone, for previews.
	 * @param MoveToLocation Destination of the move.
	 * @param OutPathPoints Points of the squad's path, start first; its last point is where the first soldier stops.
	 * @return False when no path could be found.
	 */
	bool TryGetAbilityMovePathPoints(const FVector& MoveToLocation, TArray<FVector>& OutPathPoints);

	// To register callbacks once the data from blueprint is loaded into the squad.
	FSquadDataCallbacks SquadDataCallbacks;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Squad|GameStart")
	FDamageSquadGameStart DamageSquadGameStart;


	bool GetIsSquadFullyLoaded() const;
	bool GetIsSquadFullyLoadedAndInitialized() const;

	// Fired once when async-created squad units are available for commands that need squad members.
	FOnSquadFullyLoaded OnSquadFullyLoaded;

	// Fired every time the squad finished reinforcing and re-applied its data values to all soldiers.
	FOnSquadReinforcementDataApplied OnSquadReinforcementDataApplied;

	/**
	 * @brief Paratrooper drop: keeps the squad hidden, unselectable and unarmed (also units that finish loading
	 * later) and blocks commands until the first soldier lands. Cancels the async spawner's spawn placement and move.
	 */
	void BeginParachuteDrop();

	/**
	 * @brief A soldier touched down. From the first one on the squad takes orders: a move starts at once for whoever is
	 * down and for the others as they land, any other order waits in the queue for the whole squad.
	 */
	void OnParatrooperLanded(ASquadUnit* LandedUnit);
	// Called once every soldier has landed or died: the squad accepts every command again.
	void EndParachuteDrop();
	bool GetIsInParachuteDrop() const { return bM_IsInParachuteDrop; }

	/**
	 * @brief A trainer pre-spawns the squad before its training completes: call before the squad's BeginPlay so every
	 * soldier, also those whose classes finish loading later, spawns hidden, without collision and frozen in place.
	 * Ends at OnRTSUnitSpawned(false).
	 */
	void HoldSquadHiddenForTraining();

	/**
	 * @brief A crew bailing out of a wreck spawns with only its survivors: call before the squad's BeginPlay to keep
	 * the first Count soldier classes and drop the rest.
	 * @param Count Soldiers to keep; at least one.
	 */
	void KeepFirstSquadUnitClasses(int32 Count);

	/** @brief For short-lived squads of abilities: no announcer line when the last one dies. */
	void SetLossGoesUnannounced() { bM_IsLossUnannounced = true; }

	/** For abilities. */
	FOnSquadWeaponKill OnSquadWeaponKill;

	/**
	 * @brief Takes a freshly spawned soldier into a squad that is already in the field: owner, squad data, health bar,
	 * selection, and a walk to the others. Does not stall the order that is under way.
	 * @param Joiner Soldier of this squad's roster, standing where he appears.
	 */
	void AddJoiningSquadUnit(ASquadUnit& Joiner);

	/** @brief Ends HoldSquadHiddenForTraining without placing or showing anyone: the caller reveals each soldier. */
	void ReleaseSquadHiddenHold() { bM_IsHeldHiddenForTraining = false; }

	/**
	 * @brief A trainer's rally point on a target: runs once, when the squad would start its spawn move, and replaces
	 * that move when it returns true.
	 * @param RallyOrder Gives the spawned squad its rally action; false keeps the plain spawn move.
	 */
	void SetSpawnRallyOrder(TFunction<bool(ASquadController&)> RallyOrder);

	void PlaySquadUnitLostVoiceLine();
	void OnSquadUnitKilledActor(AActor* KilledActor) const;

	// Updates the decal and selection logic for the squad units their selection components.
	void SetSquadSelected(const bool bIsSelected);
	/**
	 * @brief Called when a squad unit fires or takes damage.
	 * @note A patrolling or marching squad drops the order and goes idle so the whole squad fights.
	 */
	void OnSquadUnitInCombat();

	/**
	 * @brief Convoy hook: every soldier marches at this walk speed (cm/s) instead of his march multiplier, also
	 * during a running march. 0 or less restores the normal march speed.
	 */
	void SetMarchSpeedOverride(const float MarchWalkSpeedCms);

	/**
	 * @brief Convoy hook: moves the far end of the running march without stopping or turning the soldiers; each
	 * soldier keeps his offset from the squad centre.
	 * @return False when the squad is not marching (issue MarchToLocation instead).
	 */
	bool RedirectMarch(const FVector& NewMarchToLocation);

	int32 GetSquadUnitIndex(const ASquadUnit* SquadUnit);

	// Delegate called when the squad picks up any weapon.
	FOnWeaponPickup OnWeaponPickup;

	UPROPERTY(VisibleDefaultsOnly, BlueprintReadOnly, Category="Reference")
	USquadHealthComponent* SquadHealthComponent;


	bool GetIsValidSquadHealthComponent() const;


	/** @return: The Units in the Squad of this UnitSquad */
	TArray<ASquadUnit*> GetSquadUnitsChecked();

	virtual bool GetIsScavenger() override;
	float GetScavengeRewardMultiplier() const;
	virtual bool GetIsRepairUnit() override;
	virtual float GetUnitRepairRadius() override;

	/**
	 * @brief removes the provided Um from the Squad. If the unit was selected it is removed from
	 * the selection. If this causes the squad to be empty, the squad will be deselected.
	 * @param DeathType Used for last-unit cleanup behavior.
	 */
	virtual void UnitInSquadDied(ASquadUnit* UnitDied, bool bUnitSelected, ERTSDeathType DeathType);

	/** @return Whether this living member can leave the squad and close its reinforcement slot. */
	bool CanRetirePDMergeMember(const ASquadUnit& Member) const;

	/** @brief Consumes one preflighted member. This can destroy the now-empty squad. */
	void RetirePDMergeMember(ASquadUnit& Member);

	// Checks if all squad units did complete the command; if so, calls DoneExecutingCommand with the CompletedAbilityID.
	virtual void OnSquadUnitCommandComplete(EAbilityID CompletedAbilityID);

	/**
	 * @brief Called by a dying unit after UnitInSquadDied took it out of the squad, for the command it had not
	 * finished. It is not counted as arrived: the squad only checks whether its remaining units are all done.
	 * @param UnfinishedAbilityID The command the unit was still carrying out when it died.
	 */
	void OnSquadUnitDiedBeforeCompletingCommand(EAbilityID UnfinishedAbilityID);

	/**
	 * @brief Initialise spawn grid for reinforcing units around the provided location.
	 * @param OriginLocation Center location used for spawn grid.
	 */
	void BeginReinforcementSpawnGrid(const FVector& OriginLocation);

	/**
	 * @brief Fetch next formation point for a reinforced squad unit.
	 * @return Projected location on the navmesh.
	 */
	FVector GetNextReinforcementSpawnLocation();
	/**
	 * @brief Register a newly spawned reinforcement unit with this squad.
	 * @param ReinforcedUnit Newly spawned squad unit.
	 */
	void RegisterReinforcedUnit(ASquadUnit* ReinforcedUnit);
	/**
	 * @brief The soldiers of this squad as the list holds them now, for the host's roster of a networked match.
	 * Unlike GetSquadUnitsChecked it changes nothing and reports nothing; entries may be invalid.
	 */
	const TArray<ASquadUnit*>& GetSquadUnitsForNetRoster() const { return M_TSquadUnits; }
	uint8 NetCopy_ReadSquadMode() const;
	void NetCopy_ApplySquadMode(uint8 Mode);
	void NetCopy_ApplyLevel(uint8 Level);
	void NetCopy_SetCarrier(uint64 Key);
	uint64 NetCopy_CarrierKey() const { return M_NetCarrierKey; }
	AActor* NetCopy_GetCarrier() const;
	void NetCopy_LeaveRoster(ASquadUnit* Puppet);
	/**
	 * @brief A guest's squad does not tick, so nothing moves it or its bar. Called once the frame's soldiers stand.
	 * @param DeltaSeconds Frame time, for the bar's glide to another soldier.
	 */
	void NetCopy_FollowSoldiers(float DeltaSeconds);
	/** @brief Without a soldier the sound plays where the squad is; also called by a client for its own squad. */
	void PlayPickupSound(const ASquadUnit* SquadUnit) const;
	/** @brief A client calls it as soldiers and their weapons arrive. */
	void UpdateSquadWeaponIcon();
	/**
	 * @brief A guest's squad skips InitSquadData, which gives the bars their infantry icon on the host.
	 * @param Puppet Soldier that just joined; its own bar and the squad's bar get the icon.
	 */
	void NetCopy_ApplyTargetIcon(const ASquadUnit& Puppet) const;
	/**
	 * @brief Client of a networked match only: spawns a local soldier for one slot of the host's roster and adds
	 * it to this squad. The soldier is a puppet the state channel moves; nothing of a squad that finished loading
	 * runs for it, and the squad's tick stays off.
	 * @param SoldierClass Loaded soldier class the host named.
	 * @param Location Where the host's soldier is.
	 * @param OwningPlayer The player the host's squad belongs to.
	 * @return The puppet; nullptr on a host, in a standalone game and when the spawn failed.
	 */
	ASquadUnit* SpawnHostDrivenSoldierPuppet(UClass* SoldierClass, const FVector& Location, uint8 OwningPlayer);
	/**
	 * @brief Client of a networked match only: takes a puppet out of this squad and destroys it, without any of
	 * what a death does. Called when the puppet's slot left the host's roster.
	 */
	void RemoveHostDrivenSoldierPuppet(ASquadUnit* Puppet);
	/** Turns overlap events off on every body of a puppet; traces against it are not affected. */
	static void SpawnHostDrivenSoldierPuppet_StopOverlapEvents(ASquadUnit& Puppet);

	/**
	 * @brief A soldier spawns with the owner of its own Blueprint; this gives it, its weapons and its capsule the
	 * owner of this squad, so the soldiers of a squad spawned for another player fight for that player.
	 * Does nothing when the soldier already has the squad's owner.
	 * @param Soldier Freshly spawned soldier of this squad.
	 */
	void MatchSoldierToSquadOwner(ASquadUnit* Soldier) const;

	/**
	 * @brief Re-applies the squad data to all soldiers after new ones joined (reinforcement or a field kit soldier).
	 * No voice line on purpose: a refill at the HQ is silent.
	 */
	void OnSquadFullyReinforced();

	/**
	 * @brief Field kit: adds one extra soldier of the given class to this squad for the rest of the mission.
	 * Waits until the squad has loaded and is not inside cargo, spawns the soldier beside the squad and makes the
	 * reinforcement roster expect him, so a lost kit soldier is reinforced like the others. Runs once per squad.
	 * @param SoldierClass Soldier Blueprint to add.
	 */
	void AddFieldKitSoldier(const TSoftClassPtr<ASquadUnit>& SoldierClass);

	/** @return True once a field kit soldier was requested for this squad (spawned or still waiting). */
	bool GetHasFieldKitSoldier() const { return bM_HasFieldKitSoldier; }

	/**
	 * @brief Accessor for the reinforcement component managing this squad.
	 * @return Reinforcement component or nullptr when missing.
	 */
	TObjectPtr<USquadReinforcementComponent> GetSquadReinforcementComponent() const;

	bool GetIsValidGrenadeComponent() const;

	inline URTSComponent* GetRTSComponent() const { return RTSComponent; }

	inline AItemsMaster* GetTargetPickupItem() const { return M_TargetPickupItemState.M_TargetPickupItem; }

	inline AScavengeableObject* GetTargetScavengeObject() const { return M_TargetScavengeState.M_TargetScavengeObject; }

	/** @return Whether the squad has atleast one unit that can pickup items. */
	bool CanSquadPickupWeapon();

	/** @return Whether the squad has at least one secondary weapon */
	bool HasSquadSecondaryWeapons();

	FVector GetSquadLocation();


	void OnMoveToScavengeObjectComplete();

	// Called by scavengable objects when the scavenging timer is complete.
	void OnScavengingComplete();
	void ConsumeSquadOnScavengingComplete();

	// Called once one of the units arrives at the capture actor.
	void OnSquadUnitArrivedAtCaptureActor();

	// Called by a medic of this squad that has nobody left to heal for the squad's heal order; the order is
	// over once that holds for every medic of the squad.
	void OnMedicFinishedOrderedHeal();

	// Called once one of the units reaches the grenade throw location.
	void OnSquadUnitArrivedAtThrowGrenadeLocation(ASquadUnit* SquadUnit);

	inline int GetSquadUnitsCount() const { return M_TSquadUnits.Num(); }

	/**
	 * @brief Handles switching weapons between squad units when one dies.
	 * @param UnitThatDied The unit that initiated the death event.
	 */
	void HandleWeaponSwitchOnUnitDeath(ASquadUnit* UnitThatDied);

	virtual void
	OnRTSUnitSpawned(const bool bSetDisabled, const float TimeNotSelectable, const FVector MoveTo) override;

	/**
	 * @brief Starts auxiliary squad movement only while the reporting unit still belongs to the active combat command.
	 * @param TargetLocation Current actor or attack-ground location that is outside weapon range.
	 * @param CombatAbility Attack context that must still own the squad command queue.
	 */
	/**
	 * @brief Attaches the soldiers' individual destinations to the move command about to be issued.
	 * Call directly before MoveToLocation with the same location; a queued move keeps its plan until it starts.
	 * @param CommandLocation Location passed to the move command.
	 * @param UnitDestinations Where each soldier of this squad ends up, from the squads-only move preview.
	 */
	void SetPlannedMoveDestinations(
		const FVector& CommandLocation,
		TArray<FSquadUnitPlannedDestination>&& UnitDestinations);

	virtual void OnSquadUnitOutOfRange(
		const FVector& TargetLocation,
		EAbilityID CombatAbility);

	/**
	 * @brief Called by the squad's target acquisition instead of AttackActor, so its soldiers know the attack is
	 * their own choice: they keep the cover grace time of a weapon target instead of obeying it like an order.
	 * @param TargetActor The enemy the aggressive stance picked.
	 */
	void IssueAutonomousAttack(AActor* TargetActor);

	/** @brief The soldiers treat an attack move's fight like the aggressive stance's own attack, not like an order. */
	virtual ECommandQueueError AttackActorBeforeActiveCommand(AActor* Target) override;

	/** @return False while the squad sits inside cargo. */
	virtual bool GetCanStartAttackMoveEngagement() const override;
	virtual bool GetMustDelayCommand(EAbilityID Ability) const override;
	bool TryRemanAbandonedTeamWeapon(ATeamWeapon* AbandonedTeamWeapon);
	virtual bool GetSquadAlreadyHasTeamWeapon() const;

	/**
	 * The commander screen's ability preview and strongpoint posts without "Take Nearby Cover" keep their squads where
	 * they placed them: no automatic cover.
	 */
	void SetAutomaticCoverBlocked(const bool bBlocked) { bM_IsAutomaticCoverBlocked = bBlocked; }
	bool GetIsAutomaticCoverBlocked() const { return bM_IsAutomaticCoverBlocked; }

	// ICommand interface helpers.
	virtual FVector GetOwnerLocation() const override final;
	virtual FString GetOwnerName() const override final;
	virtual AActor* GetOwnerActor() override final;

	// IHealthBarOwner Interface.
	virtual void OnHealthChanged(const EHealthLevel PercentageLeft, const bool bIsHealing) override final;

	/**
	 * @return The command data used by this unit. Like MoveToLocations and TargetActors.
	 */
	virtual UCommandData* GetIsValidCommandData() override final;
	

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void BeginDestroy() override;

	virtual void Tick(float DeltaSeconds) override;

private:
	bool bM_IsLossUnannounced = false;

	/** Destroys the units still in the squad when the controller itself is destroyed (not on map unload). */
	void EndPlay_DestroyRemainingSquadUnits();

protected:

	virtual bool GetCanCaptureUnits() override final;

	// Will continuously try exe the action until the squad is fully loaded and actually exe it. 
	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void SetSquadStartGameAction(AActor* TargetActor, const FVector TargetLocation, const EAbilityID StartGameAbility);

	/** Array of soft class references to squad units */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Squad")
	TArray<TSoftClassPtr<ASquadUnit>> SquadUnitClasses;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Audio")
	FPickupSoundSettings PickupSoundSettings;

	UPROPERTY(BlueprintReadWrite, Category = "ReferenceCasts")
	TObjectPtr<ACPPController> PlayerController;

	// Contains OwningPlayer and UnitType.
	UPROPERTY(VisibleDefaultsOnly, BlueprintReadOnly, Category = "Reference")
	TObjectPtr<URTSComponent> RTSComponent;

	UPROPERTY(VisibleDefaultsOnly, BlueprintReadOnly, Category="Reference")
	UBehaviourComp* BehaviourComponent;


	bool GetIsValidBehaviourComponent() const;

	bool GetIsValidRTSComponent() const;
	bool EnsureValidExperienceComponent();

	void InitSquadData_SetupSquadHealthAggregation();

	// ----------------- START EXPERIENCE INTERFACE -----------------
	UPROPERTY(BlueprintReadOnly, VisibleDefaultsOnly)
	TObjectPtr<URTSExperienceComp> ExperienceComponent;

	virtual URTSExperienceComp* GetExperienceComponent() const override final;
	virtual void OnUnitLevelUp(const int32 Level, const EVeterancyIconSet IconSetUsed) override final;

	// ----------------- END EXPERIENCE INTERFACE -----------------

	/**
	 * @brief Initializes squad data specific for this squad, call in begin play.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void OnSquadSubtypeSet(
	);


	virtual void PostInitializeComponents() override;
	void PostInit_FindFOWComponent();
	void PostInit_FindSpatialVoiceLinePlayer();

	/**
	 * @brief Allows for custom unit-specific logic when the unit is reset for a new command.
	 * Logic common to all units like stopping behaviour trees and movement is handled by the CommandData struct.
	 */
	virtual void SetUnitToIdleSpecificLogic() override;


	// Called when the last command was terminated and the unit has no new commands in the queue.
	virtual void OnUnitIdleAndNoNewCommands() override;

	/**
     * @brief Move the unit to the specified location.
     * @param MoveToLocation The location to move to.
     */
	virtual void ExecuteMoveCommand(const FVector MoveToLocation) override;
	virtual void ExecuteRetreatCommand(const FVector RetreatLocation) override;

	/** @brief Stops all logic used for move commands.*/
	virtual void TerminateMoveCommand() override;

	/**
	 * @brief Keeps squad units moving when a rapid immediate move replaces the active move.
	 * The regular terminate path would stop every squad unit before the replacement move is queued.
	 */
	virtual void TerminateMoveCommandForMovementReplacement() override;
	virtual void TerminateRetreatCommand() override;

	virtual void ExecuteReinforceCommand(AActor* ReinforcementTarget) override;
	virtual void TerminateReinforceCommand() override;

	virtual void ExecuteCaptureCommand(AActor* CaptureTarget) override;
	virtual void TerminateCaptureCommand() override;

	/**
	 * @brief Keeps capture movement stable when sockets are missing or projections fail.
	 * @param DesiredLocation Location returned from the capture interface.
	 * @param FallbackLocation Actor location used when capture sockets are unavailable.
	 * @param CaptureTarget Actor used for warning context.
	 * @return Projected capture location with a safe fallback applied.
	 */
	FVector GetProjectedCaptureMoveLocation(const FVector& DesiredLocation, const FVector& FallbackLocation,
	                                        const AActor* CaptureTarget) const;

	void RemoveCaptureUnitsFromSquad(const int32 AmountCaptureUnits);

	virtual void ExecuteFieldConstructionCommand(const EFieldConstructionType FieldConstruction, const FVector& ConstructionLocation, const FRotator& ConstructionRotation, AActor* StaticPreviewActor) override;
	virtual void TerminateFieldConstructionCommand(EFieldConstructionType FieldConstructionType, AActor* StaticPreviewActor) override;
	void StartFieldConstructionMove(const FVector& ConstructionLocation);

	/**
	 * @brief Attack the specified target.
	 * @param TargetActor The actor to attack.
	 */
	virtual void ExecuteAttackCommand(AActor* TargetActor) override;

	/** @brief Run When the unit finished their attack command.*/
	virtual void TerminateAttackCommand() override;

	virtual void ExecuteAttackGroundCommand(const FVector GroundLocation) override;
	virtual void TerminateAttackGroundCommand() override;

	/**
	 * @brief Move the unit to the specified location.
	 * @param PatrolToLocation The location to move to.
	 */
	virtual void ExecutePatrolCommand(const FVector PatrolToLocation) override;

	virtual void TerminatePatrolCommand() override;

	/**
	 * @brief Patrol between each unit's position and the location while marching at reduced speed.
	 * @param MarchToLocation The far end of the march.
	 */
	virtual void ExecuteMarchCommand(const FVector MarchToLocation) override;

	virtual void TerminateMarchCommand() override;

	virtual void ExecutePickupItemCommand(AItemsMaster* TargetItem) override;

	virtual void TerminatePickupItemCommand() override;

	virtual void ExecuteSwitchWeaponsCommand() override;
	virtual void TerminateSwitchWeaponsCommand() override;

	/**
	 * @brief Force-reverse moves the unit to the specified location.
	 * @param ReverseToLocation The location to reverse move to.
	 */
	virtual void ExecuteReverseCommand(const FVector ReverseToLocation) override;

	/** @brief Run when the unit finished their turn towards command.*/
	virtual void TerminateReverseCommand() override;

	/**
	 * @brief Mirrors move replacement because squad reverse commands are executed as regular squad movement.
	 * This prevents a reverse replacement from stopping units before the new movement target is queued.
	 */
	virtual void TerminateReverseCommandForMovementReplacement() override;

	/**
	 * @brief Rotates the unit towards the specified rotator.
	 * @param RotateToRotator The rotator to rotate towards.
	 * @param IsQueueCommand Whether this command needs to call DoneExecutingCommand or is not called from queue
	 * but separately.
	 */
	virtual void ExecuteRotateTowardsCommand(const FRotator RotateToRotator, const bool IsQueueCommand) override;

	/** @brief Run when the unit finished their move command.*/
	virtual void TerminateRotateTowardsCommand() override;

	virtual void ExecuteScavengeObject(AActor* TargetObject) override;
	virtual void TerminateScavengeObject() override;

	virtual void ExecuteRepairCommand(AActor* TargetActor) override;
	virtual void TerminateRepairCommand() override;

	// Heal order of a squad with medics: they heal the injured soldiers of the target's squad.
	virtual void ExecuteHealCommand(AActor* TargetActor) override;
	virtual void TerminateHealCommand() override;
	virtual void ExecuteCancelHealCommand() override;

	// Every soldier takes nearby cover; once they are all in, or could find none, the squad goes on hold position.
	virtual void ExecuteEnterCoverAndHoldCommand() override;
	virtual void ExecuteGrappleCommand(const FVector& Location) override;
	virtual void TerminateGrappleCommand() override;
	virtual bool CanExecuteWhilePerched(EAbilityID Ability) const override;
	virtual void TerminateEnterCoverAndHoldCommand() override;

	// Takes the squad's medics off whatever they were healing by themselves before any command starts.
	virtual void OnCommandExecutionStarting(EAbilityID AbilityStarting) override;

	virtual void ExecuteThrowGrenadeCommand(const FVector TargetLocation,
	                                        const EGrenadeAbilityType GrenadeAbilityType) override;
	virtual void TerminateThrowGrenadeCommand(const EGrenadeAbilityType GrenadeAbilityType) override;
	virtual void ExecuteCancelThrowGrenadeCommand(const EGrenadeAbilityType GrenadeAbilityType) override;
	virtual void TerminateCancelThrowGrenadeCommand(const EGrenadeAbilityType GrenadeAbilityType) override;

	virtual void ExecuteAimAbilityCommand(const FVector TargetLocation, const EAimAbilityType AimAbilityType) override;
	virtual void TerminateAimAbilityCommand(const EAimAbilityType AimAbilityType) override;
	virtual void ExecuteCancelAimAbilityCommand(const EAimAbilityType AimAbilityType) override;
	virtual void TerminateCancelAimAbilityCommand(const EAimAbilityType AimAbilityType) override;

	virtual void ExecuteEnterCargoCommand(AActor* CarrierActor) override;
	virtual void TerminateEnterCargoCommand() override;

	virtual void ExecuteManAbandonedTeamWeaponCommand(AActor* TeamWeaponActor) override;
	virtual void TerminateManAbandonedTeamWeaponCommand() override;

	virtual void ExecuteExitCargoCommand() override;
	virtual void TerminateExitCargoCommand() override;
	// Util to stop behaviour trees on any IcommandUnit.
	virtual void StopBehaviourTree() override;

	// Util to stop movement on any ICommand unit.
	virtual void StopMovement() override;

	void HandleRetreatCommandStart();
	void HandleRetreatCommandCleanup();
	void SetSquadUnitsCanBeSelected(const bool bCanBeSelected);

	// Triggered by the pickup item that has overlap with one of the units in this squad.
	void StartPickupWeapon(AWeaponPickup* TargetWeaponItem);

	/** @return True if the object is valid and is scavengable, false otherwise */
	bool ExeScav_EnsureValidObj(const AScavengeableObject* ScavengeableObject);

	/** @brief Depending on the distance to the scavengable object, the squad will either start scavenging or move to it. */
	void ExeScav_StartOrMoveToScavObj(AScavengeableObject* ScavengeableObject, const FVector& SquadUnitLocation);

	// Triggered by the scavengable objects that has overlap with one of the units in the squad.
	void StartScavengeObject(AScavengeableObject* ScavengeableObject);

protected:
	/** Cargo manager component for this squad. */
	UPROPERTY()
	TObjectPtr<UCargoSquad> CargoSquad;

	UPROPERTY()
	TObjectPtr<USquadTargetAcquisition> M_TargetAcquisition;
	bool GetIsValidTargetAcquisition() const;

	UPROPERTY()
	TArray<TObjectPtr<UFieldConstructionAbilityComponent>> M_FieldConstructionAbilities;
	
	UPROPERTY()
	FSquadSpawnLocation M_SquadSpawnLocation;

	/** Handles reinforcement activation and spawning missing squad units. */
	UPROPERTY()
	TObjectPtr<USquadReinforcementComponent> SquadReinforcement;

	UPROPERTY()
	TObjectPtr<UGrenadeComponent> M_GrenadeComponent;

	EGrenadeAbilityType M_ActiveGrenadeAbilityType = EGrenadeAbilityType::DefaultGerBundleGrenade;

	UPROPERTY()
	FSquadStartGameAction M_SquadStartGameAction;

	UPROPERTY()
	FSquadWeaponSwitch M_SquadWeaponSwitch;

	void InitSquadData_InitExperienceComponent();

	/** Async load the squad unit classes */
	virtual void LoadSquadUnitsAsync();

	/**
	 * @brief Allows derived controllers to use pre-placed map setup data instead of spawning units.
	 * @return True when loading/spawn should stop because the derived class already configured squad units.
	 */
	virtual bool TryLoadSquadUnitsFromMapSetup();
	/** Callback for when a squad unit class is loaded */
	virtual void OnSquadUnitClassLoaded(TSoftClassPtr<ASquadUnit> LoadedClass);
	virtual void OnAllSquadUnitsLoaded();
	virtual void CheckForUpgrades();
	
	void UnitInSquadDied_HandleGrenadeComp(ASquadUnit* UnitDied) const;
	/**
	 * @brief Part of init squad data, sets the fow vision for all squad units.
	 * @param NewVision The vision range to set.
	 */
	void SetSquadVisionRange(const float NewVision);
	UPROPERTY()
	TArray<ASquadUnit*> M_TSquadUnits;
	int32 M_NetLevel = INDEX_NONE;
	uint64 M_NetCarrierKey = 0;
	FTimerHandle M_NetSeatRetry;
	void NetCopy_RefreshSeats();
	/** The garrison that shows this squad on a network guest. */
	TWeakObjectPtr<UCargo> M_NetCargo;
	void NetCopy_ShowInCargo(UCargo* Cargo);
	// Contains the data for the commands that this unit can execute using the ICommands interface.
	// Needs to be accessible by derived classes to get data like current command.
	UPROPERTY()
	UCommandData* M_UnitCommandData;
	bool GetIsValidSquadUnit(const ASquadUnit* Unit) const;
	bool GetIsValidSquadReinforcementComponent() const;
	void UpdateReinforcementAvailability();
	bool GetIsValidPlayerController();
	void BeginPlay_SetupPlayerController();
	void SetShouldSkipInitialSquadUnitLoad(const bool bShouldSkipInitialLoad);

protected:
	/**
	 * @brief Validates caller and weapon preconditions before starting the reman handoff flow.
	 * @param AbandonedTeamWeapon Candidate abandoned team weapon to capture.
	 * @return True when this regular squad is allowed to continue reman setup.
	 */
	bool TryRemanAbandonedTeamWeapon_GetCanStartReman(ATeamWeapon* AbandonedTeamWeapon);

	/**
	 * @brief Extracts the required replacement-controller setup data from the abandoned weapon.
	 * @param AbandonedTeamWeapon Candidate abandoned team weapon to capture.
	 * @param OutTeamWeaponControllerClass Cached team-weapon controller class used for replacement spawn.
	 * @param OutTeamWeaponSquadSubtype Squad subtype used to initialize replacement squad data.
	 * @return True when the abandoned weapon provides valid reman setup data.
	 */
	bool TryRemanAbandonedTeamWeapon_TryGetSetupData(
		ATeamWeapon* AbandonedTeamWeapon,
		TSubclassOf<ATeamWeaponController>& OutTeamWeaponControllerClass,
		ESquadSubtype& OutTeamWeaponSquadSubtype) const;

	/**
	 * @brief Spawns the replacement team-weapon controller at this squad location using deferred spawn.
	 * @param TeamWeaponControllerClass Controller class chosen from abandoned weapon cache.
	 * @return Spawned replacement controller, or nullptr when spawn/finish fails.
	 */
	ATeamWeaponController* TryRemanAbandonedTeamWeapon_SpawnReplacementController(
		TSubclassOf<ATeamWeaponController> TeamWeaponControllerClass);

	/**
	 * @brief Applies RTS ownership/subtype and queues abandoned-weapon adoption on the replacement controller.
	 * @param NewTeamWeaponController Replacement controller spawned for this handoff.
	 * @param AbandonedTeamWeapon Candidate abandoned team weapon to capture.
	 * @param TeamWeaponSquadSubtype Squad subtype copied from abandoned weapon RTS data.
	 * @return True when replacement controller is fully prepared for unit transfer.
	 */
	bool TryRemanAbandonedTeamWeapon_ConfigureReplacementController(
		ATeamWeaponController* NewTeamWeaponController,
		ATeamWeapon* AbandonedTeamWeapon,
		const ESquadSubtype TeamWeaponSquadSubtype) const;

	/**
	 * @brief Moves this squad's units into the replacement controller and runs its normal squad-load finish path.
	 * @param NewTeamWeaponController Replacement controller that should receive squad units.
	 * @param ValidSquadUnits Valid unit list transferred from this squad.
	 */
	void TryRemanAbandonedTeamWeapon_TransferUnitsToReplacementController(
		ATeamWeaponController* NewTeamWeaponController,
		const TArray<ASquadUnit*>& ValidSquadUnits) const;

	/**
	 * @brief Restores unit ownership and data state when replacement adoption fails after transfer.
	 * @param NewTeamWeaponController Replacement controller that failed to complete adoption.
	 * @param ValidSquadUnits Valid unit list that must be restored to this squad.
	 */
	void TryRemanAbandonedTeamWeapon_RollbackFailedTransfer(
		ATeamWeaponController* NewTeamWeaponController,
		const TArray<ASquadUnit*>& ValidSquadUnits);

	/**
	 * @brief Finalizes successful reman by preserving selection and removing this old controller safely.
	 * @param NewTeamWeaponController Replacement controller that now owns squad + team weapon.
	 */
	void TryRemanAbandonedTeamWeapon_FinalizeSuccessfulTransfer(
		ATeamWeaponController* NewTeamWeaponController);

	void PostInitializeComponents_SetupGrenadeComponent();
	void PostInitializeComponent_SetupFieldConstructionAbilities();
	UFieldConstructionAbilityComponent* GetFieldConstructionAbility(const EFieldConstructionType ConstructionType) const;

	int M_UnitsCompletedCommand = 0;

	// Set while a dead unit's unfinished command is reported; that report checks completion without counting.
	bool bM_IsReportingDeadUnitCommand = false;

	/** Generates paths for each squad unit based on the move location. */
	virtual ESquadPathFindingError GeneratePathsForSquadUnits(const FVector& MoveToLocation);
	ESquadPathFindingError GenerateBaseSquadPath(const FVector& MoveToLocation, FNavPathSharedPtr& OutSquadPath);


	/**
	 * @brief First step of squad path generation. Sets up the navigation system and checks if it is valid.
	 * @param OutWorld World pointer checked.
	 * @param OutNavSystem Nav system reference checked.
	 * @param OutAIController Squad unit AI controller checked.
	 * @return Whether all the checks passed.
	 */
	ESquadPathFindingError GeneratePaths_SetupNav(UWorld*& OutWorld, UNavigationSystemV1*& OutNavSystem,
	                                              AAIController*& OutAIController);

	/**
	 * @brief Second step of squad path generation. Creates a move request and query for the squad.
	 * @param MoveToLocation Final location to move to.
	 * @param NavSystem The navigation system to use.
	 * @param AIController Squad unit's AI controller.
	 * @param OutPFQuery The pathfinding query to fill.
	 * @return Whether building the pathfinding query was successful.
	 */
	ESquadPathFindingError GeneratePaths_GenerateQuery(const FVector& MoveToLocation, UNavigationSystemV1* NavSystem,
	                                                   const AAIController* AIController,
	                                                   FPathFindingQuery& OutPFQuery);

	/** @brief The query for one soldier, from where he stands to a goal of his own. */
	static ESquadPathFindingError BuildSoldierPathQuery(const ASquadUnit& Soldier, const FVector& Goal,
	                                                    UNavigationSystemV1& NavSystem, FPathFindingQuery& OutQuery);

	static ESquadPathFindingError BuildPathQuery(const ASquadUnit& Soldier, const AAIController& SoldierController,
	                                             const FVector& Goal, UNavigationSystemV1& NavSystem,
	                                             FPathFindingQuery& OutQuery);

	/**
	 * @brief Gives every soldier a path that he searched himself: copies of one path that are moved sideways, as in the open,
	 * end beside the narrow stairs of a climbable ruin.
	 * @param SquadPath The path of the squad; its end is the goal, and who finds no way of his own follows it.
	 */
	void GeneratePaths_AssignOwnPaths(const FNavigationPath& SquadPath);

	/**
	 * @brief The third step of squad path generation. Finds the path for the squad and checks if it is valid.
	 * @param NavSystem The navigation system to use.
	 * @param PFQuery The pathfinding query to use.
	 * @param OutNavPath 
	 * @return The path for the squad will return null if invalid path.
	 */
	ESquadPathFindingError GeneratePaths_ExeQuery(UNavigationSystemV1* NavSystem, const FPathFindingQuery& PFQuery,
	                                                FNavPathSharedPtr& OutNavPath) const;

	/**
	 * @brief The final step of squad path generation. Assigns the paths to the squad units.
	 * @param MoveToLocation The location to move to.
	 * @param SquadPath By reference the path to assign to the squad units.
	 */
	virtual ESquadPathFindingError GeneratePaths_Assign(const FVector& MoveToLocation,
	                                                    const FNavPathSharedPtr& SquadPath);

	virtual FVector GetFinalPathPointOffset(const FVector& UnitOffset) const;

	TArray<FVector> M_SqPath_Offsets;

	// Per-soldier destinations waiting for the move command that was queued at the same location.
	TArray<FSquadPlannedMove> M_PendingPlannedMoves;

	/**
	 * @brief Finds and removes the plan the player's preview attached to a move location.
	 * @param MoveToLocation Location of the move command that is starting now.
	 * @param OutPlannedMove The matching plan when one was attached.
	 * @return False for moves issued without a plan.
	 */
	virtual bool TryTakePlannedMove(const FVector& MoveToLocation, FSquadPlannedMove& OutPlannedMove);

	/**
	 * @brief Sends every soldier to its own planned destination with its own path.
	 * The shared squad path only leads to the squad's anchor; soldiers planned onto different sides of an
	 * obstacle need their own route.
	 * @param PlannedMove Destinations from the squads-only move preview.
	 * @param MoveToLocation The command's location, used for soldiers the plan does not mention.
	 */
	void ExecutePlannedMove(const FSquadPlannedMove& PlannedMove, const FVector& MoveToLocation);

	/**
	 * @brief Move without a player plan while part of the squad is still in the air: there is no shared path to
	 * follow, so every soldier gets his own formation spot to walk to from where he stands or lands.
	 */
	void ExecuteParachuteDropMove(const FVector& MoveToLocation);
	FSquadUnitPlannedPosition GetFormationPositionAt(const FVector& MoveToLocation, int32 UnitOrder,
	                                                 const FVector& Facing) const;

	/** The paths for each squad unit; the key only identifies the soldier, who can die while the path is listed. */
	TMap<TObjectKey<ASquadUnit>, FNavPathSharedPtr> M_SquadUnitPaths;

	// Contains the reference to the target item and whether we have already started picking up this item.
	UPROPERTY()
	FTargetPickupItemState M_TargetPickupItemState;

	UPROPERTY()
	FTargetScavengeState M_TargetScavengeState;

	UPROPERTY()
	FTargetManAbandonedTeamWeaponState M_TargetManAbandonedTeamWeaponState;

	UPROPERTY()
	FRepairState M_RepairState;

	UPROPERTY()
	FCaptureState M_CaptureState;
	
	UPROPERTY()
	USpatialVoiceLinePlayer* M_SpatialVoiceLinePlayer;
	bool GetIsValidSpatialVoiceLinePlayer() const;
	bool GetHasSelectedSquadUnit() const;
	
	UPROPERTY()
	UFowComp* M_FowComponent;

	bool GetIsValidFowComponent() const;
	

	/**
	 * @param TargetActor The item to get the distance to.
	 * @return The shortest distance to the item from the squad units.
	 * @pre Assumes that the provided TargetItem is valid checked.
	 */
	float GetDistanceToActor(TObjectPtr<AActor> TargetActor);

	// Directly call the start pick up function for the target item instead of waiting for unit movement.
	// Will also call done executing command for this pickup command.
	void OnItemCloseEnoughInstantPickup();

	void CheckCloseEnoughToItemPickupAnyway();
	void CheckCloseEnoughToManAbandonedTeamWeaponAnyway();

	bool GetIsValidWeaponPickup(AWeaponPickup* TargetWeaponItem) const;

	/**
	 * @brief Finds the eligible squad unit with the lowest weapon value for a pickup.
	 * @return Unit to receive the pickup; nullptr when none are eligible.
	 */
	TObjectPtr<ASquadUnit> FindSquadUnitWithLowestWeaponValueForPickup();

	/**
	 * @brief Checks if the provided squad unit can pick up a weapon.
	 * @param SquadUnit Squad unit evaluated for eligibility.
	 * @return True when the unit can receive a weapon pickup.
	 */
	bool CanSquadUnitPickupWeapon(ASquadUnit* SquadUnit) const;

	/**
	 * @brief Fetches the current weapon value of a squad unit using Global_GetWeaponValue.
	 * @param SquadUnit Squad unit to evaluate.
	 * @return Weapon value for comparison; Max int when the value cannot be determined.
	 */
	int32 GetWeaponValueForSquadUnit(const ASquadUnit* SquadUnit) const;

	bool IsPickupWeaponCommandActive(const AWeaponPickup* TargetWeaponItem) const;


	/**
	 * @brief Move the squad to the provided location, attempts to path find once using the squad otherwise units use
	 * self path finding.
	 * 
	 * @param MoveToLocation The location to move to.
	 * @param AbilityID For what ability this move to command is.
	 * @post The active ability ID is set on each squad unit and a call back is bound on when the move is completed.
	 */
	virtual void GeneralMoveToForAbility(const FVector& MoveToLocation, EAbilityID AbilityID);

	FVector FindNavigablePointNear(const FVector& Location, float Radius) const;

	void EnsureSquadUnitsValid();

	/**
	 * @brief Puts the veterancy camo on the squad's soldiers (FRTS_VeterancyCamo); a level below the camo level does
	 * nothing, and soldiers that already wear it are skipped.
	 * @param Level The squad's experience level index.
	 */
	void ApplyVeterancyCamoToSquadUnits(const int32 Level);

	/** @brief Gives one soldier (reinforcement, late spawn) the camo of the squad's current level. */
	void ApplyVeterancyCamoToSquadUnit(ASquadUnit* SquadUnit) const;

	/**
	* @brief Initializes the spawn location generator.
	* @param GridOriginLocation The origin point around which the grid is centered.
	*/
	virtual void StartGeneratingSpawnLocations(const FVector& GridOriginLocation);

	FVector GetSpawnLocationForSquad()const;

	/**
	 * @brief Generates the next spawn location in the grid.
	 * @return The next grid point location.
	 * @note Do not call, use StartGeneratingSpawnLocations followed by FindIdealSpawnLocation for each unit!
	 */
	FVector FindIdealSpawnLocation_GetNextGridPoint();

	FVector FindIdealSpawnLocation();

	// Index used for generating grid spawn locations
	int32 M_SpawnIndex;

	// Origin location for the grid
	FVector M_GridOriginLocation;

	// Size of the grid (distance between points)
	float M_GridSize;

	// Array to store the offsets for grid points
	TArray<FVector> M_Offsets;

	FVector ProjectLocationOnNavMesh(const FVector& Location, const float Radius,
	                                 const bool bProjectInZDirection) const;

	FTimerHandle M_SpawningTimer;

	// Set by SetSpawnRallyOrder; consumed by the spawn move timer.
	TFunction<bool(ASquadController&)> M_SpawnRallyOrder;


	/**
	 * @brief Updates the controller's position to the average position of all squad units.
	 *
	 * Calculates the average location of all valid squad units and sets the controller's position to this average.
	 * This function is intended to be called repeatedly at a fixed interval.
	 * @note Called every 0.33 seconds by a timer set in BeginPlay().
	 */
	virtual void UpdateControllerPositionToAverage();

	/** @return Where a guest's squad stands; false while none of its soldiers is in sight, so that it stays put. */
	virtual bool NetCopy_TryGetLocation(FVector& OutLocation) const;

	// Team weapons keep the bar on the gun while it is crewed.
	virtual bool GetShouldAnchorHealthBarToSoldier() const;

	// Once a frame, after the controller moved: puts the squad health bar above its anchor soldier.
	void UpdateHealthBarAnchor(const float DeltaSeconds);
	void SwitchHealthBarAnchor();
	void ReleaseHealthBarAnchor(UWidgetComponent& HealthBarWidget);
	bool GetIsValidHealthBarAnchor(const ASquadUnit* Candidate) const;
	// The visible squad member closest to the squad centre, or null when every member is hidden.
	ASquadUnit* FindHealthBarAnchorCandidate() const;
	FVector GetBlendedHealthBarLocation(const FVector& TargetLocation, const float DeltaSeconds);

	FSquadHealthBarAnchor M_HealthBarAnchor;

	// Once a frame every soldier's speed goes to its animation instance. Done here, in one pass over the
	// squad, instead of from a looping timer on every soldier.
	void UpdateSquadUnitAnimationStates();

	// Vision range of the squad propagated to the squad units.
	float M_SquadVisionRange = 0.0f;

	float M_StressTolerance = 0.0f;

	// Product of every researched max-health technology on this squad. Health is re-initialised from the
	// game-state squad data when the squad finishes reinforcing, so the bonus is applied there again.
	float M_TechMaxHealthMultiplier = 1.0f;

	// Products of the veterancy (experience level-up) bonuses on this squad. Like the tech multiplier they are
	// applied again when the squad re-initialises its data after reinforcing.
	float M_ExperienceMaxHealthMultiplier = 1.0f;
	float M_ExperienceWalkSpeedMultiplier = 1.0f;
	float M_ExperienceVisionMultiplier = 1.0f;

	void ApplyExperienceHealthMultiplierToSoldiers(const float HealthMultiplier);
	void ApplyExperienceWalkSpeedMultiplierToSoldiers(const float WalkSpeedMultiplier);
	void ApplyExperienceVisionMultiplier(const float VisionMultiplier);

	UPROPERTY()
	FSquadRangeClosingGuard M_RangeClosingGuard;

	// Only true inside IssueAutonomousAttack, so the attack it starts reaches the soldiers as autonomous.
	bool bM_IsIssuingAutonomousAttack = false;

	/**
	 * @brief Decides whether the squad may try to walk closer to its attack target now.
	 * @param TargetLocation Where the target that is out of range is.
	 * @return False while the squad waits out an attempt that got it no closer.
	 */
	bool GetMayStartRangeClosing(const FVector& TargetLocation);

	// Looks at what the attempt that was just made did, and makes the squad wait longer when it did nothing.
	void RecordRangeClosingAttempt();

	// How many units are left to spawn, if the squad is fully loaded and a timer handle
	// to delay the initialization of the squad data if not all of the squad units are loaded in yet.
	FSquadLoadingStatus M_SquadLoadingStatus;

	// Set when a replacement controller receives already-existing squad units and should not spawn fresh units.
	bool bM_ShouldSkipInitialSquadUnitLoad = false;
	bool bM_HasBroadcastSquadFullyLoaded = false;

	// Set between BeginParachuteDrop and EndParachuteDrop; units spawned meanwhile start hidden.
	bool bM_IsInParachuteDrop = false;
	// Set from the first landing of a drop until its end. Never set for a team weapon squad: its crew and gun are
	// only usable together.
	bool bM_AcceptsOrdersDuringParachuteDrop = false;
	void ParachuteDrop_HideUnit(ASquadUnit* SquadUnit) const;

	// Set from HoldSquadHiddenForTraining or OnRTSUnitSpawned(true) until OnRTSUnitSpawned(false); soldiers spawned
	// meanwhile start hidden, without collision and frozen, so they never touch mission triggers where they wait.
	bool bM_IsHeldHiddenForTraining = false;

	/**
	 * @brief Spawns a soldier hidden and without collision from before its construction while the squad is held, so
	 * its spawn produces no overlaps; otherwise a plain spawn.
	 * @param UnitClass Loaded soldier class.
	 * @param SpawnLocation Where the soldier spawns.
	 * @return The spawned soldier, or nullptr.
	 */
	ASquadUnit* SpawnSquadUnitOfClass(UClass* UnitClass, const FVector& SpawnLocation);

	void Debug_Scavenging(const FString& DebugMessage) const;
	void Debug_ItemPickup(const FString& DebugMessage) const;

	// Sets the data loaded from the game state for the squad subtype.
	void InitSquadData();
	void InitSquadData_SetValues(
		const float MaxWalkSpeed,
		const float MaxAcceleration,
		const float MaxHealth,
		const float VisionRadius,
		const ESquadSubtype SquadSubtype, const FResistanceAndDamageReductionData& ResistanceData);

	// Called after squad is loaded. Assuming that the subtype is set.
	void InitSquadData_SetAbilities(const TArray<FUnitAbilityEntry>& Abilities);

	void OnRepairUnitNotValidForRepairs();
	void OnRepairTargetFullyRepaired(AActor* RepairTarget);

	// Set while the squad hands a heal order to its medics, so a medic that fails at once cannot end the
	// order before the others were asked.
	bool bM_IsStartingHealOrder = false;

	/** @return The medic components of the squad's living units; empty for a squad without medics. */
	TArray<UMedicComponent*> GetMedicComponentsOfSquad() const;

	/** @return The soldier a heal order points at: the clicked unit, or a unit of the clicked squad. */
	ASquadUnit* GetHealPatientFromTarget(AActor* TargetActor) const;

	bool GetHasMedicOnHealOrder() const;

	// Swaps the IdHeal card entry between picking a patient and cancelling the running heal order.
	void SetHealAbilityCardSubtype(EHealAbilityType NewSubtype);

	// Looping while the order to enter cover and hold runs; checks whether the soldiers have settled.
	FTimerHandle M_EnterCoverAndHoldTimer;

	// World time past which the order no longer waits for soldiers that are still on their way into cover.
	float M_EnterCoverAndHoldDeadlineWorldSeconds = 0.0f;

	void UpdateEnterCoverAndHoldOrder();
	bool GetIsAnySquadUnitOnItsWayIntoCover() const;
	void StopEnterCoverAndHoldTimer();

	// ----------------- Weapon Icon -----------------
	void SetWeaponIcon(const EWeaponName HighestValuedWeapon);

	void PlayAnnouncerLineNotEnoughSquadMembersToCapture();

	// Off by default; set by AAbilityPreviewDirector's targets and AEnemyStrongpoint posts (SetAutomaticCoverBlocked).
	bool bM_IsAutomaticCoverBlocked = false;

	void OnLevelUp_UpdateHealthbarRankIcon(const int32 Level, const EVeterancyIconSet IconSetUsed) const;

	// ----------------- Field kit soldier -----------------
	bool bM_HasFieldKitSoldier = false;
	TSoftClassPtr<ASquadUnit> M_FieldKitSoldierClass;
	// Retries the spawn while the squad is still loading or sits inside cargo.
	FTimerHandle M_FieldKitSoldierTimer;

	void TrySpawnFieldKitSoldier();
	void OnFieldKitSoldierClassLoaded();
	void SpawnFieldKitSoldier(const TSubclassOf<ASquadUnit> SoldierClass);
};
