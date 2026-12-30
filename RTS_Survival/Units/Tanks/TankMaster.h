// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/MasterObjects/SelectableBase/SelectablePawnMaster.h"
#include "RTS_Survival/Navigation/RTSNavAgents/IRTSNavAgent/IRTSNavAgent.h"
#include "RTS_Survival/Resources/Harvester/HarvesterInterface/HarvesterInterface.h"
#include "RTS_Survival/RTSComponents/CargoMechanic/CargoOwner/CargoOwner.h"
#include "RTS_Survival/RTSComponents/ExperienceComponent/ExperienceInterface/ExperienceInterface.h"
#include "RTS_Survival/RTSComponents/ShieldComponent/ShieldOwner/ShieldOwner.h"
#include "RTS_Survival/UnitData/ArmorAndResistanceData.h"
#include "RTS_Survival/Weapons/AimOffsetProvider/AimOffsetProvider.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "RTS_Survival/Weapons/Turret/TurretOwner/TurretOwner.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/AttachedWeaponAbilityComponent/AttachWeaponAbilityTypes.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/TurretSwapComponent/TurretSwapAbilityTypes.h"
#include "RTS_Survival/RTSComponents/TowMechanic/TowAbilityTypes/TowAbilityTypes.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/VehicleModules/VehicleModuleBatches.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/VehicleModules/CrewRepairAbilityTypes.h"
#include "RTS_Survival/Units/Tanks/WreckTurretToss/WreckTurretTossSettings.h"
#include "RTS_Survival/Units/Tanks/WreckTurretToss/WreckEngineFireDeathSettings.h"
#include "RTS_Survival/Units/Tanks/WreckTurretToss/WreckRegularDeathSettings.h"
#include "RTS_Survival/Units/Tanks/CrewEscape/CrewEscapeTypes.h"
#include "RTS_Survival/Units/Tanks/VehicleFooting.h"
#include "RTS_Survival/Units/Tanks/DeathBlast/VehicleDeathBlast.h"
#include "TankMaster.generated.h"

enum class ERTSAggroBehaviour : uint8;
class UHullWeaponComponent;
class UTankEnergyComponent;
class URTSOptimizer;
class UDigInComponent;
class USpatialVoiceLinePlayer;
class ACPPResourceMaster;
class UArmor;
class UArmorCalculation;
class UVehicleModuleSubsystem;
class UTankEngineFireBehaviour;
class UWidgetComponent;
class UW_CrewRepairProgress;
class UAmmoCookOffBehaviour;
struct FHealthHealingReceipt;
class URTSNavCollision;
class UBehaviour;
class UBehaviourComp;
// Forward Declaration; reduce compile time; guard against cyclic dependencies.
class AAITankMaster;
class RTS_SURVIVAL_API ACPPTurretsMaster;
class UTurretSwapComp;
class UVehicleFireFeedbackComponent;
class UVehicleTowComponent;
class UTowedActorComponent;
class UShieldComponent;
class UCargoSquad;
class UCargo;
class ATeamWeaponController;
class ATeamWeapon;
class UWeaponState;

enum class ETurretRangePursuitStatus : uint8
{
	None,
	Active,
	FailureBackoff
};

enum class ETurretRangeMovementEndMode : uint8
{
	FullStop,
	MovementHandoff
};

USTRUCT()
struct FTankTurretRangePursuitState
{
	GENERATED_BODY()

	ETurretRangePursuitStatus Status = ETurretRangePursuitStatus::None;
	uint64 RequestSerial = 0;

	UPROPERTY()
	TWeakObjectPtr<UObject> OwningWeapon;

	UPROPERTY()
	TWeakObjectPtr<AActor> TargetActor;

	FVector TargetLocation = FVector::ZeroVector;
	double LastRequestTimeSeconds = 0.0;
	double RetryNotBeforeTimeSeconds = 0.0;
};

enum class ECrewRepairStatus : uint8
{
	Inactive,
	Repairing,
	// Cleanup in progress; re-entrant stop requests are ignored.
	Stopping
};

enum class ECrewRepairStopReason : uint8
{
	PlayerDisabled,
	AllModulesRecovered,
	// The command queue terminated the command and owns queue progression.
	QueueTermination,
	StartFailed,
	// Death or EndPlay: clear everything without enabling weapons or advancing commands.
	OwnerDestroyed
};

/** @brief Session of the tank's CrewRepair action; one repeating timer per active tank, no per-module timers. */
USTRUCT()
struct FCrewRepairState
{
	GENERATED_BODY()

	ECrewRepairStatus Status = ECrewRepairStatus::Inactive;

	// Nonhealthy module stage being repaired; kept until its condition changes or it is removed.
	int32 CurrentModuleId = INDEX_NONE;
	EVehicleModuleState TargetStateAtWorkStart = EVehicleModuleState::Healthy;

	double ModuleWorkStartGameTime = 0.0;
	float RequiredModuleSeconds = 0.f;

	FTimerHandle TimerHandle;

	// Incremented on every start and stop so stale timer callbacks are ignored.
	uint32 SessionGeneration = 0;

	// Execution serial of the queued Enable command owned by this session; 0 when none.
	uint64 ActiveCommandToken = 0;

	UPROPERTY()
	FAbilitySuppressionHandle AbilitySuppressionHandle;

	bool bHoldsWeaponAndMovementLock = false;

	// Full crew repair bar: the work left when the session started, raised when new damage adds more.
	float ProgressBarTotalSeconds = 0.f;
};

/** @brief One behaviour's mobility restriction; the tank composes all sources by minimum. */
USTRUCT()
struct FTankMobilityRestriction
{
	GENERATED_BODY()

	UPROPERTY()
	TWeakObjectPtr<UObject> Source;

	float TravelSpeedMultiplier = 1.f;
	float TurnRateMultiplier = 1.f;
	float AccelerationMultiplier = 1.f;
};

/**
 * @brief Permanent mobility of a unit variant relative to its TankData, so a variant child BP only sets class
 * defaults instead of overwriting speeds after a delay.
 */
USTRUCT(BlueprintType)
struct FTankVariantMobilityMultipliers
{
	GENERATED_BODY()

	// Scales TankData.VehicleMaxSpeedKmh when the tank applies its speeds (about 1 s after BeginPlay).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, meta = (ClampMin = "0.05", UIMin = "0.05"))
	float MaxSpeedMultiplier = 1.f;

	// Scales TankData.VehicleReverseSpeedKmh at the same moment.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, meta = (ClampMin = "0.05", UIMin = "0.05"))
	float ReverseSpeedMultiplier = 1.f;

	// Scales the turn rate given to InitTrackedTank (tracked tanks), so later turn-rate upgrades build on it.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, meta = (ClampMin = "0.05", UIMin = "0.05"))
	float TurnRateMultiplier = 1.f;
};

/** @brief Cached module counts plus the ordinary-healing finishing progress of a module tank. */
USTRUCT()
struct FVehicleModuleRepairState
{
	GENERATED_BODY()

	int32 DestroyedModuleCount = 0;
	int32 NonHealthyModuleCount = 0;

	// Armor damage revision the finishing work belongs to; any new module damage resets the work.
	uint32 ModuleDamageRevision = 0;

	float FullServiceAccumulatedWork = 0.f;
};

/** @brief The turret gun that owns the tank's single Weapon module when the tank installed that module itself. */
USTRUCT()
struct FTankAutoWeaponModuleBinding
{
	GENERATED_BODY()

	// INDEX_NONE until the tank installs the Weapon module; a designer-installed Weapon module is never moved.
	int32 ModuleId = INDEX_NONE;

	UPROPERTY()
	TWeakObjectPtr<ACPPTurretsMaster> Turret;

	UPROPERTY()
	TWeakObjectPtr<UWeaponState> Weapon;

	float WeaponCalibre = 0.f;
};

/**
 * @brief Turrets install their own vehicle modules the tick after BeginPlay, once their weapons exist.
 * The tank batches them in mount order so module slot IDs match between spawns and saves.
 */
USTRUCT()
struct FTankTurretModuleRegistrationState
{
	GENERATED_BODY()

	// Turrets that began play but whose weapon arrays are not yet guaranteed complete.
	UPROPERTY()
	TArray<TWeakObjectPtr<ACPPTurretsMaster>> PendingTurrets;

	// Turrets with complete weapons; installed together once no turret is pending.
	UPROPERTY()
	TArray<TWeakObjectPtr<ACPPTurretsMaster>> ReadyTurrets;

	// Turrets with an armored mount; the candidates for the tank's single Weapon module.
	UPROPERTY()
	TArray<TWeakObjectPtr<ACPPTurretsMaster>> RegisteredTurrets;

	UPROPERTY()
	FTankAutoWeaponModuleBinding AutoWeaponModule;

	// Load received before the turret modules existed; applied afterwards so the module counts match.
	TOptional<FVehicleModuleSaveData> DeferredSaveData;

	// Blueprint module setup and initial child turret discovery must both finish before finalization.
	bool bBlueprintModuleSetupComplete = false;
	bool bInitialTurretsDiscovered = false;
	FTimerHandle InitialTurretDiscoveryTimer;
};

USTRUCT()
struct FTankStartGameAction
{
	GENERATED_BODY()

	FTankStartGameAction();

	void InitStartGameAction(const EAbilityID InAbilityID,
	                         AActor* InTargetActor,
	                         const FVector& InTargetLocation,
	                         ATankMaster* InTankMaster, const FRotator& InEndRotation);

