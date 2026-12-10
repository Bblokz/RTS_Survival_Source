// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RTS_Survival/Weapons/AimOffsetProvider/AimOffsetProvider.h"
#include "CrowRoost.generated.h"

class ACrowHitProxy;
class ACrowRoost;
class UInstancedStaticMeshComponent;
class UNiagaraSystem;
class USceneComponent;
class USoundAttenuation;
class USoundBase;
class USoundConcurrency;
class USphereComponent;
class UStaticMesh;

/** When the crows of a roost take off and when they dare to come back. */
USTRUCT(BlueprintType)
struct FCrowRoostTriggerSettings
{
	GENERATED_BODY()

	// A living soldier or vehicle of any player within this 2D distance of the actor scatters the roost.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Trigger", meta=(ClampMin="50"))
	float TriggerRadius = 900.f;

	// No unit inside the trigger radius (and no hit on a crow) for this long before the crows return.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Trigger", meta=(ClampMin="0"))
	float CalmSeconds = 12.f;

	// Seconds between two unit checks; the first check of every roost is delayed randomly so roosts do not all
	// check on the same frame.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Trigger", meta=(ClampMin="0.05"))
	float PollInterval = 0.25f;

	// Each crow waits a random time up to this before it takes off, so the roost does not lift as one body.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Trigger", meta=(ClampMin="0"))
	float MaxTakeOffDelay = 0.35f;

	// Each crow waits a random time up to this before it starts its way back.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Trigger", meta=(ClampMin="0"))
	float MaxReturnDelay = 3.f;
};

/** How the crows of a roost fly once scattered. Fast and jinking on purpose: they must be hard to hit. */
USTRUCT(BlueprintType)
struct FCrowRoostFlightSettings
{
	GENERATED_BODY()

	// Speed while fleeing, picked per crow between these two (cm/s).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Flight", meta=(ClampMin="100"))
	float FleeSpeedMin = 1100.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Flight", meta=(ClampMin="100"))
	float FleeSpeedMax = 1500.f;

	// Speed while circling and on the way back (cm/s).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Flight", meta=(ClampMin="100"))
	float CruiseSpeed = 850.f;

	// Height above the actor a crow climbs to, picked per crow between these two.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Flight", meta=(ClampMin="100"))
	float FlightHeightMin = 800.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Flight", meta=(ClampMin="100"))
	float FlightHeightMax = 1400.f;

	// How far a crow flees from what scared it before it starts circling.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Flight", meta=(ClampMin="100"))
	float FleeDistance = 2200.f;

	// Half angle of the cone around "straight away from the threat" a crow picks its flee direction in.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Flight", meta=(ClampMin="0", ClampMax="180"))
	float FleeSpreadDegrees = 65.f;

	// Radius of the circle around the actor the crows wait on until the roost is calm again.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Flight", meta=(ClampMin="100"))
	float CircleRadius = 1700.f;

	// Sideways and vertical weaving while fleeing, as a fraction of the flight direction; 0 flies straight.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Flight", meta=(ClampMin="0", ClampMax="2"))
	float JinkStrength = 0.6f;

	// Weaves per second.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Flight", meta=(ClampMin="0"))
	float JinkFrequency = 1.8f;

	// How fast a crow can change direction (degrees/s).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Flight", meta=(ClampMin="10"))
	float TurnRateDegrees = 230.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Flight", meta=(ClampMin="0"))
	float MaxBankDegrees = 50.f;
};

/** Meshes and effects of a roost; every entry may be left empty (that part is then simply not drawn). */
USTRUCT(BlueprintType)
struct FCrowRoostVisuals
{
	GENERATED_BODY()

	// Static sitting crow, pivot at the feet.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Visuals")
	TObjectPtr<UStaticMesh> PerchedMesh;

	// VAT flying crow using M_Bird_VAT (same mesh as the ambient crow flock), flying along its +X.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Visuals")
	TObjectPtr<UStaticMesh> FlyingMesh;

	// Static dead crow that drops to the ground and stays; empty = a shot crow just vanishes in the feather puff.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Visuals")
	TObjectPtr<UStaticMesh> DeadCrowMesh;

	// One-shot effect spawned where a crow is killed.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Visuals")
	TObjectPtr<UNiagaraSystem> FeatherPuff;

