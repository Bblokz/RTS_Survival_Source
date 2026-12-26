// Copyright (C) 2020-2023 Bas Blokzijl - All rights reserved.
#pragma once
#include "CoreMinimal.h"
#include "RTS_Survival/Weapons/CPPWeaponsMaster.h"
#include <RTS_Survival/Weapons/WeaponData/WeaponOwner/WeaponOwner.h>
#include "RTS_Survival/GameUI/Healthbar/AmmoHealthBar/AmmoHpBarTrackerState/FAmmoHpBarTrackerState.h"
#include "RTS_Survival/Weapons/WeaponAIState/WeaponAIState.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponSystems.h"
#include "RTS_Survival/Weapons/WeaponRangeData/WeaponRangeData.h"
#include "RTS_Survival/Weapons/WeaponTargetingData/WeaponTargetingData.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "CPPTurretsMaster.generated.h"
struct FAmmoTrackerInitSettings;
class ASmallArmsProjectileManager;
enum class ETargetPreference : uint8;
struct FInitWeaponStateProjectile;
struct FInitWeaponStateRailwayCannon;
struct FInitWeaponStateDirectHit;
struct FInitWeaponStateProjectile;
class ITurretOwner;
class URTSComponent;
class USoundCue;
class UVehicleFireFeedbackComponent;
// Forward Declaration.
class RTS_SURVIVAL_API ATankMaster;
/** The type of idle rotation the turret uses. */
UENUM(BlueprintType)
enum EIdleRotation
{
	Idle_KeepLast,
	Idle_Base,
	Idle_Animate
};
/**
 * @brief Optional limit on how far a turret can turn on its mount, for turrets that something on their own vehicle
 * blocks. Off by default: the turret turns a full circle. Embedded turrets keep their own limits and ignore this one.
 */
USTRUCT(BlueprintType)
struct FTurretTraverseArc
{
	GENERATED_BODY()
	// Off: the turret turns a full circle.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Turret|Traverse Arc")
	bool bLimitTraverseArc = false;
	// Degrees from the mount's forward, clockwise positive. The arc may not cross 180.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Turret|Traverse Arc",
		meta=(EditCondition="bLimitTraverseArc", ClampMin="-180", ClampMax="0"))
	float MinYaw = -180.f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Turret|Traverse Arc",
		meta=(EditCondition="bLimitTraverseArc", ClampMin="0", ClampMax="180"))
	float MaxYaw = 180.f;

	/** @return LocalYaw (-180..180, from the mount's forward), or the nearer end of the arc when it lies outside. */
	float GetYawInsideArc(const float LocalYaw) const
	{
		if (not bLimitTraverseArc || (LocalYaw >= MinYaw && LocalYaw <= MaxYaw))
		{
			return LocalYaw;
		}
		const float DegreesToMin = FMath::Abs(FMath::FindDeltaAngleDegrees(LocalYaw, MinYaw));
		const float DegreesToMax = FMath::Abs(FMath::FindDeltaAngleDegrees(LocalYaw, MaxYaw));
		return DegreesToMin < DegreesToMax ? MinYaw : MaxYaw;
	}

	/** @return One turn step of at most MaxStep that stays in the arc: the shortest way round can lead through the gap. */
	static float StepInsideArc(const float CurrentLocalYaw, const float TargetLocalYaw, const float MaxStep)
	{
		return CurrentLocalYaw + FMath::Clamp(TargetLocalYaw - CurrentLocalYaw, -MaxStep, MaxStep);
	}
};
USTRUCT()
struct FTurretIdleSelectState
{
	GENERATED_BODY()
	UPROPERTY()
	bool bIsIdle = false;
	UPROPERTY()
	bool bIsSelected = false;
};
/**
 * @brief Idle/animation policy & local-yaw state for the turret.
 * Holds everything related to idle mode decisions, the per-idle local yaw target, and the animation timer.
 */
USTRUCT()
struct FTurretIdleAnimationState
{
	GENERATED_BODY()
	FTurretIdleAnimationState();
	/** "Forward" yaw when idle, captured from local (relative) rotation once. */
	UPROPERTY()
	float M_BaseLocalYaw;
	/** Local yaw target used while in Idle_Base. */
	UPROPERTY()
	float M_TargetLocalYaw ;
	/** When true, RotateTurret() drives relative yaw (tank space) instead of world yaw. */
	UPROPERTY()
	bool bM_UseLocalYawTarget = false;
	// Set while an idle-animating turret of a selected unit turns back to its front; RotateTurret re-reads the front
	// each tick so a turning hull does not leave the turret off-centre.
	UPROPERTY()
	bool bM_IsRecentringToFront = false;
	/** Which idle policy to apply (KeepLast / Base / Animate). */
	UPROPERTY()
	TEnumAsByte<EIdleRotation> M_IdleTurretRotationType;
	/** Timer handle for idle animation rotation updates. */
	FTimerHandle IdleAnimationTimerHandle;
};

/**
 * @brief Aiming/steering state for yaw: margin, delta, current desired rotation, last target pos & direction for weapons.
 * Used whenever we compute or chase a yaw target (world-steering).
 */
/** Where a launcher stands while men who are not on the turret load it. Off unless a turret opts in. */
USTRUCT(BlueprintType)
struct FTurretLoadingPosition
{
	GENERATED_BODY()

	// True: from the start of a reload until ReturnSeconds before its end the turret stands at LocalYaw and Pitch.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Turret Loading")
	bool bHoldWhileReloading = false;

	// The weapon the men load; a machine gun next to it reloads without moving the launcher.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Turret Loading")
	int32 WeaponIndex = 0;

	// Degrees relative to the hull; 0 is the front.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Turret Loading")
	float LocalYaw = 0.f;