	void OnBeginPlay();
	void OnTankDestroyed(UWorld* World);

private:
	void TimerIteration();
	void StartTimerForNextFrame();
	void ClearActionTimer();
	bool GetIsValidTankMaster() const;
	bool ExecuteStartAbility() const;

	EAbilityID StartGameAction;

	UPROPERTY()
	FTimerHandle ActionTimer;

	UPROPERTY()
	AActor* TargetActor = nullptr;

	UPROPERTY()
	FVector TargetLocation = FVector::ZeroVector;

	UPROPERTY()
	FRotator EndRotation = FRotator::ZeroRotator;

	UPROPERTY()
	TWeakObjectPtr<ATankMaster> M_TankMaster = nullptr;

	bool bM_BeginPlayCalled;
};

/** @brief A big blast (FRTSBlastThrow) that killed the tank: its turret flies off away from the blast. */
struct FTankBlastTurretToss
{
	// Horizontal, away from the blast; zero when no such blast is involved.
	FVector SideDirection = FVector::ZeroVector;
	float SpeedScale = 1.f;

	bool GetIsSet() const { return not SideDirection.IsNearlyZero(); }
};

/**
 * @brief Tank with logic to add turrets and engage targets.
 * @note ***********************************************************************************************
 * @note Set in GrandChild Blueprints:
 * @note 1) SetupTurret() to add a new turret to this vehicle.
 * @note ***********************************************************************************************
 * @note In child blueprints like bp_TrackedTankMaster and bp_ChaosTankMaster.
 * @note InitTankMaster is used to get a reference to the controller.
 * @note ***********************************************************************************************
 * @note In Grandchild blueprints / The specific tank blueprints.
 * @note TRACKED TANKS: call InitTrackedTank to setup rotation speed and force multipliers.
 * @note CHAOS TANKS:  call InitChaosTank to setup the gear up and down logic and the rotation speed.
 * @note BeginPlay_OnModulesComplete_FinalizeVehicleModules: call after the tank Blueprint installs its modules and armor.
 * @note ***********************************************************************************************
 * Uses a final overwrite on ExecuteCommandMove as both tracked and wheeled vehicle use the same VehicleAIInterface.
 * todo ResetUnitSpecificLogic with turrets.
 */
