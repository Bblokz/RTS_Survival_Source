// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetLaunchTrace.h"
#include "GameFramework/Actor.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/GrenadeComponent/GrenadeAbilityTypes/GrenadeAbilityTypes.h"
#include "RTS_Survival/Player/Abilities.h"
#include "RTS_Survival/UnitData/UnitAbilityEntry.h"
#include "RTS_Survival/Utils/CollisionSetup/TriggerOverlapLogic.h"
#include "RTS_Survival/Weapons/WeaponData/RTSDamageTypes/RTSDamageTypes.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "GrenadeComponent.generated.h"

class ASquadUnit;
class UNiagaraComponent;
class UPrimitiveComponent;
class UNiagaraSystem;
class USoundBase;
class USoundAttenuation;
class USoundConcurrency;
class UStaticMesh;
class UStaticMeshComponent;
class ASquadController;
class URTSComponent;

UENUM()
enum class EGrenadeAbilityState : uint8
{
	NotActive,
	MovingToThrowPosition,
	Throwing,
	ResupplyingGrenades
};

/**
 * @brief Lingering fire left behind by incendiary grenades such as the molotov.
 * The area deals damage every tick after the impact; a BurnDuration of 0 disables it.
 */
USTRUCT(BlueprintType)
struct FGrenadeBurnAreaSettings
{
	GENERATED_BODY()

	// Seconds the impact area keeps burning after the explosion; 0 means no burn area.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Grenades|Burn")
	float BurnDuration = 0.f;

	// Seconds between two burn damage ticks.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Grenades|Burn")
	float BurnTickInterval = 1.f;

	// Damage at the centre of the burn area per tick, before falloff and armor.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Grenades|Burn")
	float BurnDamagePerTick = 0.f;

	// Radius of the burn area; 0 uses the grenade's AoeRange.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Grenades|Burn")
	float BurnRadius = 0.f;

	bool GetIsBurnAreaEnabled() const
	{
		return BurnDuration > 0.f && BurnTickInterval > 0.f && BurnDamagePerTick > 0.f;
	}
};

/**
 * @brief Settings for grenade throwing behaviour configured per squad.
 */
USTRUCT(BlueprintType)
struct FGrenadeComponentSettings
{
	GENERATED_BODY()

	// Max distance at which squad units can throw grenades at the target.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Grenades")
	float ThrowRange = 400.f;

	// Copied onto a planted charge so its shock can outlive the squad and its component.
	float InfantryShockRadius = 0.f;
	float InfantryThrowScale = 1.f;

	// Radius of the grenade explosion damage.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Grenades")
	float AoeRange = 300.f;

	// Base damage applied at the center of the explosion.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Grenades")
	float Damage = 40.f;