	// Moves the perched mesh relative to its perch point (in the crow's own yaw-rotated space).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Visuals")
	FVector PerchedMeshOffset = FVector::ZeroVector;

	// Added to the yaw of the flying mesh when it does not fly along its +X.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Visuals")
	float FlyingMeshYawOffset = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Visuals", meta=(ClampMin="0.01"))
	float PerchedScale = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Visuals", meta=(ClampMin="0.01"))
	float FlyingScale = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Visuals", meta=(ClampMin="0.01"))
	float DeadScale = 1.f;

	// Each crow is scaled by 1 +- this on top of the scales above.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Visuals", meta=(ClampMin="0", ClampMax="0.5"))
	float ScaleVariation = 0.08f;
};

/**
 * Caws played when the crows of a roost are made to take off or one of them is hit.
 * Limited twice so a battle through many roosts does not turn into a wall of crows: a cooldown per roost and a
 * minimum gap between any two crow sounds in the whole world.
 */
USTRUCT(BlueprintType)
struct FCrowRoostSounds
{
	GENERATED_BODY()

	// One is picked at random each time, never the same one twice in a row in a world; empty = the roost is silent.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Sounds")
	TArray<TObjectPtr<USoundBase>> ScatterSounds;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Sounds")
	TObjectPtr<USoundAttenuation> Attenuation;

	// Optional extra cap on how many crow sounds may play at once.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Sounds")
	TObjectPtr<USoundConcurrency> Concurrency;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Sounds", meta=(ClampMin="0"))
	float Volume = 1.f;

	// Pitch picked per play between these two.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Sounds", meta=(ClampMin="0.2", ClampMax="3"))
	float PitchMin = 0.92f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Sounds", meta=(ClampMin="0.2", ClampMax="3"))
	float PitchMax = 1.08f;

	// After a caw this roost stays silent this long, whatever scares or hits its crows.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Sounds", meta=(ClampMin="0"))
	float RoostCooldownSeconds = 20.f;

	// No crow sound of any roost starts within this many seconds of the last one in the same world.
	// Caws out of hearing range are skipped and take neither cooldown, so far-off fights do not mute the near roosts.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Sounds", meta=(ClampMin="0"))
	float WorldMinGapSeconds = 8.f;
};

enum class ECrowRoostCrowState : uint8
{
	Perched,
	WaitingForTakeOff,
	Fleeing,
	Circling,
	Returning,
	FallingDead,
	DeadOnGround,
	// Dead without a dead mesh: nothing left to draw or update.
	Gone
};

/** Runtime state of one crow; its index is its instance index in all three instanced meshes. */
USTRUCT()
struct FCrowRoostCrow
{
	GENERATED_BODY()

	ECrowRoostCrowState State = ECrowRoostCrowState::Perched;

	// World location of the feet when sitting.
	FVector PerchLocation = FVector::ZeroVector;
	float PerchYaw = 0.f;

	FVector Location = FVector::ZeroVector;
	FVector Direction = FVector::ForwardVector;
	float Speed = 0.f;

	FVector FleeTarget = FVector::ZeroVector;
	float FleeSpeed = 0.f;
	// World Z this crow flies at while fleeing and circling.
	float FlightZ = 0.f;
	float OrbitDirection = 1.f;
	float OrbitRadius = 0.f;

	// Counts down: take-off delay, then the time left to flee, then the return delay, then the landing time-out.
	float StateSecondsLeft = 0.f;

	float JinkPhase = 0.f;
	float Roll = 0.f;
	float Scale = 1.f;

	FVector FallVelocity = FVector::ZeroVector;
	// World Z a dead crow comes to rest on.
	float RestZ = 0.f;

	TWeakObjectPtr<ACrowHitProxy> HitProxy;
};

/**
 * @brief The weapon-hit body of one crow: spawned and moved by ACrowRoost, never placed by hand.
 * One actor per crow (only a query sphere, no mesh, no tick) because the weapon code hands damage to the hit ACTOR:
 * hitscan weapons pass no hit location and area damage scales with the hit actor's location.
 * @note Aim points: a unit ordered to attack a crow aims at the centre of this body, not at the default points
 * (a metre above it) that would miss a bird-sized sphere.
 */