UCLASS()
class RTS_SURVIVAL_API ATankMaster : public ASelectablePawnMaster, public ITurretOwner,
                                     public IHarvesterInterface, public IRTSNavAgentInterface, public ICargoOwner,
                                     public IAimOffsetProvider, public IShieldOwner
{
	GENERATED_BODY()

	// To not bloat public interface with functions that are not relevant to more than one other class.
	friend class ACPPTurretsMaster;
	friend class AAITankMaster;
	// For movement orders on the AI controller directly.
	friend class UTankAimAbilityComponent;
	friend class UFlareAimAbilityComponent;
	friend class UWeevilReleaseAimAbilityComponent;
	friend class UChargeLayerAimAbilityComponent;
	friend class URifleGrenadeVolleyAimAbilityComponent;
	friend class UTurretSwapComp;
	friend class UTurretClearanceComponent;
	friend class UEmbeddedTurretMountComponent;
	friend struct FMissionTowTeamWeaponSpawnState;
	friend class RTS_SURVIVAL_API UBehVehicleStunned;
	friend class UShieldComponent;

public:
	virtual FVector GetVelocity() const override;
	int32 NetCopy_ReadModuleLook(TArrayView<uint8> Out) const;
	bool NetCopy_FinalizePausedModules();
	int32 NetCopy_ReadCrewTimer(TArrayView<uint8> Out) const;
	void NetCopy_ApplyCrewTimer(TConstArrayView<uint8> Bytes, float LateSeconds);
	void NetCopy_ApplyModules(TConstArrayView<uint8> Bytes);
	virtual void NetCopy_PlayDeath(const FRTSNetDeathLook& Look, float LateSeconds) override;
	uint8 NetCopy_ReadBurning() const;
	void NetCopy_ApplyBurning(uint8 Flags);
	ATankMaster(const FObjectInitializer& ObjectInitializer);

	virtual UShieldComponent* GetShield() const override { return M_ShieldComponent.Get(); }

	/** @return True when the blueprint carries a harvester component; known from post init components on. */
	bool GetHasHarvesterComponent() const;

	/** @brief Kept up to date by UAmmoCookOffBehaviour so the death event knows whether ammunition was burning. */
	void SetIsAmmoCookingOff(const bool bIsCookingOff) { bM_IsAmmoCookingOff = bIsCookingOff; }

	/**
	 * @brief A flanking penetration set off the ammunition: starts the cook-off so the killing hit that follows plays
	 * the cook-off death (turret toss).
	 * @return False when cook-offs are disabled on this tank or it is already dead; the caller then deals normal damage.
	 */
	bool StartAmmoDetonation();

	/**
	 * @brief An overmatching hit set off the fuel: starts the engine fire so the killing hit that follows plays the
	 * fuel explosion death.
	 * @return False when engine fires are disabled on this tank or it is already dead; the caller then plays the regular
	 * death.
	 */
	bool StartFuelDetonation();

	/** @brief Testing aid: starts this tank's ammo cook-off and kills it at once, so the cook-off death can be watched. */
	UFUNCTION(BlueprintCallable, Category="Death|Debug")
	void Debug_DieDuringAmmoCookOff();

	/** @brief Kept up to date by UTankEngineFireBehaviour so the death event knows whether the engine was burning. */
	void SetIsEngineBurning(bool bIsBurning);
	bool GetIsEngineBurning() const
	{
		return bM_IsEngineBurning;
	}

	/** @brief Direct incendiary hits bypass shell odds without refreshing an existing fire. */
	void IgniteEngineIfUnlit();

	void SetFuelLeakVisible(const bool bVisible)
	{
		bM_NetFuelLeak = bVisible;
	}
	bool GetIsFuelLeakVisible() const
	{
		return bM_NetFuelLeak;
	}

	/** @brief Testing aid: sets this tank's engine on fire and kills it at once, so the fuel explosion can be watched. */
	UFUNCTION(BlueprintCallable, Category="Death|Debug")
	void Debug_DieDuringEngineFire();

	/** @brief Testing aid: sets this tank's engine on fire without killing it, so the fuel leak can be watched. */
	UFUNCTION(BlueprintCallable, Category="Death|Debug")
	void Debug_StartEngineFire();

	/**
	 * @brief The tank went through the ice (UFrozenLakeIceSubsystem) and lies under it: dies where it is with the
	 * quiet scavenging death, so the game state, selection and AI are cleaned up like any other death.
	 */
	void DieSunkThroughIce();

	/**
	 * @brief The Purple Death has this vehicle for good: it holds still, takes no orders, no hits and no selection.
	 * Host and guest; on the host the caller lowers it into the ground and then calls DieSwallowed.
	 */
	void BeginSwallowed();
	/** @brief Host: the vehicle is lost without an explosion, a wreck or an escaping crew. */
	void DieSwallowed();
	bool GetIsSwallowed() const { return bM_IsSwallowed; }

	/**
	 * @brief Says what carries this vehicle. While it is not on the ground nothing steers round it and it runs over
	 * nobody; below the ground nothing sees it or can aim at it either. The caller moves it and switches its collision.
	 * @note Host and guest. Below the ground its engine flag CanBeDamaged is off; surfacing gives back the old value.
	 */
	void SetFooting(EVehicleFooting NewFooting);
	EVehicleFooting GetFooting() const { return M_Footing; }
	bool GetIsOnGround() const { return M_Footing == EVehicleFooting::OnGround; }
	bool GetIsUnderGround() const { return M_Footing == EVehicleFooting::UnderGround; }

	/**
	 * @brief Testing aid: kills this tank with a regular death of the given variant, as if a projectile flying along
	 * KillShotDirection hit it (zero for a death without a killing projectile).
	 * @param Variant The regular death to play; overrides the shuffle for this death only.
	 * @param KillShotDirection Travel direction of the pretend killing projectile.
	 */
	UFUNCTION(BlueprintCallable, Category="Death|Debug")
	void Debug_DieRegularDeath(ERegularDeathVariant Variant, FVector KillShotDirection);

	/**
	 * @brief Runs for every actor this tank's death spawns (its wreck), after the death effects started on it.
	 * The hook is copied when the death starts, so it still runs if the tank is gone before the wreck loads.
	 * @param Hook Called with each spawned actor; pass an empty function to clear it.
	 */
	void SetWreckSpawnedHook(TFunction<void(AActor*)> Hook) { M_WreckSpawnedHook = MoveTemp(Hook); }

	/**
	 * @brief Adds a hook that runs after the one SetWreckSpawnedHook sets; SetWreckSpawnedHook never clears it, so
	 * a mission that sets or clears its own hook keeps the owner of this one (a convoy) informed.
	 * @param Hook Called with each spawned actor.
	 */
	void AddWreckSpawnedHook(TFunction<void(AActor*)> Hook);

	/**
	 * @brief Called by the aircraft right before it takes the tank it carries down with it: the wreck of this death
	 * falls to the ground (UWreckAirFallComponent) and no crew climbs out of it.
	 * @param CarrierVelocity Velocity of the aircraft; the wreck keeps the horizontal part.
	 */
	void SetDiesAsAircraftCargo(const FVector& CarrierVelocity) { M_AirCargoDeathVelocity = CarrierVelocity; }

	/** @brief Records the travel direction of a killing projectile for the regular death's debris. */
	virtual float TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator,
	                         AActor* DamageCauser) override;

	// ---- Vehicle modules ----

	/**
	 * @brief Runs once per committed native module batch: counts, behaviours, CrewRepair, card, icons,
	 * announcements and Blueprint events. Called by this tank's UArmorCalculation only.
	 */
	void OnModuleStateBatchCommitted(const FModuleChangeBatch& Batch);

	/** @brief Re-synchronizes a module's behaviour context after its mesh binding changed. */
	void OnModuleBindingChanged(int32 SlotIndex);
	/** @brief Rebinds active mounted effects when a turret or hull weapon is installed. */
	void RefreshMountedModuleBehaviours();

	/**
	 * @brief Receipt of one accepted ordinary healing transaction; picks the single module repair
	 * milestone of this heal (full service, red -> yellow recovery or nothing).
	 */
	void OnHealthHealingApplied(const FHealthHealingReceipt& Receipt);

	/** @return True when hull health and every installed module are at maximum. */
	UFUNCTION(BlueprintPure, Category = "Vehicle Modules")
	bool GetIsVehicleFullyRepaired() const;

	UFUNCTION(BlueprintPure, Category = "Vehicle Modules")
	UArmorCalculation* GetVehicleModuleArmor() const { return M_ModuleArmor.Get(); }

	/** @return Total crew seconds needed to make every damaged or destroyed module healthy. */
	UFUNCTION(BlueprintPure, Category = "Vehicle Modules")
	float GetRemainingCrewRepairSeconds() const;

	UFUNCTION(BlueprintPure, Category = "Vehicle Modules")
	int32 GetCrewRepairTargetModuleId() const { return M_CrewRepairState.CurrentModuleId; }


	/** @brief Module health fractions, coverage, finishing work and roll serial for tactical persistence. */
	UFUNCTION(BlueprintCallable, Category = "Vehicle Modules")
	FVehicleModuleSaveData ExportVehicleModuleSaveData() const;

	/**
	 * @brief Applies saved module state after module finalization; never resumes crew work or replays events.
	 * @param SaveData Data exported from a tank with the same module setup.
	 * @return True if the data matched this tank and was applied, or was queued until initial turret
	 * registration and module finalization complete (a later mismatch reports an error).
	 */
	UFUNCTION(BlueprintCallable, Category = "Vehicle Modules")
	bool ImportVehicleModuleSaveData(const FVehicleModuleSaveData& SaveData);

	virtual bool GetIsCrewRepairActive() const override;

	// ---- Mounted weapon lock shared by CrewRepair, stuns and module behaviours ----

	/** @brief Disables every turret and hull weapon until all lock sources released their lock. */
	void AcquireMountedWeaponLock(UObject* Source);

	/**
	 * @brief Releases one lock source; weapons auto-engage again only when no other source holds a lock.
	 * @param Source The object that acquired the lock.
	 * @param bUseLastTargetOnRestore Forwarded to auto-engage when this was the last lock.
	 */
	void ReleaseMountedWeaponLock(UObject* Source, bool bUseLastTargetOnRestore);

	bool GetHasMountedWeaponLock() const;

	// ---- Mobility restrictions applied by behaviours (e.g. damaged running gear or engine) ----

	/**
	 * @brief Registers or replaces one source's mobility restriction; sources combine by minimum, not product.
	 * @param Source Restricting object, e.g. a vehicle module behaviour.
	 * @param TravelSpeedMultiplier Allowed fraction of travel speed; 0 removes powered travel.
	 * @param TurnRateMultiplier Allowed fraction of path-following turning; 0 removes powered turning.
	 * @param AccelerationMultiplier Allowed fraction of tracked drive acceleration.
	 */
	void SetMobilityRestriction(UObject* Source, float TravelSpeedMultiplier, float TurnRateMultiplier,
	                            float AccelerationMultiplier = 1.f);

	/** @brief Removes only this source's restriction; the remaining sources are recomposed. */
	void ClearMobilityRestriction(const UObject* Source);

	void SetAudioCompsDisabled(const bool bDisable);

	/**
	 * @brief Hooks a gun of the same player on without an order, however far away it is; for guns that arrive hooked.
	 * @param TeamWeaponController Squad of the gun; its crew takes the seats of this vehicle.
	 * @return False while the gun or the crew is not ready, and when this vehicle has no free hook or too few seats.
	 */
	bool TryTowTeamWeaponAtOnce(class ATeamWeaponController& TeamWeaponController);

	virtual void PropagateNewAggroStance(const ERTSAggroBehaviour NewStance) final;
	virtual void PropagateNewTargetPreference(const ETargetPreference TargetPreference) final;
	ETargetPreference GetTargetPreference();
	void SetTargetPreferenceForAllWeapons(const ETargetPreference NewPreference);

	// virtual because TargetAcquistion component on tracked tank
	virtual void SetAggroStance(const ERTSAggroBehaviour NewStance);
	// virtual because TargetAcquistion component on tracked tank
	virtual ERTSAggroBehaviour GetEngagementStance() const;

	// Controller is set with OnPosses on AITankMaster.
	void SetAIController(AAITankMaster* NewController) { AITankController = NewController; }

	UFUNCTION(BlueprintCallable, BlueprintPure, Category="TankMaster")
	inline AAITankMaster* GetAIController() const { return AITankController; };

	UFUNCTION(BlueprintCallable)
	virtual USkeletalMeshComponent* GetTankMesh() const;

	/** @return Where the engine fire burns (or would burn) on this tank; the rear top of the hull as a fallback. */
	FVector GetEngineWorldLocation() const;

	float GetTurnRate() const { return TurnRate; }


	/** @param NewTurnRate The new turn rate used on this vehicle and the track physics movement. */
	virtual void UpgradeTurnRate(const float NewTurnRate);

	/**
	 * @brief Blueprint access to the turn rate (degrees per second) for variants; call after the tank's init
	 * (InitTrackedTank) or it is overwritten. Prefer VariantMobilityMultipliers.TurnRateMultiplier.
	 * @param NewTurnRate The new turn rate, above 0.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "TankMaster|Mobility")
	void SetVehicleTurnRate(const float NewTurnRate);

	UFUNCTION(BlueprintPure, Category = "TankMaster|Mobility")
	float GetVehicleTurnRate() const { return TurnRate; }

	// Variant child BPs set these in their class defaults (e.g. the Sd.Kfz. 234/3 Stummel Assault: speed and
	// reverse 0.7, turn rate 0.75).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "TankMaster|Mobility")
	FTankVariantMobilityMultipliers VariantMobilityMultipliers;

	// Variant child BPs that carry explosives blast harder and add their own explosion on death.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "TankMaster|Death")
	FVehicleDeathBlastVariant DeathBlastVariant;

	const FVehicleDeathBlastVariant& GetDeathBlastVariant() const { return DeathBlastVariant; }

	inline float GetTankCornerOffset() const { return M_CornerOffset; }

	/**
	 * Propagates the amount of health after reaching a certain threshold.
	 * @param PercentageLeft Enum level of percentage health that is left.
	 * @param bIsHealing
	 */
	virtual void OnHealthChanged(const EHealthLevel PercentageLeft, const bool bIsHealing) override;

	inline TArray<ACPPTurretsMaster*> GetTurrets() const { return Turrets; };
	inline TArray<UHullWeaponComponent*> GetHullWeapons() const { return HullWeapons; }

	/** @brief Field kit traverse boost; kept on the tank so turrets registered or swapped later get it too. */
	void SetFieldKitTraverseMultiplier(const float Multiplier);
	float GetFieldKitTraverseMultiplier() const { return M_FieldKitTraverseMultiplier; }
	virtual float GetVehicleHighestWeaponRange() const;

	virtual ERTSNavAgents GetRTSNavAgentType() const override { return NavAgentType; }

	// -----Start overwrite cargo interface-----
	virtual void OnSquadRegistered(ASquadController* SquadController) override;
	virtual void OnCargoEmpty() override;
	// -----End overwrite cargo interface-----

	virtual void GetAimOffsetPoints(TArray<FVector>& OutLocalOffsets) const override;
	virtual bool GetDoAimOffsetPointsChange() const override { return bM_HasHadAimPointLift; }

	/**
	 * @brief Lifts the points weapons aim at, such as while the hull is part in the ground; 0 ends it.
	 * @param LiftCm In the space of the vehicle.
	 */
	void SetAimPointLift(float LiftCm);
	virtual void ExecuteDetachTowCommand() override;
	virtual void OnActorBeingTowed(AActor* TowingVehicle, UVehicleTowComponent* TowComp) override;

	/**
	 * @brief Called by the AI controller when the drive started by TryStartTowApproachMove ends, whatever the result:
	 * hooks the target when it is in tow range now, otherwise drives again or gives up after a few attempts.
	 * @param CommandExecutionSerial Serial of the tow command execution that issued the drive.
	 */
	void OnTowApproachMoveFinished(const uint64 CommandExecutionSerial);

	/**
	 * @brief Called by the AI controller when a drive of a bridge order ends, whatever the result.
	 * @param CommandExecutionSerial Serial of the command execution that issued the drive.
	 */
	virtual void OnBridgeDriveFinished(const uint64 CommandExecutionSerial) {}

	// For mission programming.
	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void ChangeAbilityCooldown(const EAbilityID AbilityId, const float NewCooldown, const int32 Subtype);

	/** @brief Restores turret and hull weapon auto-engage after temporary aircraft transport disabling. */
	void EnableWeaponsAfterAircraftDrop();

	UFUNCTION(BlueprintCallable, Category="Turrets")
	void SetTurretsDisabled();

	/** Set by UDugInContactWarningSubsystem while this dug-in tank should report its shots and hits to it. */
	void SetReportsDugInContact(const bool bReportsContact) { bM_ReportsDugInContact = bReportsContact; }