	// Rear armor threshold that still receives full AOE damage.
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="Mine")
	float FullArmorPen = 0.f;

	// Higher values reduce damage more quickly as rear armor approaches MaxArmorPen.
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="Mine")
	float ArmorPenFallOff = 0.f;

	// Rear armor level that fully negates AOE damage.
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="Mine")
	float MaxArmorPen = 0.f;

	// Damage type of the explosion and of the burn area (Fire for molotovs).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Grenades")
	ERTSDamageType DamageType = ERTSDamageType::Kinetic;

	// Damage falloff exponent applied across the AOE radius.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Grenades")
	float AoeDamageExponentReduction = 1.f;

	// Seconds the grenade lies (or sticks) after landing before it explodes, so units can react; 0 explodes on impact.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Grenades", meta=(ClampMin="0"))
	float FuseSecondsAfterLanding = 0.f;

	// A grenade landing on or next to an enemy vehicle attaches to its hull and explodes there (AT grenades).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Grenades")
	bool bStickToVehicles = false;

	// Cooldown between grenade throws for the squad.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Grenades")
	float Cooldown = 10.f;

	// Number of squad units selected to throw grenades.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Grenades")
	int32 SquadUnitsThrowing = 1;

	// Amount of grenades each selected squad unit throws.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Grenades")
	int32 GrenadesPerSquad = 1;

	// 1.67 seconds is the default duration of the throw animation montage.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Grenades")
	float GrenadeThrowMontageDuration = 1.67;

	// 0 keeps the hand-throw arc (2 m apex, 2 s flight). Above 0 the grenade is lobbed: it leaves at this pitch and
	// its apex and flight time follow from the distance, so it drops steeply behind walls (rifle grenades).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Grenades", meta=(ClampMin="0", ClampMax="80"))
	float LaunchPitchDegrees = 0.f;

	// Turns the grenade mesh along its flight path (finned rifle grenades fly nose first).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Grenades")
	bool bOrientAlongFlight = false;

	// Mesh override used by the grenade actor when thrown.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Grenades")
	TObjectPtr<UStaticMesh> GrenadeMesh = nullptr;

	// Sound effect played when the grenade explodes.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Grenades|SoundHandling")
	TObjectPtr<USoundBase> ExplosionSound = nullptr;

	// Attenuation settings used for the grenade explosion sound.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Grenades|SoundHandling")
	TObjectPtr<USoundAttenuation> ExplosionSoundAttenuation = nullptr;

	// Concurrency settings used for the grenade explosion sound.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Grenades|SoundHandling")
	TObjectPtr<USoundConcurrency> ExplosionSoundConcurrency = nullptr;

	// Niagara effect spawned at the explosion location.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Grenades")
	TObjectPtr<UNiagaraSystem> ExplosionEffect = nullptr;

	// Scale applied to the grenade explosion Niagara effect.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Grenades")
	FVector ExplosionEffectScale = FVector::OneVector;

	// Optional effect attached to the grenade's "GrenadeEffect" mesh socket while held and in flight (molotov rag flame).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Grenades")
	TObjectPtr<UNiagaraSystem> AttachedGrenadeEffect = nullptr;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Grenades")
	FVector AttachedGrenadeEffectScale = FVector::OneVector;

	// Lingering fire after the impact; the explosion effect is stopped when the burn ends.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Grenades|Burn")
	FGrenadeBurnAreaSettings BurnArea;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Grenades")
	EGrenadeAbilityType GrenadeAbility = static_cast<EGrenadeAbilityType>(0);
	
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Grenades")
	int32 PreferredIndex = -1;
};

// Where a pooled grenade is in its life; only Idle grenades can be handed to a thrower.
enum class EGrenadeActorState : uint8
{
	Idle,
	InHand,
	Flying,
	// Landed (on the ground or stuck to a vehicle) and counting down.
	Fusing,
	// Exploded and hidden while its burn area (molotov fire) still deals damage.
	Burning
};

class AGrenadeActor;
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnGrenadeLanded, AGrenadeActor* /*Grenade*/, AActor* /*StuckToVehicle*/);
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnGrenadeExploded, AGrenadeActor* /*Grenade*/, const FVector& /*Location*/);

/**
 * @brief Grenade actor thrown by squads and reused through pooling.
 * Flies an arc to its target, lands (sticking to vehicles when the settings ask for it), counts down its fuse and
 * explodes where it lies, measuring the AOE to each victim's hull.
 */
UCLASS()
class AGrenadeActor : public AActor
{
	GENERATED_BODY()
	friend class UGrenadeComponent;
	friend class URifleGrenadeVolleyAimAbilityComponent;
	friend class UChargeLayerAimAbilityComponent;

	// Optional because a volley can outlive its vehicle.
	UPROPERTY()
	TWeakObjectPtr<AActor> M_NetVehicle;
	bool bM_VehicleReplay = false;

	uint16 M_NetThrowId = 0;
	void NetCopy_Expire();
	void NetCopy_Release(float Late);
	void NetCopy_Impact(const FVector& Point);

public:
	AGrenadeActor();

	/**
	 * @brief Launches the grenade; it lands after the flight time and explodes after its fuse.
	 * @param DamageParams Settings for damage falloff, fuse, sticking and visuals.
	 * @param StartLocation Location where the throw starts.
	 * @param EndLocation Target location to land at.
	 * @param OwningPlayer Player owning the grenade for team awareness.
	 * @param OverrideMesh Mesh to show, null keeps the current one.
	 */
	void ThrowAndExplode(const FGrenadeComponentSettings& DamageParams, const FVector& StartLocation,
	                     const FVector& EndLocation, const int32 OwningPlayer, UStaticMesh* OverrideMesh);