	// Shown pitch the loading clips were made for.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Turret Loading")
	float Pitch = 0.f;

	// Seconds left at the end of the reload to swing back to the target.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Turret Loading")
	float ReturnSeconds = 1.5f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Turret Loading")
	float PitchDegreesPerSecond = 20.f;
};

USTRUCT()
struct FTurretAimingSteeringState
{
	GENERATED_BODY()

	// The allowed difference in yaw to the target, if set to 0 then the rotation must be exactly in line to the targeted actor.
	UPROPERTY()
	float M_RotationMarge = 0.1f;

	// Difference in yaw between turret and target (for profiling/telemetry).
	UPROPERTY()
	double M_DeltaYaw = 0.0;

	// The target rotator the turret needs to align to (world).
	UPROPERTY()
	FRotator M_TargetRotator = FRotator::ZeroRotator;

	// The previous position of the target (world).
	UPROPERTY()
	FVector M_LastTargetPosition = FVector::ZeroVector;

	// Used by implemented weapons to receive any yaw offset (fire direction vector).
	UPROPERTY()
	FVector M_TargetDirection = FVector::ZeroVector;
};

/**
 * @brief Base turret controller owning weapon states, target selection, and steering. 
 * Turret can be driven in world-space (targets) or in tank local space (Idle_Base).
 * @note InitTurretsMaster: call in blueprint to set the skeletal mesh pointer before use.
 * @note InitChildTurret: call in blueprint to set rotation/pitch limits and idle policy.
 * @note SetupWeaponAmmoTracker: call in blueprint (post init) to enable ammo UI tracking.
 */
UCLASS()
class RTS_SURVIVAL_API ACPPTurretsMaster : public ACPPWeaponsMaster, public IWeaponOwner
{
	GENERATED_BODY()

	// to affect rotation speed.
	friend class RTS_SURVIVAL_API UTurretRotationBehaviour;
	friend class AEmbeddedTurretsMaster;
	friend class RTS_SURVIVAL_API UTankAimAbilityComponent;

	virtual void Tick(float DeltaTime) override;

public:
	friend struct FRTSResumeAim;
	int32 NetCopy_ReadAim(TArrayView<uint8> Out) const;
	static UObject* NetMountAt(const class ATankMaster& Tank, int32 Index, bool* OutPastEnd = nullptr);
	void NetCopy_ApplyAim(TConstArrayView<uint8> Bytes, float Late);
	UObject* NetCopy_GetOwner() const
	{
		return TurretOwner.GetObject();
	}
	void NetCopy_TrackGoal();
	bool NetCopy_HasAimPivot() const;
	void NetCopy_Snap(const FRotator& Direction);
private:
	UPROPERTY()
	TWeakObjectPtr<AActor> M_NetAimActor;
public:
	// Public c-tor needed for call hierarchy with derived classes.
	ACPPTurretsMaster();
	/** @return False when this turret shares another mount and should not register a tank module. */
	virtual bool GetHasOwnVehicleModuleMount() const { return true; }
	
	virtual ETargetPreference GetTargetPreference() const override {return TargetPreference;};
	virtual void SetTargetPreference(const ETargetPreference NewTargetPreference) override;

	/**
	 * @brief Sets this turret to automatically engage targets in range.
	 * Rebuilds the engagement range from every mounted weapon before target search resumes.
	 * @param bUseLastTarget Whether to use the last targeted actor in the first autoEngage loop.
	 * @note Target is switched when it is out of range.
	 */
	UFUNCTION(BlueprintCallable)
	void SetAutoEngageTargets(const bool bUseLastTarget);

	/**
	 * @brief Sets this turret to engage the specific target, will not switch targets even when out of range.
	 * But will switch to AutoEngage if the target is destroyed.
	 * @param Target The target to engage.
	*/
	UFUNCTION(BlueprintCallable)
	void SetEngageSpecificTarget(AActor* Target);

	UFUNCTION(BlueprintCallable)
	void SetEngageGroundLocation(const FVector& GroundLocation);
	
	virtual void RegisterIgnoreActor(AActor* ActorToIgnore, const bool bRegister) override;

	inline bool GetIsRotatedToEngage() const { return bM_IsRotatedToEngage; }
	inline float GetTurretRange() const { return M_WeaponRangeData.M_MaxWeaponRange; }

#if RTS_WITH_MAP_TESTS
	/** @return True while the turret runs its target search (auto, specific or ground engage). */
	bool MapTest_GetIsWeaponSearchActive() const;
	int32 MapTest_CachedOwner() const
	{
		return M_OwningPlayer;
	}
	/**
	 * @brief Gives a ground order while a target search is under way and lets the search answer after the order.
	 * @param Ground Where the order sends the fire.
	 * @param FoundEnemy What the late search answers with.
	 * @return Whether the turret kept the order; unset when it would not take this enemy without an order either.
	 */
	TOptional<bool> MapTest_GetGroundOrderSurvivesLateSearch(const FVector& Ground, AActor& FoundEnemy);
#endif
	virtual TArray<UWeaponState*> GetWeapons() override final;
	int32 GetWeaponCount() const { return M_TWeapons.Num(); }

	/** @return The gun a Weapon vehicle module binds to; equal calibres keep the first weapon in array order. */
	UWeaponState* GetLargestCalibreWeapon() const;
	int32 GetOwningPlayer();
	float GetMaxWeaponRange() const { return FMath::Sqrt(M_WeaponRangeData.M_MaxWeaponRangeSquared); }
	/** @return The range the current target is engaged at; aircraft are reached at anti-air range. */
	float GetMaxWeaponRangeForCurrentTarget() const;