UCLASS(NotPlaceable, NotBlueprintable, Transient)
class RTS_SURVIVAL_API ACrowHitProxy : public AActor, public IAimOffsetProvider
{
	GENERATED_BODY()

public:
	ACrowHitProxy();

	virtual void GetAimOffsetPoints(TArray<FVector>& OutLocalOffsets) const override;

	/**
	 * @brief Ties the body to its crow, makes it hittable by the weapons of every player and pickable as an
	 * attack target (attack button, then a click on the crow).
	 * @param Roost Roost that owns the crow.
	 * @param CrowIndex Index of the crow in the roost.
	 * @param HitRadius Radius of the sphere weapons have to hit, in cm.
	 * @param ClickRadius How near the cursor ray has to pass, in cm; 0 = the crow cannot be clicked.
	 * @param bFoundByAreaDamage Whether explosions (object-type sweeps for destructibles) find the body.
	 */
	void InitHitProxy(ACrowRoost* Roost, int32 CrowIndex, float HitRadius, float ClickRadius,
	                  bool bFoundByAreaDamage);

	/** Stops all further hits and lets the actor expire; weapons may still hold the pointer for this frame. */
	void RetireHitProxy();

	// Any damage kills the crow. Never returns 0: weapons read 0 as "killed a unit" and play kill feedback.
	virtual float TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator,
	                         AActor* DamageCauser) override;

	ACrowRoost* GetRoost() const { return M_Roost.Get(); }
	int32 GetCrowIndex() const { return M_CrowIndex; }

	/**
	 * @brief Finds the living crow a cursor ray passes, for the attack button.
	 * @param World World to search.
	 * @param RayStart Start of the cursor ray.
	 * @param RayDirection Direction of the cursor ray.
	 * @param MaxRayDistance How far along the ray a crow counts, in cm: the distance to what the cursor trace hit,
	 * so a crow behind a wall is not picked through it.
	 * @return The nearest crow along the ray that the ray passes within its click radius, or null.
	 * @note Why not a clickable sphere: a sphere in the visibility channel is also found by move orders, building
	 * placement, the minimap and the camera, which all trace that channel for the ground.
	 */
	static ACrowHitProxy* FindCrowOnRay(const UWorld* World, const FVector& RayStart, const FVector& RayDirection,
	                                    float MaxRayDistance);

private:
	UPROPERTY()
	TObjectPtr<USphereComponent> M_HitSphere;

	TWeakObjectPtr<ACrowRoost> M_Roost;
	int32 M_CrowIndex = INDEX_NONE;

	// Larger than the hit sphere: a bird-sized target cannot be clicked. 0 = not clickable.
	float M_ClickRadius = 0.f;
	bool bM_Retired = false;

	bool GetIsValidHitSphere() const;
};

/**
 * @brief A group of crows sitting on the ground or on props that scatters when units come near and returns when it is
 * calm again. Place a Blueprint child, set the meshes in Visuals and optionally PerchPoints (gravestones, tomb lids).
 * Crows can be killed by passing fire and explosions, and a player can order an attack on one (attack button, then
 * a click on the crow); they are never auto-targeted.
 * Drawn as instances (perched, flying VAT, dead); the actor only ticks while a crow is in the air or falling.
 */
UCLASS()
class RTS_SURVIVAL_API ACrowRoost : public AActor
{
	GENERATED_BODY()

public:
	ACrowRoost();

	virtual void Tick(float DeltaSeconds) override;
	virtual void OnConstruction(const FTransform& Transform) override;

	/** Replaces PerchPoints with these world locations (stored in actor space); for the map build script. */
	UFUNCTION(BlueprintCallable, Category="Crows")
	void SetPerchPointsFromWorldLocations(const TArray<FVector>& WorldLocations);

	/** Makes every sitting or returning crow flee from this location, as if a unit stood there. */
	UFUNCTION(BlueprintCallable, Category="Crows")
	void ScatterFrom(const FVector& ThreatLocation);

	UFUNCTION(BlueprintPure, Category="Crows")
	int32 GetLivingCrowCount() const;

	UFUNCTION(BlueprintPure, Category="Crows")
	int32 GetPerchedCrowCount() const;

	/** @return Living crows that are not sitting: waiting to take off, fleeing, circling or returning. */
	UFUNCTION(BlueprintPure, Category="Crows")
	int32 GetAirborneCrowCount() const;