	void SetGrenadeMesh(UStaticMesh* OverrideMesh);
	void SetInHand();
	void ResetGrenade();

	/**
	 * @brief Makes a thrown grenade follow a vehicle during its flight, so it lands (and sticks) on it.
	 * @param Vehicle Vehicle the throw was aimed at.
	 * @param LocalTargetOffset Aimed point in the vehicle's local space.
	 */
	void TrackVehicle(AActor* Vehicle, const FVector& LocalTargetOffset);

	/**
	 * @brief Starts the optional effect on the grenade mesh socket, e.g. the burning rag of a molotov.
	 * @param AttachedEffect Effect to play; null stops any running attached effect.
	 * @param EffectScale Relative scale of the attached effect.
	 */
	void ActivateAttachedEffect(UNiagaraSystem* AttachedEffect, const FVector& EffectScale);
	void DeactivateAttachedEffect();

	bool GetIsAvailableForThrow() const;
	EGrenadeActorState GetGrenadeState() const { return M_State; }

	// Pooled radius id of the blast-radius warning shown while the fuse burns; INDEX_NONE when none is shown.
	int32 GetFuseWarningRadiusId() const { return M_FuseWarningRadiusId; }

	// The squad's pool is going away: grenades in the air, on a fuse or burning finish first and then destroy themselves.
	void ReleaseFromPool();

	FOnGrenadeLanded OnGrenadeLanded;
	FOnGrenadeExploded OnGrenadeExploded;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	// Lingering burn area of the last impact; runs on its own timer so it survives the grenade being hidden.
	struct FGrenadeBurnState
	{
		FVector BurnLocation = FVector::ZeroVector;
		int32 TicksRemaining = 0;
		float DamagePerTick = 0.f;
		float Radius = 0.f;
		float DamageFalloffExponent = 1.f;
		float FullArmorPen = 0.f;
		float ArmorPenFallOff = 0.f;
		float MaxArmorPen = 0.f;
		ERTSDamageType DamageType = ERTSDamageType::Fire;
		// Player that threw the grenade; each burn tick damages whoever is hostile to it at that moment.
		int32 OwningPlayer = INDEX_NONE;
		FTimerHandle BurnTickTimerHandle;
	};

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> M_StaticMeshComponent;

	// Plays the optional AttachedGrenadeEffect on the mesh socket; never auto-activates.
	UPROPERTY()
	TObjectPtr<UNiagaraComponent> M_AttachedEffectComponent;

	// Impact effect of the running burn area, stopped when the burn ends.
	UPROPERTY()
	TWeakObjectPtr<UNiagaraComponent> M_BurnImpactEffectComponent;

	UPROPERTY()
	TObjectPtr<UNiagaraSystem> M_ExplosionEffect;

	UPROPERTY()
	TObjectPtr<USoundBase> M_ExplosionSound;

	UPROPERTY()
	TObjectPtr<USoundAttenuation> M_ExplosionSoundAttenuation;

	UPROPERTY()
	TObjectPtr<USoundConcurrency> M_ExplosionSoundConcurrency;

	// Settings and owner of the throw in flight; the fuse and the explosion read them after landing.
	UPROPERTY()
	FGrenadeComponentSettings M_ThrowSettings;

	int32 M_ThrowOwningPlayer = INDEX_NONE;

	FVector M_ExplosionEffectScale;
	float M_ThrowDuration;
	// Apex above the straight line from release to landing; set per throw (lobbed grenades go higher on long throws).
	float M_ArcHeight;

	#if RTS_WITH_MAP_TESTS
	friend class UGrenadeBenchmarkSubsystem;
	friend class UFieldKitRifleGrenadeTestSubsystem;
	// What last made a lobbed arc climb higher; logged by the rifle grenade test.
	mutable FString M_LastArcBlocker;
	// Measure the hand relative to the hull at release, before the vehicle drives on during flight.
	FVector M_VehicleLocalRelease = FVector::ZeroVector;
#endif
	FVector M_StartLocation;
	FVector M_EndLocation;