protected:
	bool GetIsNetTankClient() const
	{
		return bM_NetTankClient;
	}

	virtual void GatherCurrentMovement() override;

	/**
	 * @brief Lets a subclass keep animating while off screen (a nomadic truck that deploys or packs up): disabled,
	 * every optimised component is set as if in view and stays so until enabled again.
	 */
	void SetUnitOptimizationEnabled(const bool bEnable);

	/** @return False for vehicles with no crew to throw out, such as a nomadic vehicle deployed as a building. */
	virtual bool GetCanThrowCrewOnDeath() const;

	/** @return How many crew can bail out of this vehicle's wreck; by subtype unless a subclass knows better. */
	virtual ECrewEscapeSizeClass GetCrewEscapeSizeClass() const;

	/** @return True when the crew that bails out is Soviet (PPSh) rather than German (MP40). */
	virtual bool GetIsSovietCrew() const;

	/** @return True when an ammo cook-off was burning as this tank died; branch on it in BP_OnUnitDies. */
	UFUNCTION(BlueprintPure, Category="Death")
	bool GetDiedWhileAmmoCookingOff() const { return bM_DiedWhileAmmoCookingOff; }

	/** @return True when an engine fire was burning as this tank died. */
	UFUNCTION(BlueprintPure, Category="Death")
	bool GetDiedWhileEngineBurning() const { return bM_DiedWhileEngineBurning; }

	/**
	 * @brief Ammo cook-off death: spawns the wreck like DestroyAndSpawnActors, then blows the wreck turret off with
	 * physics and leaves an ammo fire in the open hull. Tuned per tank in TurretTossSettings.
	 * @param SpawnParams Same wreck list as DestroyAndSpawnActors.
	 * @param CollapseFX Same FX as DestroyAndSpawnActors.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="Death")
	void DestroyAndSpawnActorsWithTurretToss(const FDestroySpawnActorsParameters& SpawnParams, FCollapseFX CollapseFX);

	/**
	 * @brief Every tank Blueprint spawns its wreck here; a cook-off death tosses the turret and an engine fire death
	 * explodes the fuel automatically.
	 */
	virtual void DestroyAndSpawnActors(const FDestroySpawnActorsParameters& SpawnParams, FCollapseFX CollapseFX) override;

	/**
	 * @brief Allows module state reactions to distinguish damage from repair.
	 * @param Change Copied transition, including the shell responsible for damage-driven state changes.
	 */
	void OnVehicleModuleStateChanged(const FModuleStateChange& Change);

	/**
	 * @brief Lets tank Blueprints react once to committed module state transitions.
	 * @param ModuleType Type of the instance whose state changed.
	 * @param NewState Committed Healthy, Damaged or Destroyed state.
	 * @param RemainingModuleHp Absolute remaining module HP, clamped to [0, MaxHp].
	 * @param ChangeCause Damage or the repair operation responsible for the transition; load events are suppressed.
	 * @note DO NOT CALL, use OnVehicleModuleStateChanged instead!
	 */
	UFUNCTION(BlueprintImplementableEvent, Category = "Vehicle Modules")
	void BPOnVehicleModuleStateChanged(
		EVehicleModuleTypes ModuleType,
		EVehicleModuleState NewState,
		float RemainingModuleHp,
		EModuleChangeCause ChangeCause);

	virtual void Tick(float DeltaSeconds) override;

	/** For vehicles that C++ sets up: runs where the others start themselves in their Blueprint's BeginPlay. */
	virtual void BeginPlay_SetupNativeVehicle() {}
	virtual void BeginPlay() override;
	/**
	 * @brief Called by the engine's KillZ check (see URTSKillZSubsystem) once the unit has fallen through the world.
	 * Puts it back on the ground instead of the engine's plain Destroy, which would skip the death path; a unit with
	 * nowhere to stand, or one that keeps falling, dies the normal way.
	 */
	virtual void FellOutOfWorld(const UDamageType& DamageType) override;

	// Times this vehicle was put back on the ground after falling through the world.
	int32 M_FellOutOfWorldRecoveries = 0;
	// World time of the last recovery; physics runs async, so the fall can still be reported a few frames after it.
	double M_LastFellOutOfWorldRecoverySeconds = -1.0;

	virtual void CheckForUpgrades();

	virtual void BeginDestroy() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void UnitDies(const ERTSDeathType DeathType) override;
	virtual bool GetShouldIgnoreCommandCompletion(EAbilityID AbilityFinished) override;
	void CheckIfUpsideDown();
	/** @return True when the springs of the vehicle turn it back up smoothly; else it has to be set upright at once. */
	virtual bool TryRightSmoothly() { return false; }

	virtual void PostInitializeComponents() override;

	/**
	 * @brief Set up the action this tank should perform at the start of the game.
	 * @param TargetActor Optional target actor for actor-driven abilities.
	 * @param TargetLocation Location to use for location-driven abilities.
	 * @param EndRotation
	 * @param StartGameAbility Ability to execute on the next frame after begin play.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void SetTankStartGameAction(AActor* TargetActor, const FVector TargetLocation, const FRotator EndRotation,
	                            const EAbilityID StartGameAbility);

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="AimOffset")
	TArray<FVector> AimOffsetPoints = {
		FVector(0, 0, 100), FVector(-50, 0, 100),
		FVector(0, 25, 100), FVector(0, -25, 100)
	};

	// Defines which version of ANavData (Different instances of RecastNavMesh) this pawn can use.
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite)
	ERTSNavAgents NavAgentType = ERTSNavAgents::LightTank;
	float M_AimPointLiftCm = 0.f;
	// Stays set: weapons that read lifted points must read them again once the lift has ended.
	bool bM_HasHadAimPointLift = false;
	bool bM_AttackGroundActive;
	FVector M_AttackGroundLocation;

	UFUNCTION(BlueprintCallable, Category="Turrets")
	void SetTurretsToAutoEngage(const bool bUseLastTarget);


	// The turrets mounted on this tank.
	UPROPERTY()
	TArray<ACPPTurretsMaster*> Turrets;

	// The Hull Weapons mounted on this tank.
	UPROPERTY()
	TArray<UHullWeaponComponent*> HullWeapons;

	/**
	 * @brief Adds the provided turret to the array keeping track of all turrets on this tank.
	 * Turret and Weapon vehicle modules are not set up here; turrets install those themselves after BeginPlay.
	 */
	UFUNCTION(BlueprintCallable)
	inline void SetupTurret(ACPPTurretsMaster* NewTurret)
	{
		Turrets.Add(NewTurret);
		if (NewTurret)
		{
			NewTurret->OnSetupTurret(this);
			NewTurret->SetFieldKitTraverseMultiplier(M_FieldKitTraverseMultiplier);
			// Newly spawned or swapped turrets inherit an active weapon lock.
			if (GetHasMountedWeaponLock())
			{
				NewTurret->DisableTurret();
			}
			RefreshMountedModuleBehaviours();
		}
	}

	void RemoveTurret(ACPPTurretsMaster* TurretToRemove);

	/** @brief Adds the provided HullWeapon to the array keeping track of all HullWeapons on this tank. */
	UFUNCTION(BlueprintCallable)
	void SetupHullWeapon(UHullWeaponComponent* NewHullWeapon);


	/**
	 * @brief Sets up the collision for the mesh attached to the tracks.
	 * Will only interact with traces for visibility.
	 * @param MeshToSetup The mesh to setup the collision for.
	 * @param bIsHarvester
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void SetupCollisionForMeshAttachedToTracks(UMeshComponent* MeshToSetup, const bool bIsHarvester = false) const;

	// Used to affect navmesh when stationary.
	UPROPERTY(BlueprintReadWrite, EditDefaultsOnly, Category = "Components")
	URTSNavCollision* RTSNavCollision;


	UPROPERTY(VisibleDefaultsOnly, BlueprintReadOnly, Category="Reference")
	UBehaviourComp* BehaviourComponent;

	UPROPERTY(EditDefaultsOnly, Category="Behaviour")
	TArray<TSubclassOf<UBehaviour>> OnMovementBehaviour;

	bool GetIsValidBehaviourComponent() const;
	/**
	 * @brief the AIController of this tank
	 * contains behaviour tree logic, like tank movement
	 */
	UPROPERTY()
	AAITankMaster* AITankController;

	// Called when the last command was terminated and the unit has no new commands in the queue.
	virtual void OnUnitIdleAndNoNewCommands() override;

	/**
	 * @brief Implemented in derived blueprint to run a BT on the AI.
	 * @pre TargetLocation is set in the AIController.
	 */
	UFUNCTION(BlueprintImplementableEvent)
	void ExecuteCommandMoveBP(const bool Reverse);

	/** @brief Orders a movement command towards the TargetLocation */
	UFUNCTION(BlueprintImplementableEvent)
	void ExecuteAttackMoveBP(const FVector TargetLocation);


	// COMMAND INTERFACE OVERWRITES ------------------------------------------------------------------------------------

	virtual void ExecuteStopCommand() override;
	virtual void OnCommandExecutionStarting(EAbilityID AbilityStarting) override;

	/** @copydoc ICommands::ExecuteAttackCommand
	 * Sets all Turrets to engage the specified target.
	 */
	virtual void ExecuteAttackCommand(AActor* Target) override;

	/** @copydoc ICommands::ExecuteMoveCommand
	 * Moves to the specified location.
	 * Sets all Turrets to engage freely.
	 */
	virtual void ExecuteMoveCommand(const FVector MoveToLocation) override;

	/** @copydoc ICommands::TerminateAttackCommand
	 * Sets all turrets to freely search for targets.
	 */
	virtual void TerminateAttackCommand() override;

	/** @copydoc ICommands::TerminateMoveCommand */
	virtual void TerminateMoveCommand() override;

	virtual void ExecuteReverseCommand(const FVector ReverseToLocation) override;
	virtual void TerminateReverseCommand() override;


	virtual void ExecuteAttackGroundCommand(const FVector GroundLocation) override;
	virtual void TerminateAttackGroundCommand() override;

	virtual void ExecuteAimAbilityCommand(const FVector TargetLocation, const EAimAbilityType AimAbilityType) override;
	virtual void TerminateAimAbilityCommand(const EAimAbilityType AimAbilityType) override;
	virtual void ExecuteAttachedWeaponAbilityCommand(const FVector TargetLocation,
	                                                 const EAttachWeaponAbilitySubType
	                                                 AttachedWeaponAbilityType) override;
	virtual void
	TerminateAttachedWeaponAbilityCommand(const EAttachWeaponAbilitySubType AttachedWeaponAbilityType) override;
	virtual void ExecuteTurretSwapCommand(const ETurretSwapAbility TurretSwapAbilityType) override;
	virtual void TerminateTurretSwapCommand(const ETurretSwapAbility TurretSwapAbilityType) override;
	virtual void ExecuteCancelAimAbilityCommand(const EAimAbilityType AimAbilityType) override;
	virtual void TerminateCancelAimAbilityCommand(const EAimAbilityType AimAbilityType) override;

	UFUNCTION(BlueprintImplementableEvent, Category="Commands")
	void BP_ExecuteTurretSwapCommand(const ETurretSwapAbility TurretSwapAbilityType);

	UFUNCTION(BlueprintImplementableEvent, Category="Commands")
	void BP_TerminateTurretSwapCommand(const ETurretSwapAbility TurretSwapAbilityType);

	virtual void SetUnitToIdleSpecificLogic() override;

	/** @copydoc ICommands::StopBehaviourTree()
	 * Is the same for all derived classes (they used derive AAITankMaster controllers.
	 */
	virtual void StopBehaviourTree() override final;

	/** @copydoc ICommands::TerminateAttackCommand */
	virtual void ExecuteRotateTowardsCommand(const FRotator RotateToRotator, const bool IsQueueCommand) override;
	virtual void TerminateRotateTowardsCommand() override;

	virtual UHarvester* GetIsHarvester() override final;
	// Start the Behaviour tree in blueprints.
	virtual void ExecuteHarvestResourceCommand(ACPPResourceMaster* TargetResource) override;
	virtual void TerminateHarvestResourceCommand() override;

	// Harvesters with the Harvester Scavenging technology strip wrecks (UHarvesterScavengeComponent).
	virtual void ExecuteScavengeObject(AActor* TargetObject) override;
	virtual void TerminateScavengeObject() override;

	virtual void ExecuteReturnCargoCommand(AActor* PlayerChosenDropOffActor) override final;
	virtual void TerminateReturnCargoCommand() override final;
	virtual void ExecuteExitCargoCommand() override final;

	virtual void ExecuteTowActorCommand(AActor* TowTargetActor, const ETowedActorTarget TowSubtype) override;
	virtual void TerminateTowActorCommand() override;

	/**
	 * @brief Lets vehicles drive to a tow target as part of the tow command, ending the drive once in tow range
	 * instead of on the target itself, which a vehicle cannot reach and would circle around.
	 * @param TowTargetLocation Where the tow target stands.
	 * @param ApproachAcceptanceRadius Distance to the target at which the drive is done.
	 * @return False when this vehicle has no such drive; the tow command then queues a plain move and a new tow.
	 */
	virtual bool TryStartTowApproachMove(const FVector& TowTargetLocation, const float ApproachAcceptanceRadius);
	virtual void TerminateDetachTowCommand() override;
	virtual void ExecuteCrewRepairCommand(ECrewRepairAbilityType Subtype) override;
	virtual void TerminateCrewRepairCommand(ECrewRepairAbilityType Subtype) override;
	bool TryTowTeamWeaponInstant(class ATeamWeaponController* TeamWeaponController, class ATeamWeapon* TeamWeaponActor);

	// For the harvester that uses resources that are stored in the harvester component.
	// This function is used to adust the visuals of the harvester depending on the amount of resources stored.
	virtual void OnResourceStorageChanged(int32 PercentageResourcesLeft, const ERTSResourceType ResourceType) override;
	virtual void OnResourceStorageEmpty() override;

	UFUNCTION(BlueprintImplementableEvent, Category="Harvester")
	void OnResourceStorageChangedBP(int32 PercentageResourcesLeft, const ERTSResourceType ResourceType);

	// How fast this tank turns, used in derived blueprints for navigation logic.
	UPROPERTY(VisibleDefaultsOnly, BlueprintReadOnly)
	float TurnRate = 30;

	// Called when the tank completed a rotation command which was not issued from the command queue but somewhere else.
	virtual void OnFinishedStandaloneRotation();

	// Stops any current rotation logic being executed.
	void StopRotating();

	/**
	 * @brief ITurretOwner function: to get the player for the turret
	 * @return The number of the player that owns this tank.
	 * @note This is an ITurretOwner function.
	 */
	virtual int GetOwningPlayer() override final;

	/**
	 * @brief Moves the tank closer to the TurretTarget
	 * If the tank is not ordered directly by the player to move somewhere else.
	 * @param TargetLocation The location of the target the turret is aiming at.
	 * @param CallingTurret The turret that is out of range.
	 * @note This is an ITurretOwner function.
	 */
	virtual void OnTurretOutOfRange(
		const FVector TargetLocation,
		ACPPTurretsMaster* CallingTurret) override;

	/**
	 * @brief Stops the tank movement towards the previous target location
	 * if the current ability is either idle or attack.
	 * @param CallingTurret The turret that is in range.
     * @note This is an ITurretOwner function. 
	 */
	virtual void OnTurretInRange(ACPPTurretsMaster* CallingTurret) override;
	virtual void OnHullWeaponOutOfRange(
		const FVector TargetLocation,
		UHullWeaponComponent* CallingHullWeapon) override;
	virtual void OnHullWeaponInRange(UHullWeaponComponent* CallingHullWeapon) override;

	virtual void OnCancelMovementToGetInRangeOfTurret();

	/** @return Whether the vehicle is held in place (dug in); its weapons then never drive it toward a target. */
	virtual bool GetIsAnchoredInPlace() const { return false; }

	/** @return Whether the vehicle tows something or is towed now. */
	bool GetIsInTow() const;
	/** @return False while parts of the vehicle are folded out where the hitch or the towed gun would be. */
	virtual bool GetMayHitchNow() const { return true; }

	/**
	 * @brief Called when a turret killed the target given.
	 * Executes the next Command in the queue.
	 * @param CallingTurret The turret that destroyed its target.
	 * @param CallingHullWeapon
	 * @param DestroyedActor The actor that was destroyed. may be null.
	 * @param bWasDestroyedByOwnWeapons
	 * @note This is an ITurretOwner function.
	 */
	virtual void OnMountedWeaponTargetDestroyed(
		ACPPTurretsMaster* CallingTurret,
		UHullWeaponComponent* CallingHullWeapon, AActor* DestroyedActor,
		const bool bWasDestroyedByOwnWeapons) override final;

	virtual void OnFireWeapon(ACPPTurretsMaster* CallingTurret) override;
	virtual void OnProjectileHit(const bool bBounced) override;

	virtual void OnTankKilledAnyActor(AActor* KilledActor);

	/** Bound to URTSComponent::OnUnitEnteredCombat: armed vehicles call the contact with a voice line. */
	void OnRTSComponentEnteredCombat();

	/**
	 * Called by turret to be able to rotate the turret back to the base position.
	 * @return The world rotation of the tank.
	 * @note This is an ITurretOwner function.
	 */
	virtual FRotator GetOwnerRotation() const override;

	/**
	 * Set the offset used by the ai controller when path finding.
	 * @param Offset The offset the tank will use to offset from corners.
	 */
	void SetTankCornerOffset(const float Offset) { M_CornerOffset = Offset; }


	bool CheckTurretIsValid(ACPPTurretsMaster* TurretToCheck) const;

	/**
	 * @return Whether the AIcontroler is valid.
	 * @note Will attempt to repair the reference if invalid.
	 */
	bool GetIsValidAIController();

	/**
	 * @brief Does proper error reporting if the RTSNavCollision component is not valid.
	 * @return Whether the RTSNavCollision is valid.
	 */
	bool GetIsValidRTSNavCollision() const;

	bool bWasLastMovementReverse = false;


	bool GetIsValidHullWeapon(const UHullWeaponComponent* HullWeapon) const;

	UFUNCTION(BlueprintCallable, NotBlueprintable, BlueprintPure)
	USpatialVoiceLinePlayer* GetSpatialVoiceLinePlayer() const { return M_SpatialVoiceLinePlayer; }

	bool GetIsValidSpatialVoiceLinePlayer() const;

	virtual EAnnouncerVoiceLineType OverrideAnnouncerDeathVoiceLine(const EAnnouncerVoiceLineType OriginalLine) const;

	/**
	 * @brief Lets kinematic and physics-driven tanks decide completion from the motion they actually apply.
	 * @param RemainingYawDegrees Signed shortest yaw still required.
	 * @param DeltaSeconds Time available for this rotation update.
	 * @return True only when the vehicle has physically completed the requested rotation.
	 */
	virtual bool ApplyRotateTowardsStep(const float RemainingYawDegrees, const float DeltaSeconds);