	// Looks if the provided weapon is part of this turret, if so it upgrades the range on the weapon and
	// adjusts the search range of this turret accordingly.
	void UpgradeWeaponRange(const UWeaponState* MyWeapon, const float RangeMlt);

	// Disables the search handle nd stops all weapon fire.
	// Can be re-enabled by calling SetAutoEngageTargets or SetEngageSpecificTarget.
	void DisableTurret();

	/**
	 * @brief A turret that holds its fire keeps its target and goes on aiming.
	 * @param bIsHoldingFire True while a part of the vehicle has to come into place before the gun may fire.
	 */
	void SetIsHoldingFire(bool bIsHoldingFire);

	void ApplyMaterialToAllMeshComponents(UMaterialInterface* MaterialOverride) const;

	void OnSetupTurret(AActor* OwnerOfTurret);

	float GetTurretRotationSpeed() const;
	/** @return The tuned speed without module damage or field kit multipliers; cache and restore this one. */
	float GetBaseTurretRotationSpeed() const { return RotationSpeed; }
	// Separate from RotationSpeed so behaviours that cache and restore the base speed can never wipe the kit.
	void SetFieldKitTraverseMultiplier(const float Multiplier) { M_FieldKitTraverseMultiplier = Multiplier; }
	void SetModuleTraverseMultiplier(UObject* Source, float Multiplier);
	void ClearModuleTraverseMultiplier(const UObject* Source);
	UMeshComponent* GetModuleBindingMesh() const;
	void SetTurretRotationSpeed(const float NewRotationSpeed) { RotationSpeed = NewRotationSpeed; }
	AActor* GetCurrentTargetActor() const { return TargetingData.GetTargetActor(); }
	/** @return Whether the turret has a visible target or an attack-ground order; read by anim instances. */
	bool GetHasTargetOrGroundOrder() const { return TargetingData.GetIsTargetValid(); }

	virtual float GetTurretYawLimit() const override;

	float GetMinTurretPitch() const { return M_MinTurretPitch; }

	/**
	 * @brief Limits only the pitch the gun shows, so it can be lifted over something on its own vehicle; the shells
	 * still fly at the target. Both limits may lie outside the turret's aiming range.
	 * @param MinPitch Lowest shown pitch in degrees; -90 opens it.
	 * @param MaxPitch Highest shown pitch in degrees; 90 opens it.
	 */
	void SetAnimationPitchLimits(const float MinPitch, const float MaxPitch);

	/**
	 * @brief Closes part of the traverse at runtime: targets in it are skipped and a turret standing in it turns out
	 * of it. Not meant for a turret that also has a fixed TraverseArc; there the fixed arc decides the turn direction.
	 * @param WorldDirection Middle of the closed arc.
	 * @param HalfAngle Half its width in degrees; 0 opens it.
	 */
	void SetClosedYawArc(const FVector& WorldDirection, const float HalfAngle);

	/**
	 * @brief Lets turrets with a fixed traverse arc skip targets they could never face, so auto-engage picks one inside.
	 * @param TargetLocation World location of a possible target.
	 * @return False only when the turret can never turn its weapons onto the location.
	 */
	virtual bool GetCanTraverseToLocation(const FVector& TargetLocation) const;

	// An optional site restriction shared by target selection, tracking and the final aim point.
	TDelegate<bool(const FVector&)> EngagementAreaFilter;

	bool GetIsOutsideEngagementArea(const FVector& Location) const
	{
		return EngagementAreaFilter.IsBound() && not EngagementAreaFilter.Execute(Location);
	}

	void SetVehicleFireFeedbackComponent(UVehicleFireFeedbackComponent* InVehicleFireFeedbackComponent);

	bool BGetIsInRangeOfTarget() const;

protected:
	void RegisterNativePassengerWeapon(UWeaponState& Weapon, int32 Player);

	bool bM_NetCPPTurretsMasterClient = false;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void PostInitializeComponents() override;

	UFUNCTION(BlueprintImplementableEvent)
	void BP_PostInit();

	// For embedded turret for struct interface.
	FVector& GetActiveTargetLocation() { return TargetingData.GetActiveTargetLocation(); }
	// For embedded turret for struct interface.
	bool HasValidTarget() const { return TargetingData.GetIsTargetValid(); }