	// Vehicle the landing point follows during the flight (sticky AT grenades); usually null.
	TWeakObjectPtr<AActor> M_TrackedVehicle;
	FVector M_TrackedLocalOffset = FVector::ZeroVector;

	FTimerHandle M_ThrowTimerHandle;
	FTimerHandle M_LandingTimerHandle;
	FTimerHandle M_FuseTimerHandle;
	// Client: takes the copy away when the host's explosion is never told.
	FTimerHandle M_NetExpireTimerHandle;

	FGrenadeBurnState M_BurnState;
	EGrenadeActorState M_State = EGrenadeActorState::Idle;
	int32 M_FuseWarningRadiusId = INDEX_NONE;
	bool bM_DestroyWhenDone = false;

	bool GetIsValidStaticMeshComponent() const;
	bool GetIsValidAttachedEffectComponent() const;
	void CacheEffectData(const FGrenadeComponentSettings& DamageParams);
	void StartThrowTimer();
	void OnTickThrow();
	void OnLanded();

	/**
	 * @brief Attaches the grenade to the closest enemy vehicle hull near its landing spot.
	 * @return The vehicle it stuck to, or null when no vehicle is close enough.
	 */
	AActor* TryStickToVehicle();
	void SettleOnGround();

	/**
	 * @brief Shows the blast radius on the ground, filling up until the fuse runs out, so units can react.
	 * @param FuseSeconds Seconds until the explosion.
	 * @param bIsStuckToVehicle The warning follows the grenade when it rides on a vehicle.
	 */
	void ShowFuseWarning(float FuseSeconds, bool bIsStuckToVehicle);
	void HideFuseWarning();
	void Explode();
	void ClearThrowTimers();
	void NetCopy_Landed();
	void StartChargeCountdown();
	void UpdateChargeCountdown();
	void ApplyChargeShock(const FVector& Location) const;
	FTimerHandle M_ChargeCountdownTimer;
	void ApplyVehicleMolotovImpact(AActor* Vehicle);
	void DestroyIfReleased();
	// Returns the spawned impact effect so a burn area can stop it when the fire ends.
	UNiagaraComponent* PlayExplosionFX(const FVector& ExplosionLocation) const;

	/**
	 * @brief Keeps damaging the impact area for the burn duration (molotov fire); no-op when the burn is disabled.
	 * @param DamageParams Settings of the grenade that exploded.
	 * @param BurnLocation Centre of the burn area.
	 * @param OwningPlayer Player owning the grenade, decides who takes damage.
	 * @param ImpactEffect Impact effect to stop when the burn ends; may be null.
	 * @return True when a burn area started.
	 */
	bool StartBurnArea(const FGrenadeComponentSettings& DamageParams, const FVector& BurnLocation,
	                   const int32 OwningPlayer, UNiagaraComponent* ImpactEffect);
	void OnBurnTick();
	void StopBurnArea();
	// Picks the apex and flight time of this throw: the fixed hand arc, or a lob at LaunchPitchDegrees.
	void SetupFlightArc(const FGrenadeComponentSettings& DamageParams);
	FVector CalculateArcLocation(const float Alpha) const;
	FVector CalculateArcDirection(const float Alpha) const;
	// Lobbed grenades (LaunchPitchDegrees): steepen the arc until it clears walls between thrower and target.
	void RaiseArcOverObstacles(const float Distance);
	bool GetIsArcBlocked() const;
	/**
	 * @brief Traces one segment of a lobbed arc; soldiers and vehicles in the way are skipped, since only cover such
	 * as walls should make the lob climb.
	 * @param World World to trace in.
	 * @param From Segment start on the arc.
	 * @param To Segment end on the arc.
	 * @param Params Query params; skipped units are added to its ignore list for the next segments.
	 * @param InOutIgnoredUnits Units skipped so far on this arc; past the limit a unit counts as blocking.
	 * @return Whether something other than a skipped unit blocks the segment.
	 */
	bool GetIsArcSegmentBlocked(const UWorld& World, const FVector& From, const FVector& To,
	                            FCollisionQueryParams& Params, int32& InOutIgnoredUnits) const;
};