	/**
	 * @brief Where the hit body of a crow is right now; tests aim at it.
	 * @param CrowIndex Index of the crow, 0..CrowCount-1.
	 * @param OutLocation Centre of the crow's hit sphere.
	 * @return False for a dead crow or a bad index.
	 */
	bool GetLivingCrowBodyLocation(int32 CrowIndex, FVector& OutLocation) const;

	/** @return True while the crow is in the air and moving (fleeing, circling or returning). */
	bool GetIsCrowFlying(int32 CrowIndex) const;

	const FCrowRoostSounds& GetSounds() const { return Sounds; }

	/** @return How many scatter sounds this roost has played since BeginPlay; tests use it. */
	int32 GetScatterSoundPlayCount() const { return M_ScatterSoundPlayCount; }

	/** @return Seconds since any roost in the world played a scatter sound; a large number when none has. */
	static float GetSecondsSinceWorldScatterSound(const UWorld* World);

	/**
	 * @brief Called by the crow's hit body: kills the crow and scares the rest of the roost.
	 * @param CrowIndex Crow whose body was hit.
	 * @param DamageEvent The hit; a blast event carries the epicentre the others flee from.
	 * @param DamageCauser Projectile or other causer; null for hitscan weapons.
	 */
	void OnCrowBodyDamaged(int32 CrowIndex, const FDamageEvent& DamageEvent, const AActor* DamageCauser);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Crows")
	TObjectPtr<USceneComponent> RoostRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Crows")
	TObjectPtr<UInstancedStaticMeshComponent> PerchedInstances;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Crows")
	TObjectPtr<UInstancedStaticMeshComponent> FlyingInstances;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Crows")
	TObjectPtr<UInstancedStaticMeshComponent> DeadInstances;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Crows", meta=(ClampMin="1", ClampMax="16"))
	int32 CrowCount = 5;

	// Crows without a perch point stand on the ground at a random spot within this radius of the actor.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Crows", meta=(ClampMin="0"))
	float GroundRadius = 300.f;

	// Actor-space feet locations; crow i sits on point i, used as given (no ground trace). Crows beyond the last
	// point stand on the ground.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Crows", meta=(MakeEditWidget="true"))
	TArray<FVector> PerchPoints;

	// Seed of the placement (ground spots, facing, size), so a placed roost always looks the same.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Crows")
	int32 Seed = 1337;

	// Radius of the sphere weapons have to hit to kill a crow (cm). Small on purpose.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Crows|Hit", meta=(ClampMin="5"))
	float HitRadius = 28.f;

	// Radius of the sphere the cursor has to hit to order an attack on a crow (cm); 0 = crows cannot be clicked.
	// Blocks the visibility channel, so keep it small: line-of-sight checks trace that channel too.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Crows|Hit", meta=(ClampMin="0"))
	float ClickRadius = 60.f;

	// Height of the hit sphere's centre above the feet of a sitting crow.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Crows|Hit", meta=(ClampMin="0"))
	float PerchedHitCentreHeight = 18.f;

	// On: explosions kill crows in their radius; the hit bodies are then "destructible" objects, which the cover
	// finder, AI trench planning and guard sweeps also see. Off: only direct hits kill and nothing else sees the bodies.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Crows|Hit")
	bool bKilledByAreaDamage = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Crows")
	FCrowRoostTriggerSettings TriggerSettings;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Crows")
	FCrowRoostFlightSettings FlightSettings;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Crows")
	FCrowRoostVisuals Visuals;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Crows")
	FCrowRoostSounds Sounds;

private:
	/** Recreates the crow states and all instances; used in the editor (preview) and on BeginPlay. */
	void BuildRoost();
	void BuildRoost_SetupInstancedMesh(UInstancedStaticMeshComponent* InstancedMesh, UStaticMesh* Mesh,
	                                   int32 NumCustomDataFloats) const;
	FCrowRoostCrow MakeCrow(FRandomStream& Random, int32 CrowIndex) const;

	void BeginPlay_SpawnHitProxies();
	void BeginPlay_StartUnitPolling();

	/** Timer: scatters the roost when a unit is near and sends the crows back once it has been calm long enough. */
	void PollForUnits();