	/** @return The owning player for this turret to setup the weapon collisions.*/
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "InitWeaponOwner")
	int32 GetOwningPlayerForWeaponInit();

	// Determines for which type of actor target the turret will filter first.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Target")
	ETargetPreference TargetPreference;

	// Field-mount MG 42s (Ger_PitMG42_7_92MM) set up as trace weapons fire the C&C-style bullet stream instead
	// (the MG tower). The HQ truck's FrontMG42 mount and trench positions always do; other turrets sharing the graph stay plain traces.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Weapon")
	bool bUseBulletStreamForFieldMG42 = false;

	/**
	 * @brief Sets the PlayerController in RTS_BP_TurretMaster, this is a separate function from SetTurretOwner
	 * is only used to determine the actor that has mounted the turret.
	 * @param NewSceneSkeletalMesh The skeletal mesh of the turret.
	 * @post The turret is now able to properly initialise weapons.
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "ReferenceCasts")
	void InitTurretsMaster(USkeletalMeshComponent* NewSceneSkeletalMesh);

	/**
	 * @brief Init the values on a derived blueprint turret child.
	 * Make sure to: Override UpdateTargetPitch in the grandchild to control animation pitch and add a call to the parent event!
	 * Make sure to: Override the UpdateWeaponVectors in the grandChild for location and weapon direction.
	 * @param NewRotationSpeed How fast the turret turns in degrees / second.
	 * @param NewMaxPitch Maximal pitch in degrees.
	 * @param NewMinPitch Minimal pitch in degrees.
	 * @param NewIdleTurretRotationType The type of idle rotation the turret uses.
     * @note -----------------------------------------------------------------------------------------------
     * @note Only call on child blueprints not the master blueprint!
	 * @note -----------------------------------------------------------------------------------------------
	 */
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category = "ReferenceCasts")
	void InitChildTurret(const float NewRotationSpeed,
	                     const float NewMaxPitch,
	                     const float NewMinPitch,
	                     EIdleRotation NewIdleTurretRotationType);

	virtual void OnWeaponAdded(const int32 WeaponIndex, UWeaponState* Weapon) override;
	virtual void OnWeaponBehaviourChangesRange(const UWeaponState* ReportingWeaponState, const float NewRange) override;

	// Call this in the PostInit to provide what type of tracking we want and on which weapon index.
	// The in post init the turret set the owner (on which the ammobar is placed) next to this data
	// Then on bp when the right weapon index is added we init the widget with the tracking settings.
	UFUNCTION(BlueprintCallable, NotBlueprintable, Category="PostInitialization")
	void SetupWeaponAmmoTracker(FAmmoTrackerInitSettings AmmoTrackingSettings);

	/**
	 * @param WeaponIndex The index of the weapon that is firing.
	 * @return The targetpitch the weapon currently has towards the target used for trace fire.
	 * @note IWeaponOwner implementation; note also that both regular and embedded turrets use the same
	 * TargetPitch variable and therefore this implementation is final.
	 */
	virtual FVector& GetFireDirection(const int32 WeaponIndex) override final;
	virtual FVector& GetTargetLocation(const int32 WeaponIndex) override;
	virtual AActor* GetTargetActor(const int32 WeaponIndex) const override final;

	virtual bool AllowWeaponToReload(const int32 WeaponIndex) const override;

	/**
	 * Called by implemented weapon to check if the owner's target was destroyed.
	 * @param WeaponIndex The weapon that killed the actor.
	 * @param KilledActor The actor killed
	 * @note IWeaponOwner implementation; same for embedded turrets.
	 */
	virtual void OnWeaponKilledActor(const int32 WeaponIndex, AActor* KilledActor) override final;

	virtual void PlayWeaponAnimation(const int32 WeaponIndex, const EWeaponFireMode FireMode, const int32 WeaponCalibre) override;

	virtual void OnProjectileHit(const bool bBounced) override;

	// Play the animation for the weapon at this index; make sure to take into account the weapon fire mode!
	UFUNCTION(BlueprintImplementableEvent)
	void BP_PlayWeaponAnimation(const int32 WeaponIndex, const EWeaponFireMode FireMode);

	/**
	 * Called when the weapon start reloading.
	 * @param WeaponIndex The index of the weapon that is reloading.
	 * @param ReloadTime How long the reload will take.
	 * @note IweaponOwner implementation.
	 */
	virtual void OnReloadStart(const int32 WeaponIndex, const float ReloadTime) override final;

	/** @param WeaponIndex The index of the weapon that Finished reloading.
	 * @note IWeaponOwner Implementation.*/
	virtual void OnReloadFinished(const int32 WeaponIndex) override;
	virtual void OnWeaponChargeUpCancelled(const int32 WeaponIndex) override;
	virtual void ForceSetAllWeaponsFullyReloaded() override;

	UFUNCTION(BlueprintCallable)
	virtual void SetupDirectHitWeapon(FInitWeaponStateDirectHit DirectHitWeaponParameters) override;

	UFUNCTION(BlueprintCallable)
	virtual void SetupTraceWeapon(FInitWeaponStatTrace TraceWeaponParameters) override;

	// Use the common setup pins without requiring a tracer type or projectile manager.
	UFUNCTION(BlueprintCallable, Category = "Weapons")
	void SetupBulletStreamWeapon(const FInitWeaponStateDirectHit& Parameters);

	UFUNCTION(BlueprintCallable)
	virtual void SetupMultiTraceWeapon(FInitWeaponStateMultiTrace MultiTraceWeaponParameters) override;

	UFUNCTION(BlueprintCallable)
	virtual void SetupLaserWeapon(const FInitWeaponStateLaser& LaserWeaponParameters) override;

	UFUNCTION(BlueprintCallable)
	virtual void SetupMultiHitLaserWeapon(const FInitWeaponStateMultiHitLaser& LaserWeaponParameters) override;

	UFUNCTION(BlueprintCallable)
	virtual void SetupFlameThrowerWeapon(const FInitWeaponStateFlameThrower& FlameWeaponParameters) override;

	UFUNCTION(BlueprintCallable)
	virtual void SetupProjectileWeapon(FInitWeaponStateProjectile ProjectileWeaponParameters) override;

	/** RailwayCannon is intentionally exposed only by TurretsMaster weapon owners. */
	UFUNCTION(BlueprintCallable)
	void SetupRailwayCannonWeapon(FInitWeaponStateRailwayCannon RailwayCannonParameters);

	UFUNCTION(BlueprintCallable)
	virtual void SetupRailgunWeapon(FInitWeaponStateRailgun RailgunWeaponParameters) override;

	UFUNCTION(BlueprintCallable)
	virtual void SetupRocketProjectileWeapon(FInitWeaponStateRocketProjectile RocketProjectileParameters) override;
	UFUNCTION(BlueprintCallable)
	virtual void SetupHomingMissileWeapon(FInitWeaponStateHomingMissile HomingMissileParameters) override;

	// BM-13 style rail rockets: one rocket per launch socket, straight along the rail, then an arc onto the target.
	UFUNCTION(BlueprintCallable)
	virtual void SetupRailRocketWeapon(FInitWeaponStateRailRocket RailRocketParameters) override;

	UFUNCTION(BlueprintCallable)
	virtual void SetupVerticalRocketProjectileWeapon(FInitWeaponStateVerticalRocketProjectile VerticalRocketProjectileParameters) override;

	UFUNCTION(BlueprintCallable)
	virtual void SetupMultiProjectileWeapon(FInitWeaponStateMultiProjectile MultiProjectileState) override;

        UFUNCTION(BlueprintCallable)
        virtual void SetupArchProjectileWeapon(FInitWeaponStateArchProjectile ArchProjParameters) override;

        UFUNCTION(BlueprintCallable)
        virtual void SetupPooledArchProjectileWeapon(FInitWeaponStateArchProjectile ArchProjParameters) override;
	UFUNCTION(BlueprintCallable)
	virtual void SetupSplitterArchProjectileWeapon(FInitWeaponStateSplitterArchProjectile SplitterArchProjParameters) override;

        UPROPERTY(blueprintReadOnly, VisibleDefaultsOnly)
        TScriptInterface<ITurretOwner> TurretOwner;

	virtual FRotator GetTargetRotation(const FVector& TargetLocation, const FVector& TurretLocation) const;

	/**
	 * @brief Turns the turret toward a world location without a target or an order (no fire): it stops idling and
	 * steers there. Call each tick for as long as it should hold that facing; targeting may take over afterwards.
	 * @param WorldLocation Spot to face.
	 */
	void SteerTowardLocationWithoutTarget(const FVector& WorldLocation);

	virtual FTransform GetTurretTransform() const;

	// Reference to the SkeletalMesh of the turret.
	UPROPERTY(BlueprintReadOnly, Category = "Reference")
	USkeletalMeshComponent* SceneSkeletalMesh;

	// How fast the turret turns in degrees / second. 
	UPROPERTY(BlueprintReadOnly, VisibleDefaultsOnly)
	float RotationSpeed;

	// Each module behaviour owns its own traverse limit so removing one cannot clear another.
	UPROPERTY()
	TArray<TWeakObjectPtr<UObject>> M_ModuleTraverseSources;
	TArray<float> M_ModuleTraverseMultipliers;

	// Set by the owning tank from field kits (Electric Turret Drive); multiplies on top of RotationSpeed.
	float M_FieldKitTraverseMultiplier = 1.f;

	/**
	 * @brief Called on Bp to activate reload animations. After the specified time the reload is done.
	 * @param WeaponIndexOnTurret Index to identify which weapon must be reloaded
	 * @param ReloadTime time it takes to reload the weapon
	*/
	UFUNCTION(BlueprintImplementableEvent)
	void ReloadWeapon(const int WeaponIndexOnTurret, const float ReloadTime);

	/**
	 * @brief Called on Bp when a weapon's magazine is full again: the end of the ReloadWeapon timer, a
	 * ForceInstantReload (also the one rocket racks with attached rockets do when they are set up) and a forced full
	 * reload of all weapons. Use it to end reload effects such as a charging glow.
	 * @param WeaponIndex Index of the weapon on this turret that finished reloading.
	 */
	UFUNCTION(BlueprintImplementableEvent, Category = "Weapon|Reload")
	void BP_OnReloadFinished(const int32 WeaponIndex);

	/** @brief Determines how the turret weapon target pitch is updated, by default calls the UpdateTargetPitch on
	 * the blueprint instance. Is overwritten in embedded turrets to use the interface.
	 */
	virtual void UpdateTargetPitchCPP(float NewPitch);

	/** @brief Holds the fire of launchers that have to rise first; always true unless a turret opts in. */
	virtual bool GetIsElevatedToFire() { return true; }

	/**
	 * @brief Propagates the pitch from base turret position to the current target.
	 * @param NewPitch Pitch in degrees.
	 * @pre Assumes that the pitch is already clamped to acceptable values for animation.
	 * @note used to animate the gun depression / elevation.
	 * @note DO NOT CALL THIS FUNCTION DIRECTLY, USE UpdateTargetPitchCPP INSTEAD.
	 */
	UFUNCTION(BlueprintImplementableEvent)
	void UpdateTargetPitchForAnimation(const float NewPitch);

	// The needed pitch for the gun elevation / depression.
	UPROPERTY(BlueprintReadOnly, VisibleDefaultsOnly)
	float TargetPitch;

	// Off for most turrets. Ordered targets outside the arc make the vehicle turn, as if they were out of range.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Turret|Traverse Arc")
	FTurretTraverseArc TraverseArc;

	// A crewed secondary turret: it ignores the vehicle's attack orders, picks its own targets and never makes the
	// vehicle drive into range.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Turret|Targets")
	bool bPicksOwnTargetsOnly = false;

	// When not empty, replaces the fire sockets that the blueprint passes to SetupMultiProjectileWeapon, so a child can
	// carry more barrels than its parent.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Turret|Weapons")
	TArray<FName> M_MultiProjectileFireSockets;

	// Degrees per second; above zero it replaces the speed that the blueprint passes to InitChildTurret.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Turret|Traverse Arc")
	float M_RotationSpeedOverride = 0.f;

	// How many degrees the turret is allowed to be off target and still start engaging.
	float AllowedDegreesOffTarget = 4.f;

	/**
	 * @brief Initialises the turret owner interface pointer by looking for the actor that implements this turret
	 * as a child actor.
	 * @param NewTurretOwner The actor that owns this turret.
	 * @note -------------------------------------------------
	 * @note Called at beginplay of CPPTurretsMaster!
	 * @note -------------------------------------------------
	 * @note Virtual so the embedded Turret is able to setup
	 * @note the extra cached pointer to the parent actor
	 * @note as a IEmbeddedTurretInterface as well.
	 * @note -------------------------------------------------
	 */
	virtual void InitTurretOwner(AActor* NewTurretOwner);

	// Set to true whenever we recalculate the targetrotator.
	UPROPERTY()
	bool bIsTargetRotatorUpdated;

	UPROPERTY()
	FTurretIdleAnimationState IdleAnimationState;

	UPROPERTY()
	FTurretAimingSteeringState SteeringState;
	
	
	void InitSelectionDelegatesOfOwner(AActor* OwnerOfTurret);
	
	/** Unified targeting core for this weapon owner. */
	UPROPERTY()
	FWeaponTargetingData TargetingData;

	/** @return Minimum target distance accepted by this turret; zero disables the lower range bound. */
	virtual float GetMinimumTargetRange() const;

	/** @return True when GetCanTraverseToLocation can reject targets; the target search then asks for more candidates. */
	virtual bool GetHasFixedTraverseArc() const;

	/** @return False for a secondary turret that must not drive its owner into range of an attack target. */
	virtual bool GetShouldReportRangeToOwner() const { return not bPicksOwnTargetsOnly; }

	/**
	 * @brief Lets a turret refuse whole kinds of targets (an infantry-only grenade gunner and a tank): the target
	 * search skips them and an attack order on one leaves the turret auto-engaging.
	 * @param Target A possible target; valid.
	 * @return False when this turret must never engage the target.
	 */
	virtual bool GetCanEngageTargetActor(const AActor* Target) const { return true; }

	/** @return False when the turret ignores its owner's attack and attack-ground orders and only auto-engages. */
	virtual bool GetFollowsOwnerAttackOrders() const { return not bPicksOwnTargetsOnly; }

	// An idle-animating turret never looks further than this from its front: a turret turned well away reads as
	// a unit facing the wrong way.
	static constexpr float MaxIdleYawFromFrontDegrees = 45.f;

	/** Returns the next idle-animate yaw target, near the turret's front, in the rotation space used by the turret implementation. */
	virtual float GetIdleAnimationYawTarget() const;

	/** @return The yaw the turret faces when it looks straight ahead, in the rotation space its RotateTurret reads. */
	virtual float GetIdleFrontYaw() const;

	/** @return A random idle yaw within MaxIdleYawFromFrontDegrees of FrontYaw, normalised to -180..180. */
	static float PickIdleYawNearFront(const float FrontYaw);

	/**
	 * @brief Picks an idle yaw near the front that stays inside a limited traverse arc.
	 * @param FrontYaw The turret's front, in the same yaw space as the limits.
	 * @param MinLimitYaw Lowest yaw the turret may idle at.
	 * @param MaxLimitYaw Highest yaw the turret may idle at; not below MinLimitYaw.
	 * @return A yaw within both the front arc and the limits; anywhere in the limits when they miss the front arc.
	 */
	static float PickIdleYawNearFront(const float FrontYaw, const float MinLimitYaw, const float MaxLimitYaw);