/**
 * @brief Component handling grenade throwing ability for eligible squads.
 */
UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class UGrenadeComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UGrenadeComponent();

	float GetGrenadeAoeRange() const;
	float GetThrowRange() const;
	static bool IsVehicleMolotovPosition(const FTransform& Vehicle, const FVector& Origin, float Range);

	/**
	 * @brief The enemy armoured vehicle an order at this spot means: the closest hull within the radius a sticky
	 * grenade order uses. Shared with the vehicle rifle-grenade volley card.
	 * @param World World to search.
	 * @param Location The ordered spot.
	 * @param OwningPlayer Player giving the order; only vehicles it can damage count.
	 * @param IgnoredActor The unit giving the order.
	 * @return The vehicle, or null when none is there.
	 */
	static AActor* FindOrderedTargetVehicle(UWorld& World, const FVector& Location, int32 OwningPlayer,
	                                        const AActor* IgnoredActor);
	static FVector GetVehicleMolotovApproach(const FTransform& Vehicle, float Range);
	int32 GetSquadUnitsThrowing() const { return M_Settings.SquadUnitsThrowing; }

	/** @return True when an order at this location would be acted on now: grenades in hand and not mid-throw. */
	bool GetCanThrowGrenadeNow() const { return CanUseGrenades(); }

	/**
	 * @brief The same range test and walk target an order at this location uses, for the aim preview.
	 * @param TargetLocation Where the grenade would land.
	 * @param OutThrowLocation Where the squad walks to before throwing; only set when out of range.
	 * @return True when the squad has to walk before it can throw.
	 */
	bool GetMustMoveToThrow(const FVector& TargetLocation, FVector& OutThrowLocation) const;

	/**
	 * @brief Initializes the component with its owning squad controller.
	 * @param SquadController Controller owning this component.
	 */
	virtual void Init(ASquadController* SquadController);

	/**
	 * @brief Executes the throw grenade ability at the target location.
	 * @param TargetLocation World position for the grenade throw.
	 */
	void ExecuteThrowGrenade(const FVector& TargetLocation);

	void TerminateThrowGrenade();
	void CancelThrowGrenade();

	EGrenadeAbilityType GetGrenadeAbilityType() const;
	static void NetCopy_Throw(const struct FRTSNetEventPlayArgs& Args);
	static void NetCopy_VehicleImpact(const struct FRTSNetCuePlayArgs& Args);
	static void NetCopy_Explode(const struct FRTSNetEventPlayArgs& Args);

	bool GetIsValidSquadController() const;

	void OnSquadUnitArrivedAtThrowLocation(ASquadUnit* SquadUnit);
	void OnSquadUnitDied(ASquadUnit* DeadUnit);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// Hooks for grenades that are fired from a weapon instead of thrown by hand (rifle grenades).
	// Full-body animation each thrower plays when its throw starts.
	virtual void PlayThrowAnimation(ASquadUnit& Thrower) const;
	// Soldiers that cannot throw (e.g. no rifle to launch from) are skipped when the throwers are picked.
	virtual bool GetCanUnitThrow(const ASquadUnit& SquadUnit) const { return true; }
	virtual bool GetHidesWeaponWhileThrowing() const { return true; }
	// Seconds from the start of the throw animation until the grenade leaves.
	virtual float GetReleaseDelaySeconds() const { return M_Settings.GrenadeThrowMontageDuration; }
	// Seconds the thrower keeps its weapon down after the release, so a firing pose is not cut by the next shot.
	virtual float GetPostReleaseHoldSeconds() const { return 0.f; }

	/**
	 * @brief Where the grenade sits until it leaves: the right hand by default, a weapon muzzle for rifle grenades.
	 * @param Thrower Soldier that throws or fires the grenade.
	 * @param OutSocketName Socket on the returned component; None for its origin.
	 * @return Component to attach the grenade to; null when the thrower has none.
	 */
	virtual USceneComponent* GetGrenadeAttachParent(const ASquadUnit& Thrower, FName& OutSocketName) const;

	// True: the grenade leaves from where it is attached (a muzzle) instead of the hand socket.
	virtual bool GetLaunchesFromAttachedPoint() const { return false; }

	// Settings for the grenade about to leave; a subclass can switch ammunition per target.
	virtual FGrenadeComponentSettings GetLaunchSettings() const { return M_Settings; }

	/**
	 * @brief Called the moment a grenade leaves, for launch effects (muzzle flash, report).
	 * @param Thrower Soldier that launched it.
	 * @param LaunchLocation World location the grenade left from.
	 */
	virtual void OnGrenadeLaunched(ASquadUnit& Thrower, const FVector& LaunchLocation) const
	{
	}

	// The enemy vehicle under the ordered target point, when the settings track vehicles; null otherwise.
	AActor* GetOrderedTargetVehicle() const { return M_ThrowSequenceState.TargetVehicle.Get(); }
	int32 GetOwningPlayerOfGrenades() const { return M_OwningPlayer; }