	/**
	 * @brief Looks for a living soldier or vehicle of any player inside the trigger radius.
	 * @param OutUnitLocation Location of the first unit found.
	 * @return Whether a unit is inside the trigger radius.
	 */
	bool TryFindUnitInTriggerRadius(FVector& OutUnitLocation) const;

	void RequestReturn();

	/**
	 * @brief Plays one of the scatter sounds at the location, unless this roost or any roost in the world cawed too
	 * recently.
	 * @param WorldLocation Where the sound plays.
	 */
	void TryPlayScatterSound(const FVector& WorldLocation);

	/** @return Whether a listener is inside the attenuation range; true without attenuation or audio device. */
	bool GetIsScatterSoundAudible(const FVector& WorldLocation) const;

	/** Picks where and how fast the crow flees; the caller decides whether it first has to take off. */
	void PlanFlight(FCrowRoostCrow& Crow, const FVector& ThreatLocation) const;
	float GetFleeSeconds(const FCrowRoostCrow& Crow) const;
	void TakeOff(FCrowRoostCrow& Crow, int32 CrowIndex);
	void Land(FCrowRoostCrow& Crow, int32 CrowIndex);
	void KillCrow(int32 CrowIndex);

	void TickCrow(FCrowRoostCrow& Crow, int32 CrowIndex, float DeltaSeconds, float WorldTime);
	void TickWaitingForTakeOff(FCrowRoostCrow& Crow, int32 CrowIndex, float DeltaSeconds);
	void TickFleeing(FCrowRoostCrow& Crow, float DeltaSeconds, float WorldTime) const;
	void TickCircling(FCrowRoostCrow& Crow, float DeltaSeconds, float WorldTime) const;
	void TickReturning(FCrowRoostCrow& Crow, int32 CrowIndex, float DeltaSeconds, float WorldTime);
	void TickFalling(FCrowRoostCrow& Crow, int32 CrowIndex, float DeltaSeconds);

	/**
	 * @brief Turns the crow towards a point at a limited rate and moves it, which gives curved paths for free.
	 * @param Crow Crow to move.
	 * @param Target World point to fly to.
	 * @param TargetSpeed Speed the crow accelerates or brakes to.
	 * @param JinkScale 0..1 share of the jink settings to weave with.
	 * @param DeltaSeconds Frame time.
	 * @param WorldTime Game time, drives the weave.
	 */
	void SteerCrow(FCrowRoostCrow& Crow, const FVector& Target, float TargetSpeed, float JinkScale,
	               float DeltaSeconds, float WorldTime) const;

	FVector GetCirclingTarget(const FCrowRoostCrow& Crow) const;
	FVector GetReturnTarget(const FCrowRoostCrow& Crow) const;

	FTransform GetPerchedTransform(const FCrowRoostCrow& Crow) const;
	FTransform GetFlyingTransform(const FCrowRoostCrow& Crow) const;
	FTransform GetDeadTransform(const FCrowRoostCrow& Crow) const;
	FTransform GetHiddenTransform(const FCrowRoostCrow& Crow) const;
	FVector GetPerchedBodyLocation(const FCrowRoostCrow& Crow) const;

	/** Instances of an instanced mesh without a mesh do not exist; this skips them instead of reporting an error. */
	void SetInstanceTransform(UInstancedStaticMeshComponent* InstancedMesh, int32 CrowIndex,
	                          const FTransform& WorldTransform) const;

	float TraceGroundHeight(const FVector& WorldLocation, float FallbackHeight) const;

	static bool GetIsCrowDead(const FCrowRoostCrow& Crow);
	static bool GetIsCrowInFlight(const FCrowRoostCrow& Crow);

	bool GetIsValidPerchedInstances() const;
	bool GetIsValidFlyingInstances() const;
	bool GetIsValidDeadInstances() const;

	TArray<FCrowRoostCrow> M_Crows;

	// Reused every tick to avoid reallocating the batch update buffer.
	TArray<FTransform> M_FlyingTransforms;

	FTimerHandle M_PollTimer;

	// Game time of the last unit in range or hit on a crow; the calm time counts from here.
	float M_LastThreatSeconds = 0.f;

	// Set once the roost has been calm long enough; circling crows then head back one by one.
	bool bM_ReturnRequested = false;

	// Game time this roost last played a scatter sound; below zero = never.
	float M_LastSoundSeconds = -1.f;

	int32 M_ScatterSoundPlayCount = 0;
};