private:
#if WITH_DEV_AUTOMATION_TESTS
	friend struct FVehicleModuleTestAccess;
	friend class FRTSNetTankVelocityTest;
#endif

	bool bM_NetTankClient = false;

	// Electric Turret Drive kit: pushed to every turret in SetupTurret, 1 when no kit is researched.
	float M_FieldKitTraverseMultiplier = 1.f;

	// ---- Vehicle module integration ----
	/** @brief Signals that Blueprint finished installing hull modules; turret modules join before HP is finalized.
	 * @note BeginPlay_OnModulesComplete_FinalizeVehicleModules: call in the tank Blueprint after module and armor setup.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable)
	void BeginPlay_OnModulesComplete_FinalizeVehicleModules();
	void BeginVehicleModuleFinalization(UArmorCalculation* ArmorCalculation);
	void FinalizeVehicleModulesAfterTurretRegistration();
	void BeginPlay_InitVehicleModuleBindings();
	bool GetIsValidModuleArmor() const;
	bool GetIsValidVehicleModuleSubsystem() const;
	void RefreshModuleRepairCounts();
	void SyncModuleBehaviour(const FModuleStateChange& Change);
	void SyncModuleBehaviourForSlot(int32 SlotIndex);
	void OnModuleBehavioursApplied();
	void PublishModuleIconChanges(const FModuleChangeBatch& Batch) const;
	void PublishModuleBlueprintEvents(const FModuleChangeBatch& Batch);
	void AnnounceModuleTransitions(const FModuleChangeBatch& Batch);
	void OnTankMaxHealthChanged(float OldMaxHealth, float NewMaxHealth);
	void CleanupVehicleModuleBindings();
	
	// ------------ Module Damaged Updates -------------------- //
	void OnModuleEngineDamaged(
		const FModuleStateChange& Change, const float RemainingModuleHp, const bool bIsChangeToDamagedState);
	/**
	 * @brief Ignites the selected tank fire only when a damaging engine transition wins its shell-specific roll.
	 * @param EngineState Damaged or Destroyed state reached by the engine.
	 * @param ShellType Shell that caused this transition; HE and HEAT have their own chances.
	 * @return True when a configured fire behaviour was added or refreshed.
	 */
	bool StartEngineFireChance(EVehicleModuleState EngineState, EWeaponShellType ShellType);
	bool AddEngineFireBehaviour();
	TSubclassOf<UTankEngineFireBehaviour> GetEngineFireBehaviourClass() const;
	bool StartAmmoCookOffChance(EVehicleModuleState AmmoState);
	TSubclassOf<UAmmoCookOffBehaviour> GetAmmoCookOffBehaviourClass() const;

	// ---- Taken by the Purple Death ----
	bool bM_IsSwallowed = false;
	EVehicleFooting M_Footing = EVehicleFooting::OnGround;
	// CanBeDamaged of the actor from before it went below the ground.
	bool bM_CouldBeDamagedAboveGround = true;
	// In place of the Blueprint event of a death, which leaves a wreck.
	void EndSwallowedActor();
	// Swallowed, and its crew has no recording of a death: asking for one would cost an error report in that frame.
	bool GetIsSilentDeath() const;

	// ---- Ammo cook-off death ----
	bool bM_IsAmmoCookingOff = false;
	// Snapshot of bM_IsAmmoCookingOff taken as UnitDies starts, before teardown can remove the cook-off behaviour.
	bool bM_DiedWhileAmmoCookingOff = false;
	uint16 M_WreckSeed = 0;
	// Cache host packing between revisions. On copies this holds the initial field until module setup completes.
	mutable TArray<uint8> M_NetModuleBytes;
	mutable uint32 M_NetModuleRevision = 0;
	uint8 M_PendingBurning = 0;
	bool bM_NetFuelFire = false;
	bool bM_NetFuelLeak = false;
	bool bM_ReceivedBurning = false;
	void NetCopy_FlushModuleLook();
	void NoteTankDeath(ERTSDeathType DeathType);

	// True only while UDugInContactWarningSubsystem watches this dug-in tank; keeps the fire and damage hooks to one
	// bool check for every other tank.
	bool bM_ReportsDugInContact = false;

	// ---- Engine fire death ----
	bool bM_IsEngineBurning = false;
	// Snapshot of bM_IsEngineBurning taken as UnitDies starts, before teardown can remove the engine fire behaviour.
	bool bM_DiedWhileEngineBurning = false;

	/**
	 * @brief Spawns the wreck and starts the turret toss and/or the fuel explosion on it.
	 * @param bTossTurret The ammunition cooked off: throw the turret.
	 * @param bExplodeFuel The engine burned: blow the engine deck (or, with the toss, only add the fuel fire).
	 */
	void DestroyAndSpawnActorsWithDeathEffects(const FDestroySpawnActorsParameters& SpawnParams,
	                                          const FCollapseFX& CollapseFX, bool bTossTurret, bool bExplodeFuel);


	// ---- Regular death ----
	// Travel direction of the projectile whose damage is being applied right now; zero outside TakeDamage.
	FVector M_IncomingProjectileDirection = FVector::ZeroVector;
	// Snapshot of M_IncomingProjectileDirection taken as UnitDies starts: zero unless a projectile killed this tank.
	FVector M_KillShotDirection = FVector::ZeroVector;
	// Big blast whose damage is being applied right now; unset outside TakeDamage.
	FTankBlastTurretToss M_IncomingBlastToss;
	// Snapshot of M_IncomingBlastToss taken as UnitDies starts: set when a big blast killed this tank.
	FTankBlastTurretToss M_DiedBlastToss;

	// ---- Death as aircraft cargo ----
	// Velocity of the carrying aircraft; set only when this tank dies hanging under one, its wreck falls then.
	TOptional<FVector> M_AirCargoDeathVelocity;

	/** @brief The tank itself was shot while it hung under an aircraft that flies on. */
	void OnUnitDies_CheckIfCarriedByAircraft();

	/** @brief Calls BP_OnUnitDies and lets the wrecks fall that the event itself spawns (nomadic trucks). */
	void OnUnitDies_CallBpWithFallingWrecks(UWorld& World, ERTSDeathType DeathType);

	void RecordIncomingBlastToss(FDamageEvent const& DamageEvent);
	// Set by Debug_DieRegularDeath; the next regular death plays this variant instead of drawing one.
	TOptional<ERegularDeathVariant> M_DebugRegularDeathVariant;

	/** @brief Spawns the wreck of a death without cook-off or engine fire and adds the drawn variant to it. */
	void DestroyAndSpawnActorsWithRegularDeath(const FDestroySpawnActorsParameters& SpawnParams,
	                                           const FCollapseFX& CollapseFX);
	ERegularDeathVariant DrawRegularDeathVariant();

	// Optional per-instance reaction to the spawned wreck (see SetWreckSpawnedHook).
	TFunction<void(AActor*)> M_WreckSpawnedHook;
	// Hooks of AddWreckSpawnedHook; kept apart so SetWreckSpawnedHook cannot clear them.
	TArray<TFunction<void(AActor*)>> M_AddedWreckSpawnedHooks;

	/**
	 * @return Callback for FRTS_Collapse::OnDestroySpawnActors: runs Inner, throws the wreck's wheel parts
	 * (FWreckWheelToss), then copies of M_WreckSpawnedHook and M_AddedWreckSpawnedHooks.
	 * @param Inner Variant-specific dressing captured before the pawn disappears.
	 * @param Variant Host choice stored with the runtime remnant.
	 * @return Callback used when the wreck spawns, empty on a client awaiting the remnant.
	 */
	TFunction<void(AActor*)> MakeWreckSpawnedCallback(TFunction<void(AActor*, uint8, float)> Inner, uint8 Variant = 0) const;

	/** @brief Damages and knocks over the infantry around the hull (FVehicleDeathBlast); before the Blueprint event. */
	void OnUnitDies_DeathBlast(ERTSDeathType DeathType);

	/** @brief Wreck camera shake (URTSVehicleWreckShakeSubsystem) when the player is looking at this vehicle blowing up. */
	void OnUnitDies_WreckCameraShake(ERTSDeathType DeathType) const;

	/** @brief Throws crew ragdolls out of the top of the vehicle; runs before the Blueprint can destroy it. */
	void OnUnitDies_ThrowCrewBodies(ERTSDeathType DeathType) const;

	/** @return Whether the player can see this death; bodies nobody sees would only cost frames. */
	bool OnUnitDies_GetIsSeen() const;

	/** Reads what the crew escape needs from this death; null when no crew can bail out. */
	void OnUnitDies_BuildCrewEscapeRequest(ERTSDeathType DeathType);

	/**
	 * @brief Calls BP_OnUnitDies; with a crew escape pending it also catches the actors that event spawns, because
	 * some vehicles (nomadic trucks) spawn their wreck there instead of through DestroyAndSpawnActors.
	 */
	void OnUnitDies_CallBpWithWreckCapture(ERTSDeathType DeathType);

	// Shared by every actor this death spawns; the first wreck with hatch sockets takes it.
	TSharedPtr<FCrewEscapeRequest> M_CrewEscapeRequest;

	bool GetIsValidOptimizationComponent() const;

	// When set, M_CrewEscapeSizeClassOverride decides how many crew can bail out instead of the tank subtype;
	// for BPs whose subtype borrows another tank's data (the MS-1 BPs carry Tank_BT7).
	UPROPERTY(EditDefaultsOnly, Category="Death|Crew Escape", meta=(AllowPrivateAccess="true"))
	bool bM_OverrideCrewEscapeSizeClass = false;

	// The crew escape size class used when bM_OverrideCrewEscapeSizeClass is set.
	UPROPERTY(EditDefaultsOnly, Category="Death|Crew Escape",
		meta=(AllowPrivateAccess="true", EditCondition="bM_OverrideCrewEscapeSizeClass"))
	ECrewEscapeSizeClass M_CrewEscapeSizeClassOverride = ECrewEscapeSizeClass::VerySmall;

	// How the wreck turret is thrown when this tank dies during an ammo cook-off.
	UPROPERTY(EditDefaultsOnly, Category="Death|Turret Toss", meta=(AllowPrivateAccess="true"))
	FWreckTurretTossSettings M_TurretTossSettings;

	// How the fuel explodes and the wreck burns when this tank dies during an engine fire.
	UPROPERTY(EditDefaultsOnly, Category="Death|Engine Fire", meta=(AllowPrivateAccess="true"))
	FWreckEngineFireDeathSettings M_EngineFireDeathSettings;

	// How deaths without a cook-off or engine fire vary: wreck pose and char, chain reaction or debris burst.
	UPROPERTY(EditDefaultsOnly, Category="Death|Regular", meta=(AllowPrivateAccess="true"))
	FWreckRegularDeathSettings M_RegularDeathSettings;

	/** @return Yaw of the first mounted turret relative to the hull; 0 without turrets. */
	float GetLiveTurretYawOffset() const;

	/** @return The weight-class turret launch sound of this tank's cook-off behaviour; null when it has none. */
	USoundCue* GetCookOffTurretLaunchSound() const;
	void ShowModuleFirePopup(const FString& PopupText) const;
	void OnModuleAddOnArmorDamaged(
		const FModuleStateChange& Change, const float RemainingModuleHp, const bool bIsChangeToDamagedState);
	void PlayVoiceLineForDamageOnRadioIfSelected(const ERTSVoiceLine VlType, const bool bIsDestroyedModule) const;
	void OnModuleTracksDamaged(
		const FModuleStateChange& Change, const float RemainingModuleHp, const bool bIsChangeToDamagedState);
	void OnModuleAmmoDamaged(
		const FModuleStateChange& Change, const float RemainingModuleHp, const bool bIsChangeToDamagedState);
	void OnModuleTurretDamaged(
		const FModuleStateChange& Change, const float RemainingModuleHp, const bool bIsChangeToDamagedState);
	void OnModuleWeaponDamaged(
		const FModuleStateChange& Change, const float RemainingModuleHp, const bool bIsChangeToDamagedState);
	void OnModuleWheelsDamaged(
		const FModuleStateChange& Change, const float RemainingModuleHp, const bool bIsChangeToDamagedState);
	void OnModuleTransmissionDamaged(
		const FModuleStateChange& Change, const float RemainingModuleHp, const bool bIsChangeToDamagedState);
	void OnModuleFuelTankDamaged(
		const FModuleStateChange& Change, const float RemainingModuleHp, const bool bIsChangeToDamagedState);
	/**
	 * @brief A hit fuel tank can start the same tank fire as the engine, with its own tunable odds.
	 * @param FuelTankState Damaged or Destroyed state reached by the fuel tank.
	 * @param ShellType Shell that caused this transition; HE and HEAT have their own chances.
	 * @return True when a configured fire behaviour was added or refreshed.
	 */
	bool StartFuelFireChance(EVehicleModuleState FuelTankState, EWeaponShellType ShellType);

	// ---- Turret-driven module registration (called by ACPPTurretsMaster only) ----
	void AddPendingTurretModuleRegistration(ACPPTurretsMaster* Turret);
	void OnTurretReadyForModuleRegistration(ACPPTurretsMaster* Turret);
	void CancelTurretModuleRegistration(const ACPPTurretsMaster* Turret);
	bool GetHasUnprocessedTurretModuleRegistrations();
	// Non-const: the engine's AActor::IsUnitAlive is non-const.
	bool GetCanInstallTurretModules();
	void ProcessReadyTurretModuleRegistrations();
	void ScheduleInitialTurretDiscovery();
	void DiscoverInitialTurretsAndTryFinalize();
	TArray<ACPPTurretsMaster*> TakeReadyTurretsInMountOrder();
	void RegisterTurretModulesInMountOrder(const TArray<ACPPTurretsMaster*>& TurretsInMountOrder);
	bool RegisterModulesForTurret(ACPPTurretsMaster* Turret);
	void EnsureTurretModuleForMesh(UMeshComponent* TurretMesh);
	void AdoptDesignerWeaponModule(const ACPPTurretsMaster* Turret, UMeshComponent* TurretMesh);
	void UpdateAutoWeaponModule();
	bool FindLargestRegisteredTurretWeapon(FTankAutoWeaponModuleBinding& OutCandidate) const;
	bool GetIsAutoWeaponModuleBindingCurrent() const;
	void ApplyDeferredVehicleModuleSaveData();

	UPROPERTY()
	FTankTurretModuleRegistrationState M_TurretModuleRegistration;

	// ---- Ordinary healing milestones ----
	bool TryRecoverDestroyedModulesAfterHealing();
	// @return True when the finishing work is complete; performs no armor mutation.
	bool AccumulateFullModuleService(float Work);
	float GetCurrentFinishingWork() const;

	// ---- CrewRepair ----
	void InitializeCrewRepairAbilitySlot();
	void RefreshCrewRepairAbilityFromModuleState();
	FUnitAbilityEntry MakeCrewRepairAbilityEntry(ECrewRepairAbilityType Subtype) const;
	bool BeginCrewRepair();
	void AcquireCrewRepairRestrictions(UCommandData& CommandData);
	void StopVehicleForCrewRepair();
	bool StartCrewRepairTimer();
	void CrewRepairTick(uint32 SessionGeneration);
	bool SelectNextModuleForCrewRepair();
	void UpdateCrewRepairAfterModuleBatch();
	void FinishCrewRepair(ECrewRepairStopReason Reason);
	void PlayCrewRepairCompletedVoiceLine() const;
	void RestoreCrewRepairState();

	// ---- CrewRepair progress bar ----
	void ShowCrewRepairProgressBar();
	void SyncCrewRepairProgressBar();
	void HideCrewRepairProgressBar() const;
	bool CreateCrewRepairProgressComponent();
	UW_CrewRepairProgress* GetCrewRepairProgressWidget() const;

	UPROPERTY()
	TWeakObjectPtr<UArmorCalculation> M_ModuleArmor;

	// Shared module asset cache; weak because the game instance owns it.
	UPROPERTY()
	TWeakObjectPtr<UVehicleModuleSubsystem> M_VehicleModuleSubsystem;

	FVehicleModuleRepairState M_ModuleRepairState;

	FCrewRepairState M_CrewRepairState;

	// Screen-space bar above the health bar while the crew repairs; created on the first repair, hidden in between.
	UPROPERTY()
	TObjectPtr<UWidgetComponent> M_CrewRepairProgressComponent;

	// True once the armor component finalized module HP for this tank.
	bool bM_AreVehicleModulesInitialized = false;

	// Blueprint transition events waiting for deferred module behaviour changes to be committed.
	FModuleChangeBatch M_DeferredModuleBlueprintEvents;

	FDelegateHandle M_MaxHealthChangedHandle;
	FDelegateHandle M_ModuleBehavioursAppliedHandle;

	// Game time of the last module announcement; announcements never delay icon changes.
	double M_LastModuleAnnouncementTime = -1.0;

	// Sources that currently disable all mounted weapons (crew repair, stun, ...).
	UPROPERTY()
	TArray<TWeakObjectPtr<UObject>> M_MountedWeaponLockSources;

	// Behaviour mobility restrictions; recomposed on change so removing one never restores a stale base value.
	UPROPERTY()
	TArray<FTankMobilityRestriction> M_MobilityRestrictions;

	void RebuildVehicleMobility();

	void ClearShieldComponentCache(const UShieldComponent* ShieldComponent);

	// Whether the vehicle is currently Turning.
	bool bM_NeedToTurnTowardsTarget;

	// Whether the rotation command is from queue or standalone.
	bool bM_IsRotationAQueueCommand;

	// The direction the mesh needs to face.
	FRotator M_RotateToDirection;

	void BeginPlay_SetupCollisionVsBuildings();
	void BeginPlay_SetFactionFlagPrimitiveDataIndex();
	// The player's team colour for the camo shaders; enemy vehicles and the default colour leave the camo as is.
	void BeginPlay_ApplyPlayerTeamColor();

	// the derived bp has already set the correct tank subtype before c++ begin play.
	void BeginPlay_SetupData();
	void BeginPlay_SetupData_Resistances(const FResistanceAndDamageReductionData& ResistanceData,
	                                     const float MaxHealth) const;
	void BeginPlay_DetermineMainWeapon();
	void PostInitializeComponents_SetupVehicleFireFeedbackOptimizationLink() const;
	bool GetIsValidVehicleTowComponent() const;
	bool GetIsValidTowedActorComponent() const;
	void ExecuteTowActorCommand_TowVehicle(AActor* TowTargetActor, UTowedActorComponent* TowedActorComponent);
	void ExecuteTowActorCommand_TowTeamWeapon(class ATeamWeapon* TeamWeaponActor,
	                                          class ATeamWeaponController* TeamWeaponController,
	                                          UTowedActorComponent* TowedActorComponent);
	/** @return Whether the gun is loaded, not towed yet, and this vehicle has a free hook. Silent: used to poll. */
	bool GetCanTowTeamWeaponAtOnce(class ATeamWeaponController& TeamWeaponController,
	                               UTowedActorComponent*& OutTowedActorComponent) const;
	bool TryTowTeamWeapon_Internal(class ATeamWeapon* TeamWeaponActor,
	                               class ATeamWeaponController* TeamWeaponController,
	                               UTowedActorComponent* TowedActorComponent,
	                               const bool bDoneExecutingCommandAfterTow);
	void ExecuteTowActorCommand_TowOrApproach(AActor* TowTargetActor, const ETowedActorTarget TowSubtype);
	void ExecuteTowActorCommand_ApproachTarget(AActor* TowTargetActor, const ETowedActorTarget TowSubtype);
	bool ExecuteTowActorCommand_GetIsOutOfTowRange(const AActor* TowTargetActor,
	                                               const UVehicleTowComponent* VehicleTowComp) const;
	bool ExecuteDetachTowCommand_TryDetachSelfFromTow();
	void ExecuteExitCargoCommand_DetachTowedTeamWeapon();
	void ExecuteDetachTowCommand_DetachTowedVehicle(AActor* TowedActor, UTowedActorComponent* TowedActorComponent);
	void ExecuteDetachTowCommand_DetachTowedTeamWeapon(class ATeamWeaponController* TeamWeaponController);
	void CleanupTowRelationshipsOnDeath();
	bool GetTowTargetData(AActor* TowTargetActor, const ETowedActorTarget TowSubtype,
	                      UTowedActorComponent*& OutTowedActorComponent,
	                      class ATeamWeapon*& OutTeamWeaponActor,
	                      class ATeamWeaponController*& OutTeamWeaponController) const;
	bool GetIsValidVehicleTowComponentNoReport() const;
	bool GetIsValidTowedActorComponentNoReport() const;
	// The actor targeted by this tank master.
	UPROPERTY()
	AActor* M_TargetActor;
	// Couples turret range notifications to one exact auxiliary controller request and target identity.
	FTankTurretRangePursuitState M_TurretRangePursuit;
	uint64 M_TurretRangePursuitSerialCounter = 0;
	FTimerHandle M_TurretRangeMovementInvariantTimerHandle;
	double M_TurretRangeOrphanStartTimeSeconds = -1.0;
	UPROPERTY()
	USpatialVoiceLinePlayer* M_SpatialVoiceLinePlayer;
	UPROPERTY()
	TObjectPtr<URTSOptimizer> M_OptimizationComponent;
	// Offset from corners used when path finding.
	UPROPERTY()
	float M_CornerOffset;
	/**
	 * Attempts to repair the AIController reference by checking for a controller, if there is non
	 * we will spawn a new controller for this pawn.
	 * @return Whether the AIController reference is valid. 
	 */
	bool RepairAIControllerReference();
	// Set at post init components, can be null.
	// Only implemented if derived blueprint has an attached harvester component.
	UPROPERTY()
	TObjectPtr<UHarvester> M_HarvesterComponent;
	// Optional component used by specific tank blueprints for hull fire feedback.
	UPROPERTY()
	TWeakObjectPtr<UVehicleFireFeedbackComponent> M_VehicleFireFeedbackComponent;
	UPROPERTY()
	TWeakObjectPtr<UVehicleTowComponent> M_VehicleTowComponent;
	// The tow command's target, kept for when its approach drive ends and the AI controller hands control back.
	UPROPERTY()
	TWeakObjectPtr<AActor> M_TowApproachTarget;
	ETowedActorTarget M_TowApproachSubtype = ETowedActorTarget::None;
	// Drives toward the tow target in the current tow command; reset when a tow command starts, caps the retries.
	int32 M_TowApproachAttempts = 0;
	UPROPERTY()
	TWeakObjectPtr<UTowedActorComponent> M_TowedActorComponent;
	// Optional shield is found once so weapon systems can use IShieldOwner without component searches.
	UPROPERTY()
	TObjectPtr<UShieldComponent> M_ShieldComponent = nullptr;
	// For adjusting the rotation.
	FTimerHandle TimerHandle_CheckIfUpsideDown;
	// Set after a smooth attempt; still on its side at the next check means that something holds it there.
	bool bM_WasRightedSmoothly = false;
	UPROPERTY()
	FTankStartGameAction M_TankStartGameAction;
	/** @return Whether the current active ability of the tank allows for the turret to take control */
	bool GetCanTurretTakeControl() const;
	bool GetDoesWeaponOwnCurrentPursuit(const UObject* CallingWeapon) const;
	/**
	 * @brief Keeps one mounted weapon responsible for range-closing so competing weapons cannot cancel each other.
	 * @param TargetLocation The current location the vehicle must approach.
	 * @param CallingWeapon The mounted weapon requesting range-closing ownership.
	 * @param TargetActor The actor being pursued, if the weapon has an actor target.
	 */
	void HandleMountedWeaponOutOfRange(
		const FVector& TargetLocation,
		UObject* CallingWeapon,
		AActor* TargetActor);
	void HandleMountedWeaponInRange(UObject* CallingWeapon);
	/**
	 * @brief An anchored vehicle cannot close the range; once no turret reaches the ordered target it drops the
	 * attack so its weapons fall back to auto-engaging whatever is close enough.
	 */
	void HandleMountedWeaponOutOfRangeWhileAnchored(UObject* CallingWeapon);
	/** @return Whether any turret currently reaches the target it was ordered to engage. */
	bool GetIsAnyTurretInRangeOfTarget() const;
	void StartTurretRangeMovementInvariantMonitoring();
	void StopTurretRangeMovementInvariantMonitoring();
	void CheckTurretRangeMovementInvariant();
	void ResetTurretRangeMovementOrphanGracePeriod();
	/**
	 * @brief Replaces only the request owned by the same weapon and binds its exact request identity.
	 * @param TargetLocation The current destination for the range-closing request.
	 * @param CallingWeapon The mounted weapon that owns the request.
	 * @param TargetActor The actor being pursued, if present.
	 * @param CurrentTimeSeconds The issue time used to throttle request replacement.
	 */
	void BeginTurretRangeMovementRequest(
		const FVector& TargetLocation,
		UObject* CallingWeapon,
		AActor* TargetActor,
		double CurrentTimeSeconds);
	/**
	 * @brief Accepts a terminal result only while the same pursuit generation still owns the request.
	 * @param TurretRangePursuitSerial The pursuit generation associated with the completed request.
	 * @param MovementResultCode The path-following terminal result.
	 */
	void OnTurretRangeMovementRequestFinished(
		uint64 TurretRangePursuitSerial,
		EPathFollowingResult::Type MovementResultCode);
	/**
	 * @brief Centralizes cleanup while preserving nav state during an intentional movement handoff.
	 * @param EndMode Whether cleanup stops locomotion or hands it to a queued movement command.
	 * @param NextStatus The bounded post-cleanup state, normally none or failure backoff.
	 */
	void EndTurretRangeMovement(
		ETurretRangeMovementEndMode EndMode,
		ETurretRangePursuitStatus NextStatus = ETurretRangePursuitStatus::None);
	// Plays a little after beginplay to set max vehicle speed on the vehicle movement component.
	FTimerHandle TimerHandle_SetupMaxSpeed;
	void SetMaxSpeedOnVehicleMovementComponent();
	void OnTurretKilledActor(ACPPTurretsMaster* CallingTurret, AActor* DestroyedActor);
	void OnHullWeaponKilledActor(UHullWeaponComponent* CallingHullWeapon, AActor* DestroyedActor);
	void OnUnitDies_DisableWeapons();
	void OnUnitDies_CheckForCargo(const ERTSDeathType DeathType) const;
	void OnUnitDies_AnnouncerDeathVoiceLine() const;
	virtual void OnRotateTowardsFinished();
	void ApplyMovementBehaviours();
	void RemoveMovementBehaviours();
};