private:
	struct FGrenadeThrowerState
	{
		TWeakObjectPtr<ASquadUnit> M_SquadUnit = nullptr;
		TWeakObjectPtr<AGrenadeActor> M_AttachedGrenade = nullptr;
		FVector M_AttachedGrenadeScale = FVector::OneVector;
		int32 M_GrenadesRemaining = 0;
		FTimerHandle M_ThrowTimerHandle;
	};

	struct FGrenadeThrowSequenceState
	{
		FVector TargetLocation = FVector::ZeroVector;
		FVector ThrowLocation = FVector::ZeroVector;
		// Sticky grenades only: the enemy vehicle under the target point and the aimed point on it.
		TWeakObjectPtr<AActor> TargetVehicle = nullptr;
		FVector TargetVehicleLocalOffset = FVector::ZeroVector;
		uint64 VehicleOrderSerial = 0;
		bool bM_HasRepositioned = false;
		bool bM_IsWaitingForArrival = false;
		bool bM_HasStarted = false;
		// Once a grenade has left a hand, cancelling the throw keeps the cooldown so cancelling cannot dodge it.
		bool bM_HasReleasedGrenade = false;
	};

	FUnitAbilityEntry CreateGrenadeAbilityEntry(const EAbilityID AbilityId) const;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Setup", meta=(AllowPrivateAccess="true"))
	FGrenadeComponentSettings M_Settings;

	UPROPERTY()
	TWeakObjectPtr<ASquadController> M_SquadController;

	UPROPERTY()
	TWeakObjectPtr<URTSComponent> M_RTSComponent;

	UPROPERTY()
	TArray<TObjectPtr<AGrenadeActor>> M_GrenadePool;

	EGrenadeAbilityState M_AbilityState;
	int32 M_GrenadesRemaining;
	FTimerHandle M_CooldownTimerHandle;

	// Tracks the active throw sequence and requested throw locations.
	FGrenadeThrowSequenceState M_ThrowSequenceState;

	// Tracks which squad units are currently throwing grenades and how many remain.
	TArray<FGrenadeThrowerState> M_ThrowerStates;

	void Init_SetAbilityWhenSquadDataLoaded();
	friend class UBreachChargeComponent;
	friend class UFlashbangComponent;
	friend class URifleGrenadeComponent;
	friend class UFieldKitRifleGrenadeTestSubsystem;
	bool HasPlanterAt(const FVector& Target) const;
	void PlaceBreachCharge();
	/** @brief Host: a placed charge is no throw, so nothing else tells the client about it. */
	void NetCopy_NotePlacedCharge(AGrenadeActor& Charge, const FVector& Target) const;
	friend class FVehicleMolotovAITest;
	friend class UGrenadeBenchmarkSubsystem;
	void ConfigureVehicleMolotov();
	void AddVehicleMolotovIfEligible();
	bool CanReleaseAtVehicle(const FVector& Origin) const;
	void AbortUnreleasedThrow();
	void RepositionForVehicleMolotov();
	void MoveToUpdatedRear(uint64 OrderSerial);
	void BeginPlay_CacheOwningPlayer();
	void BeginPlay_CreateGrenadePool();
	void ExecuteThrowGrenade_MoveOrThrow(const FVector& TargetLocation);
	FVector CalculateThrowMoveLocation(const FVector& TargetLocation) const;
	void CacheThrowSequenceLocations(const FVector& TargetLocation);
	void CacheTargetVehicle(const FVector& TargetLocation);
	void TrackTargetVehicle(AGrenadeActor& Grenade, const FVector& ThrowStartLocation) const;
	void StartThrowSequence();
	void BuildThrowerStates();
	/**
	 * @brief An explosion can reach playout while its throw is still waiting for the roster.
	 * @param World Client world that owns the pool.
	 * @param Id Host throw number.
	 * @param Point Authoritative impact location.
	 * @param Retries Remaining opportunities to match the throw.
	 */
	static void NetCopy_FindImpact(UWorld& World, uint16 Id, FVector Point, int32 Retries);
	// Scope both rifle and hand grenade release at the actual launch, after any montage delay.
	void PresentGrenadeLaunch(ASquadUnit& Thrower, const FVector& Location, const AGrenadeActor& Grenade) const
	{
#if RTS_WITH_MAP_TESTS
		FRTSNetLaunchTrace ReleaseTrace(Grenade.M_NetThrowId);
#endif
		OnGrenadeLaunched(Thrower, Location);
#if RTS_WITH_MAP_TESTS
		ReleaseTrace.Started();
#endif
	}
	void NetCopy_NoteThrow(ASquadUnit& Soldier, AGrenadeActor& Grenade) const;
	void NetCopy_StartThrow(ASquadUnit& Soldier, const struct FRTSNetGrenadeCast& CastData);
	void StartThrowForThrower(FGrenadeThrowerState& ThrowerState);
	void DisableThrowerWeapon(const FGrenadeThrowerState& ThrowerState) const;
	void EnableThrowerWeapon(const FGrenadeThrowerState& ThrowerState) const;
	// Re-arms the weapon now, or after GetPostReleaseHoldSeconds so the firing pose plays out.
	void EnableThrowerWeaponAfterRelease(const FGrenadeThrowerState& ThrowerState);
	static void EnableWeaponOfUnit(ASquadUnit* SquadUnit);
	void CancelThrowSequence();
	void CancelThrowerState(FGrenadeThrowerState& ThrowerState);
	void StartThrowTimer(FGrenadeThrowerState& ThrowerState);
	void OnThrowMontageFinished(TWeakObjectPtr<ASquadUnit> SquadUnit);
	void ClearThrowTimer(FGrenadeThrowerState& ThrowerState);
	void ResetThrowerState(FGrenadeThrowerState& ThrowerState);
	void AttachGrenadeToThrower(FGrenadeThrowerState& ThrowerState, AGrenadeActor* Grenade);
	void DetachGrenadeFromThrower(FGrenadeThrowerState& ThrowerState);
	FVector GetThrowStartLocation(const FGrenadeThrowerState& ThrowerState) const;
	FGrenadeThrowerState* FindThrowerState(const TWeakObjectPtr<ASquadUnit>& SquadUnit);
	bool HasPendingThrows() const;
	void ResetThrowSequenceState();
	void OnThrowFinished();
	void StartCooldown();
	void ResetCooldown();
	// A throw cancelled before any grenade left a hand gives back its grenade and stops the cooldown.
	void RefundCancelledThrow();
	bool CanUseGrenades() const;
	AGrenadeActor* AcquireGrenade();
	AGrenadeActor* SpawnFallbackGrenade();
	void DestroyGrenadePool();
	void SetAbilityToResupplying();
	void SetAbilityToThrowGrenade();
	void SetAbilityToCancel();
	void ReportIllegalStateTransition(const FString& FromState, const FString& ToState) const;
	bool GetIsValidRTSComponent() const;

	int32 M_OwningPlayer;
};