public:
	/**
	 * @brief Loads the stowed charged gun for one shot at a spot; the main gun returns once the shot has left.
	 * @param TargetLocation Ground spot the turret turns to.
	 */
	void FireChargedShot(const FVector& TargetLocation);

	/** @return Range of the stowed charged gun, 0 without one. */
	float GetChargedShotRange() const;

	bool GetHasChargedShot() const { return IsValid(M_StowedWeapon) && not bM_ChargedGunIsMainGun; }

	/** @return The weapon of the largest calibre, null before any is set up. */
	UWeaponState* GetMainGun() const;

private:
#if WITH_DEV_AUTOMATION_TESTS
	friend struct FVehicleModuleTestAccess;
#endif

	UPROPERTY()
	TArray<UWeaponState*> M_TWeapons;

	// Set on a child Blueprint: replaces the main gun's weapon name, which the parent's graph passes as a literal.
	UPROPERTY(EditDefaultsOnly, Category = "Weapon")
	FName M_MainGunNameOverride = NAME_None;

	// Set on a child Blueprint with another calibre: replaces the main gun's fire sound. Empty keeps the parent's sound.
	UPROPERTY(EditDefaultsOnly, Category = "Weapon")
	TObjectPtr<USoundCue> M_MainGunLaunchSoundOverride = nullptr;

	// Weapon data of a coil gun built from the main gun's setup; NAME_None for turrets without one.
	UPROPERTY(EditDefaultsOnly, Category = "ChargedGun")
	FName M_ChargedWeaponName = NAME_None;

	UPROPERTY(EditDefaultsOnly, Category = "ChargedGun")
	float M_ChargeUpSeconds = 2.f;

	// The coil gun replaces the main gun for good instead of waiting for the ability.
	UPROPERTY(EditDefaultsOnly, Category = "ChargedGun")
	bool bM_ChargedGunIsMainGun = false;

	// The coil gun while it waits for the ability; the main gun while the coil gun is up.
	UPROPERTY()
	TObjectPtr<UWeaponState> M_StowedWeapon = nullptr;

	FTimerHandle M_ChargedShotTimer;
	float M_ChargedShotSecondsLeft = 0.f;
	bool bM_ChargedShotUp = false;
	bool bM_ChargedShotStarted = false;
	// The turret's first projectile weapon is its main gun.
	int32 M_MainGunIndex = INDEX_NONE;

	void SetupChargedGun(const FInitWeaponStateProjectile& MainGunParameters);
	void UpdateChargedShot();
	void SwapStowedWeapon();

	UPROPERTY()
	UWorld* M_WorldSpawnedIn;

	// Whether the weapon is set to auto or specific engage.
	EWeaponAIState M_WeaponAIState;


	bool EnsureWorldIsValid();
	void SetOwningPlayer(const int32 NewOwningPlayer);

	/** @return True when the owner cannot use its weapons yet (e.g. an unfinished expansion); engage orders are ignored. */
	bool GetIsEngagementBlockedByOwner() const;

	/**
	 * @brief Listens for a runtime owner change of the unit this turret is mounted on; a turret has no RTS component
	 * of its own and would otherwise keep firing for the old player.
	 * @param NewTurretOwner Actor that owns the turret; the listener moves with it when the turret is handed over.
	 */
	void BindToOwningPlayerChangesOf(const AActor* NewTurretOwner);

	void OnTurretOwnerChangedPlayer(uint8 OldOwningPlayer, uint8 NewOwningPlayer);

	/** Makes the turret and all its weapons fire for this player; weapons already owned by it are left alone. */
	void ApplyOwningPlayerToWeapons(int32 NewOwningPlayer);

	// RTS component of the turret owner we listen to for owner changes; kept to unbind when the turret is handed over.
	UPROPERTY()
	TWeakObjectPtr<URTSComponent> M_OwnerRTSComponentListenedTo;

	/**
	 * @brief Engages timers for this turret to automatically search for targets to engage.
	 * @pre Assumes that weapon fire timers are stopped and turret is ready for a new target.
	 */
	void InitiateAutoEngageTimers();

	/**
	 * @brief Enables the timers of this turret to engage the specific target, will not switch targets even when out of range.
	 * But will switch to AutoEngage if the target is destroyed.
	 * @pre Assumes that weapon fire timers are stopped and turret is ready for a new target.
	*/
	void InitiateSpecificTargetTimers();

	/** @brief Automatically engages enemies within range of the first weapon on this turret. */
	UFUNCTION()
	void AutoEngage();

	/** @brief Tries to engage set target for as long as it is alive. */
	UFUNCTION()
	void SpecificEngage();

	// Will revert back to auto engage.
	void SpecificEngage_OnTargetInvalid();

	/**
	 * @brief Turns the turret towards the given actor (now unused actor) by using active target location.
	 * @param Target Unused (kept to preserve call sites); rotation is computed from cached target location.
	 */
	void RotateTurretToActor(const AActor* const Target);

	/**
	 * @brief Where the guns point: ahead of an aircraft target so the shells meet it, at the target otherwise.
	 * Ground targets cost one cached bool compare; only aircraft targets read weapon data.
	 * @param TurretLocation Where the shells start.
	 * @return Aim point for the turret's yaw, pitch and fire direction.
	 */
	FVector GetAimLocationForActiveTarget(const FVector& TurretLocation);

	/** @return Shell speed and gunner skill of M_AircraftLeadWeapon; no lead at all when there is none. */
	FAircraftLeadShot GetAircraftLeadShot() const;

	// Picks M_AircraftLeadWeapon from the mounted weapons; runs whenever the weapons change.
	void UpdateAircraftLeadWeapon();

	/**
	 * @brief Dispatch steering per mode: local idle-steering vs world-steering.
	 */
	virtual void RotateTurret(const float DeltaTime);

	/**
	 * @brief Smoothly rotate in tank local space towards fixed idle base yaw.
	 * @param DeltaTime Frame delta
	 */
	void RotateTurret_LocalIdle(const float DeltaTime);

	/**
	 * @brief Original world-space steering for targets/Idle_Animate, unchanged in behavior.
	 * @param DeltaTime Frame delta
	 */
	void RotateTurret_LocalYaw_Root(const float DeltaTime);

	// ---- Loading position: only for turrets with LoadingPosition.bHoldWhileReloading ----
	void StartLoadingPosition(const int32 WeaponIndex, const float ReloadTime);
	void StartReturnFromLoadingPosition();
	void TickLoadingPosition(const float DeltaTime);
	void RotateToLoadingYaw(const float DeltaTime);

	UPROPERTY(EditDefaultsOnly, Category="Turret Loading")
	FTurretLoadingPosition LoadingPosition;

	enum class ELoadingPositionPhase : uint8 { None, Holding, Returning };
	ELoadingPositionPhase M_LoadingPositionPhase = ELoadingPositionPhase::None;
	float M_LoadingShownPitch = 0.f;
	FTimerHandle M_LoadingPositionTimer;

	/**
	 * @brief Converts a world yaw to the yaw the root needs on its mount, exactly as the steering does.
	 * @param WorldYaw Yaw in degrees in the world.
	 * @param OutLocalYaw Yaw in degrees from the mount's forward, -180..180.
	 * @return False when the turret is not attached to a mount.
	 */
	bool GetMountLocalYaw(const float WorldYaw, float& OutLocalYaw) const;

	/** @return LocalYaw, or the nearest facing the fixed arc and the closed arc allow. */
	float GetReachableLocalYaw(const float LocalYaw) const;

	/** @brief One traverse step that never swings through a part of the circle the turret may not face. */
	float GetNextLocalYaw(const float CurrentLocalYaw, const float TargetLocalYaw, const float MaxStep) const;

	bool GetIsInClosedYawArc(const float LocalYaw) const;

	/** @return LocalYaw, or the nearer edge of the closed arc when it lies inside. */
	float GetYawOutsideClosedArc(const float LocalYaw) const;

	/** @brief One traverse step that goes round the closed arc instead of through it. */
	float TurnAroundClosedArc(const float CurrentLocalYaw, const float TargetLocalYaw, const float MaxStep) const;

	// Stops the turret rotation timer.
	void StopTurretRotation();

	/** Set local yaw idle target and mark rotation as pending. */
	void SetIdleBaseLocalTarget();

	/** @brief Turns an idle-animating turret of a selected unit back to its front, so the player reads where it faces. */
	void SetIdleFrontTarget();

	/** Per-pointer validator; no logging to avoid noise before Init. */
	bool GetIsValidSceneSkeletalMesh() const;

	FTimerHandle M_WeaponSearchHandle;
	FTimerDelegate M_WeaponSearchDel;

	inline static constexpr double M_WeaponSearchTimeInterval = 0.3;

	float M_MaxTurretPitch;
	float M_MinTurretPitch;

	// Limits on the shown pitch only; wide open until SetAnimationPitchLimits narrows them.
	float M_MinAnimationPitch = -90.f;
	float M_MaxAnimationPitch = 90.f;

	// Middle of the closed arc in the space the root turns in; no arc is closed at half angle 0.
	float M_ClosedArcCenterLocalYaw = 0.f;
	float M_ClosedArcHalfAngle = 0.f;

	FRotator GetBaseRotation() const;

	/** @brief Resets target logic for new target. */
	void ResetTarget();

	/** @brief Sets target logic for new target. */
	void SetTarget(AActor* NewTarget);

	/**
	* @brief Stops all weapon fire, initiates Turret for next shot.
	* @param InvalidateTarget Whether the current target should be invalidated and the search for a new target should begin
	*/
	void StopAllWeaponsFire(bool InvalidateTarget = false);

	void DisableAllWeapons();

	/** @brief sets ActorTarget to the closest enemy actor that is in range of the first weapon on this turret.*/
	UFUNCTION()
	void GetClosestTarget();

	// Whether we are in range to the target to engage it.
	bool bM_IsInRange = false;

	/** @brief if the turret is rotated towards the target within margin to engage */
	bool bM_IsRotatedToEngage = false;

	/** @brief Whether the turret is fully rotated to the target rotator. */
	bool bM_IsFullyRotatedToTarget = false;

	// See SetIsHoldingFire.
	bool bM_IsHoldingFire = false;

	/**
	 * @brief Loops through all mounted weapons and calls fire on each weapon.
	 */
	UFUNCTION()
	void FireAllWeapons();

	// Goes through all mounted weapons to find the max turret range.
	void UpdateTurretRangeBasedOnWeapons();

	// Keeps track of range and squared range as well as the search radius for this weapon.
	UPROPERTY()
	FWeaponRangeData M_WeaponRangeData;

	// The weapon whose shells set the lead on aircraft targets: the fastest straight-flying projectile weapon,
	// else a hit-scan weapon. Null when the turret has neither: rockets, arcing shells, flame and lasers keep aiming
	// at the aircraft itself.
	UPROPERTY()
	TWeakObjectPtr<UWeaponState> M_AircraftLeadWeapon;

	// Whether M_AircraftLeadWeapon is hit-scan: it leads only by the aim refresh interval, not by a time of flight.
	bool bM_IsAircraftLeadWeaponHitScan = false;

	void OnTargetsFound(const TArray<AActor*>& Targets);
	bool GetIsTargetBelowMinimumRange(const FVector& TargetLocation) const;
	bool GetIsTargetWithinWeaponRange(const FVector& TargetLocation) const;
	void SearchForNewTargetBelowMinimumRange();
	// An attack order this turret refuses (GetCanEngageTargetActor, GetFollowsOwnerAttackOrders) leaves it auto-engaging.
	void KeepAutoEngagingInsteadOfOrder();

	bool bM_IsPendingTargetSearch;

	mutable bool bM_HasReportedMissingMesh = false;

	// The pending search was asked for before an attack order: its answer must not take the turret off that order.
	bool bM_IgnorePendingTargetSearch = false;

	/** @brief Registers the OnProjectileManagerLoaded callback to the ProjectileManager.
	 * This registers the reference on the weapon state if that weapon state is of Trace type.
	 */
	void SetupCallbackToProjectileManager();

	/** @brief Goes through the weapons, if it is a trace weapon we setup the reference to the projectile manager.*/
	void OnProjectileManagerLoaded(const TObjectPtr<ASmallArmsProjectileManager>& ProjectileManager);

	// Cached after callback when the manager is initialized; used to set the reference on added weapons.
	TWeakObjectPtr<ASmallArmsProjectileManager> M_ProjectileManager;

	// The player that owns this turret.
	int32 M_OwningPlayer = -1;

	/** Called on timer to update idle animation rotation. */
	void UpdateIdleAnimationRotation();

	/** Starts the idle animation timer if the turret is set to Idle_Animate. */
	void StartIdleAnimationTimer();

	/** Stops the idle animation timer. */
	void StopIdleAnimationTimer();

	FTurretIdleSelectState IdleSelectState;

	// When the turret is idle.
	void OnTurretIdle();
	// When the turret is not longer idle.
	void OnTurretActive();
	void OnTurretSelected();
	void OnTurretDeselected();


	UPROPERTY(Transient)
	FAmmoHpBarTrackerState M_AmmoTrackingState;

	UPROPERTY()
	TWeakObjectPtr<UVehicleFireFeedbackComponent> M_VehicleFireFeedbackComponent;

	bool GetIsValidVehicleFireFeedbackComponent() const;
	float GetTurretRootWorldYawDegrees() const;

	// ---- Automatic vehicle module registration on the owning tank ----

	/** @brief Lets the owning tank install this turret's modules once Blueprint BeginPlay added every weapon. */
	void BeginPlay_ScheduleVehicleModuleRegistration();
	friend class ATankMaster;
	void OnVehicleModuleRegistrationTimer();
	void EndPlay_CancelVehicleModuleRegistration();
	bool GetIsValidModuleRegistrationTank() const;

	// Tank that installs this turret's vehicle modules; weak because the tank owns this turret.
	UPROPERTY()
	TWeakObjectPtr<ATankMaster> M_ModuleRegistrationTank;

	FTimerHandle M_ModuleRegistrationTimerHandle;
};
