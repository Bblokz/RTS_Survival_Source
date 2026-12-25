// Copyright (C) 2020-2025 Bas Blokzijl - All rights reserved.
#pragma once
#include "CoreMinimal.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventTypes.h"
#include "NiagaraSystem.h"
#include "Components/AudioComponent.h"
#include "Components/BoxComponent.h"
#include "GameFramework/DamageType.h"
#include "Sound/SoundAttenuation.h"
#include "TimerManager.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/Barrage/BarrageProjectileMover.h"
#include "Engine/DamageEvents.h"
#include "RTS_Survival/Weapons/Projectile/ProjectileVfxSettings/ProjectileVfxSettings.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/GameUI/Pooled_AnimatedVerticalText/Pooling/AnimatedTextWidgetPoolManager/AnimatedTextWidgetPoolManager.h"
#include "RTS_Survival/MasterObjects/ActorObjectsMaster.h"
#include "RTS_Survival/RTSComponents/ArmorComponent/Armor.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "RTS_Survival/Weapons/Projectile/RailRocketArc/RailRocketArcSolver.h"
#include "Sound/SoundCue.h"
#include "Sound/SoundBase.h"
#include "Projectile.generated.h"
enum class EProjectileNiagaraSystem : uint8;
struct FVehicleModuleDamageEvent;
struct FProjectilePoolSettings
{
	TWeakObjectPtr<ASmallArmsProjectileManager> ProjectileManager = nullptr;
	int32 ProjectileIndex = INDEX_NONE;
};
class ATankMaster;
class UArmorCalculation;
class UWallHoleDamageComponent;
class UAudioComponent;
class UPrimitiveComponent;
class UProjectileMovementComponent;
class UWeaponStateProjectile;
class URTSCameraShakeSubsystem;
struct FRocketWeaponSettings;
struct FVerticalRocketWeaponSettings;
struct FHomingMissileWeaponSettings;
USTRUCT()
struct FProjectileHomingMissileRuntimeState
{
	GENERATED_BODY()
	UPROPERTY()
	TWeakObjectPtr<AActor> M_Target;
	UPROPERTY()
	FHomingMissileWeaponSettings M_Settings;
	UPROPERTY()
	EHomingMissileMotionType M_MotionType = EHomingMissileMotionType::Spherical;
	UPROPERTY()
	FVector M_FallbackTargetLocation = FVector::ZeroVector;
	UPROPERTY()
	FVector M_BezierControlPoint = FVector::ZeroVector;
	UPROPERTY()
	FVector M_LaunchLocation = FVector::ZeroVector;
	UPROPERTY()
	float M_Speed = 0.0f;
	UPROPERTY()
	float M_ElapsedSeconds = 0.0f;
	UPROPERTY()
	float M_ExpectedFlightSeconds = 0.0f;
	UPROPERTY()
	float M_DirectHomingSwitchPathAlpha = 1.0f;
	UPROPERTY()
	bool bM_UseDirectHoming = false;
};
/**
 * Collision of the projectile works by performing async traces
 */
UCLASS(Blueprintable)
class AProjectile : public AActorObjectsMaster
{
	GENERATED_BODY()
public:
	/**
	 * @brief Capture the actual solution only once all host dispersion and trajectory work is complete.
	 * @param Kind Identifies the client flight path.
	 * @param Source Launcher when there is no weapon state.
	 * @param Variant Barrage ability identifier.
	 */
	void NetNoteLaunch(ERTSNetShellKind Kind, const AActor* Source = nullptr, uint8 Variant = 0);
	/**
	 * @brief Restore only the visual state of a pooled shot at render time.
	 * @param Launch Final host trajectory.
	 * @param LocalWeapon Local gun when the shot has one.
	 * @param Late Elapsed flight time.
	 */
	void NetCopy_Launch(const FRTSNetShellLaunch& Launch, UWeaponStateProjectile* LocalWeapon, float Late);
	void NetCopy_Impact(const FRTSNetShellImpact& Impact, float Late);
	void NetCopy_SetHitActor(AActor* Actor)
	{
		M_NetHitActor = Actor;
	}
private:
	UPROPERTY()
	TWeakObjectPtr<AActor> M_NetHitActor;
public:
	void NetCopy_Advance(float Seconds);
	bool NetCopy_HasEffects() const
	{
		return not M_ImpactVfx.IsEmpty();
	}
	void NetCopy_Home(AActor* Target, uint8 Motion);
	void NetCopy_Course(const FRTSNetShellLaunch& Launch, float Late);
	/**
	 * @brief Supply effects for shells that have no weapon state to play their impact.
	 * @param Data Calibre and fire settings.
	 * @param Vfx Surface effects and audio.
	 * @param Settings Trail selection.
	 */
	void NetCopy_Barrage(const FWeaponData& Data, const FWeaponVFX& Vfx, const FProjectileVfxSettings& Settings);
private:
	uint16 M_NetShot = 0;
	uint8 M_NetFlags = 0;
	// Guest: this shell flies an arc from the gun, so a splitter's one bursts where it ends.
	bool bM_NetMaySplit = false;
	void NetNoteCourse();
	/**
	 * @brief End or redirect the matching client flight before the host returns it to the pool.
	 * @param Result Resolved contact.
	 * @param Location Contact point.
	 * @param Rotation Outward Z axis.
	 * @param Surface Material selected by the trace.
	 * @param Actor Optional victim.
	 */
	void NetNoteHit(ERTSNetShellResult Result, const FVector& Location, const FRotator& Rotation,
	                ERTSSurfaceType Surface, const AActor* Actor);
	void NetNoteContact(ERTSNetShellResult Result, const FHitResult& Hit);
	void NetCopy_Feedback(const FRTSNetShellImpact& Impact);
	void NetCopy_GroundFire(const FRTSNetShellImpact& Impact, float Late);
public:
	// Sets default values for this actor's properties
	AProjectile(const FObjectInitializer& ObjectInitializer);
	void OverwriteGravityScale(const float NewGravityScale) const;
	void OnCreatedInPoolSetDormant();
	void InitProjectilePoolSettings(
		TWeakObjectPtr<ASmallArmsProjectileManager> Manager,
		const int32 Index);
	void SetCameraShakeSubsystem(URTSCameraShakeSubsystem* CameraShakeSubsystem);
	// Calibre of the weapon that fired this shell, in mm; wall chunk damage sizes its holes by it.
	int32 GetWeaponCalibre() const { return M_WeaponCalibre; }
	void SetupProjectileForNewLaunch(
		UWeaponStateProjectile* NewProjectileOwner,
		const ERTSDamageType DamageType,
		const float Range,
		const float Damage,
		const float ArmorPen,
		const float ArmorPenMaxRange,
		const uint32 ShrapnelParticles,
		const float ShrapnelRange,
		const float ShrapnelDamage,
		const float ShrapnelArmorPen,
		const int32 OwningPlayer,
		const TMap<ERTSSurfaceType, FRTSSurfaceImpactData>& ImpactSurfaceData,
		UNiagaraSystem* BounceEffect,
		USoundCue* BounceSound,
		const FVector& ImpactScale,
		const FVector& BounceScale,
		const float ProjectileSpeed,
		const FVector& LaunchLocation,
		const FRotator& LaunchRotation, USoundAttenuation* ImpactAttenuation,
		USoundConcurrency* ImpactConcurrency, const FProjectileVfxSettings& ProjectileVfxSettings,
		const EWeaponShellType
		ShellType, const TArray<AActor*>& ActorsToIgnore, const int32 WeaponCalibre,
		const bool bCanArmorOverPenetrate = false,
		const float PostPenArmorPenCarryOver = 0.0f,
		const float FloorArmorPenPercentageNeededAllowOverpen = 0.0f);
	/**
	 * @brief Launches a pooled projectile as a global barrage shell: one ballistic arc that plunges onto its aim point.
	 * @param WeaponData Shell damage data after barrage variation has been applied.
	 * @param WeaponVfx Impact and bounce effects used by the shell.
	 * @param ProjectileVfxSettings Niagara projectile settings used while in flight.
	 * @param Flight Start, velocity and gravity solved by BarrageShellFlight::Solve.
	 * @param OwningPlayer Player id used for collision filtering.
	 * @param ActorsToIgnore Actors excluded from projectile traces.
	 */
	void SetupBarrageProjectileForNewLaunch(
		const FWeaponData& WeaponData,
		const FWeaponVFX& WeaponVfx,
		const FProjectileVfxSettings& ProjectileVfxSettings,
		const FBarrageShellFlight& Flight,
		const int32 OwningPlayer,
		const TArray<AActor*>& ActorsToIgnore);
	/**
	 * @brief Launches the pooled projectile along an arced path using the provided arch settings.
	 * @param LaunchLocation Start of the trajectory.
	 * @param TargetLocation Desired impact location after accuracy deviation.
	 * @param ProjectileSpeed Base projectile speed fallback for straight flight.
	 * @param Range Range used for fallback timing when arc cannot be solved.
	 * @param ArchSettings Designer-facing settings controlling apex and curvature.
	 * @param DescentAttenuation Attenuation to reuse for descent audio.
	 * @param DescentConcurrency Concurrency to reuse for descent audio.
	 */
	void SetupArcedLaunch(const FVector& LaunchLocation,
	                      const FVector& TargetLocation,
	                      const float ProjectileSpeed,
	                      const float Range,
	                      const FArchProjectileSettings& ArchSettings,
	                      USoundAttenuation* DescentAttenuation,
	                      USoundConcurrency* DescentConcurrency);
	/**
	 * @brief Two-phase fallback: ascend to apex, then straighten toward the target.
	 * @param LaunchLocation Starting location for the fallback shot.
	 * @param TargetLocation Target location including accuracy deviation.
	 * @param SafeProjectileSpeed Speed used for both the ascent and straight segment.
	 * @param Range Range used for timing when no arc math is possible.
	 * @param ArchSettings Designer-facing arch settings for apex calculation.
	 */
	void LaunchStraightFallback(const FVector& LaunchLocation,
	                            const FVector& TargetLocation,
	                            const float SafeProjectileSpeed,
	                            const float Range,
	                            const FArchProjectileSettings& ArchSettings);
	/**
	 * @brief Launches a rocket with an initial swing segment followed by straight flight.
	 * @param LaunchLocation Start location of the rocket.
	 * @param TargetLocation Adjusted target location after accuracy deviation.
	 * @param ProjectileSpeed Base projectile speed before multipliers.
	 * @param RocketSettings Swing and straight movement tuning settings.
	 */
	void SetupRocketSwingLaunch(const FVector& LaunchLocation,
	                            const FVector& TargetLocation,
	                            const float ProjectileSpeed,
	                            const FRocketWeaponSettings& RocketSettings);
	void SetupVerticalRocketLaunch(const FVector& LaunchLocation,
	                               const FVector& ApexLocation,
	                               const FVector& TargetLocation,
	                               const float ProjectileSpeed,
	                               const FVerticalRocketWeaponSettings& VerticalRocketSettings);
	/**
	 * @brief Starts along the fire socket direction, then redirects once the configured height is reached.
	 * @param LaunchLocation World-space socket location.
	 * @param LaunchDirection World-space direction supplied by the fire socket.
	 * @param TargetLocation Accuracy-adjusted point used by the direct second stage.
	 * @param ProjectileSpeed Base speed before railway-stage multipliers.
	 * @param RailwayCannonSettings Designer settings for transition height and stage speeds.
	 */
	void SetupRailwayCannonLaunch(
		const FVector& LaunchLocation,
		const FVector& LaunchDirection,
		const FVector& TargetLocation,
		float ProjectileSpeed,
		const FRailwayCannonWeaponSettings& RailwayCannonSettings);
	/**
	 * @brief Runs the rocket straight along its rail without gravity, then flies a ballistic arc that leaves in the
	 * rail's direction and lands on the target; uses SetupArcedLaunch from the rail exit when no such arc exists.
	 * @param LaunchLocation World-space launch socket location.
	 * @param RailForward World-space forward axis of the launch socket (the rail).
	 * @param TargetLocation Accuracy-deviated and scattered impact point.
	 * @param ProjectileSpeed Shell-adjusted projectile speed that the rail and arc multipliers scale.
	 * @param RailRocketSettings Rail length and speed, arc elevation limits, gravity scale and salvo jitter.
	 */
	void SetupRailRocketLaunch(
		const FVector& LaunchLocation,
		const FVector& RailForward,
		const FVector& TargetLocation,
		const float ProjectileSpeed,
		const FRailRocketWeaponSettings& RailRocketSettings);
	/**
	 * @brief Starts actor-target homing after the pooled projectile was initialized with normal damage data.
	 * @param LaunchLocation Initial missile location from the selected rocket socket.
	 * @param TargetActor Actor to chase; fallback location is used if the actor is invalid or destroyed.
	 * @param FallbackTargetLocation Last known/aimed location used when no live actor target is available.
	 * @param ProjectileSpeed Base speed from shell-adjusted weapon data before homing multipliers.
	 * @param HomingSettings Designer tuning for update cadence, turn blend, and possible motion profiles.
	 */
	void SetupHomingMissileLaunch(const FVector& LaunchLocation,
	                              AActor* TargetActor,
	                              const FVector& FallbackTargetLocation,
	                              float ProjectileSpeed,
	                              const FHomingMissileWeaponSettings& HomingSettings);
	// Called by abilities using attach rockets to change the mesh on the rocket VFX.
	void SetupAttachedRocketMesh(UStaticMesh* RocketMesh);
	/**
	 * @brief Gives a launch without a weapon state (attached rockets) lingering ground fire on impact.
	 * Call after SetupProjectileForNewLaunch, which resets the ground fire to the owner weapon's (off without owner).
	 * @param GroundFireSettings Burning ground to leave; disabled settings turn it off.
	 */
	void SetGroundFireForLaunch(const FRTSGroundFireSettings& GroundFireSettings);
	// can be called AFTER SetupProjectileForNewLaunch to accelerate the projetile.
	void ApplyAccelerationFactor(const float Factor, const bool bUseGravityTArch, const float LowestZValue);
	void SetupTraceChannel(int NewOwningPlayer);
	// Player that fired this projectile (collision filtering, friendly fire on walls).
	int32 GetOwningPlayer() const { return M_OwningPlayer; }
	void HandleTimedExplosion();
	// Forces the projectile back into its dormant pooled state immediately.
	void SetProjectileDormant();
	// What the tank shell trail batcher needs to draw this shell in flight.
	bool GetIsDrawnByTankShellTrailBatcher() const { return bM_IsDrawnByTankShellTrailBatcher; }
	const FProjectileVfxSettings& GetProjectileVfxSettings() const { return M_ProjectileVfxSettings; }
	const FVector& GetLaunchLocation() const { return M_ProjectileSpawn; }
	// Changes on every launch, so a reused pooled projectile is told apart from its previous flight.
	uint32 GetLaunchSerial() const { return M_ModuleShotActivationId; }
	/**
	 * @brief Realistic vehicle balance: a big shell that crushes the armor destroys the vehicle in one hit.
	 * @param PenAtImpact Armor pen left when the shell hits.
	 * @param EffectiveArmor Plate armor after the impact angle.
	 * @param ShellDamage Full damage of the shell, before side and rear multipliers.
	 * @param TargetMaxHealth Max health of the vehicle hit.
	 * @return Whether this hit overmatches (see OvermatchPenToEffectiveArmorRatio in DeveloperSettings.h).
	 */
	static bool GetIsArmorOvermatched(float PenAtImpact, float EffectiveArmor, float ShellDamage, float TargetMaxHealth);
protected:
	// Called when the game starts or when spawned
	virtual void BeginPlay() override;
	// Invalidates the async timer.
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void BeginDestroy() override;
	// A pooled shell that drops below the kill height goes back to the pool; the engine default would destroy it
	// and leave its pool slot active forever.
	virtual void FellOutOfWorld(const UDamageType& DamageType) override;
	// Obtains reference to the projectile movement component.
	virtual void PostInitializeComponents() override;
	/**
	 * @brief Uses a lerp with factor of distance travelled / range to find the armor pen at the current distance. 
	 * @return The armor penetration depending on the distance this projectile travelled.
	 */
	float GetArmorPenAtRange();
	/** @param DamageMlt Multiplier for damage mainly used for when projectiles did not fully penetrate; usually set to 1.0f */
	void OnHitActor(
		AActor* HitActor,
		const FVector& HitLocation, const FRotator& HitRotation, const ERTSSurfaceType HitSurface,
		const float DamageMlt, const FVehicleModuleDamageEvent* ModuleDamageEvent = nullptr);
	virtual void DamageActorWithShrapnel(AActor* HitActor);
	void ApplyRadixiteDamageBehaviour(AActor* HitActor);
	float GetRadixiteDamageDurationSeconds() const;
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "VFX")
	TMap<EProjectileNiagaraSystem, UNiagaraSystem*> ProjectileNiagaraSystems;
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "VFX")
	FString NiagaraShellColorName = TEXT("ShellColor");
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "VFX")
	FString NiagaraShellWidthName = TEXT("ShellWidth");
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "VFX")
	TMap<EWeaponShellType, FLinearColor> ShellColorMap;
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "VFX")
	FLinearColor AAShellColor = FLinearColor(0.0f, 0.0f, 1.0f, 1.0f);
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "VFX")
	FString NiagaraRocketMeshName = TEXT("RocketMesh");
public:
	/** @return The weapon that has fired this shell, or null. */
	const UWeaponStateProjectile* GetFiringWeapon() const { return M_ProjectileOwner; }
private:
	UPROPERTY()
	UWeaponStateProjectile* M_ProjectileOwner;
	UPROPERTY()
	TWeakObjectPtr<UAnimatedTextWidgetPoolManager> M_AnimatedTextWidgetPoolManager;
	bool GetIsValidWidgetPoolManager() const;
	void PostInit_SetupWidgetPoolManager();

	UPROPERTY()
	int32 M_WeaponCalibre = 0;

	// Ground fire of the weapon that fired this launch; reset on every launch because projectiles are pooled.
	FRTSGroundFireSettings M_GroundFireSettings;
	// One ground fire per launch, also when the projectile overpenetrates and explodes more than once.
	bool bM_HasRequestedGroundFire = false;

	/**
	 * @brief Ask the fire subsystem to burn the ground under the impact when the weapon is incendiary.
	 * @param ImpactLocation Where the projectile exploded.
	 * @param HitSurface Surface hit; an Air burst that finds no ground below does not burn.
	 */
	void TryRequestGroundFire(const FVector& ImpactLocation, ERTSSurfaceType HitSurface);
	void ResetGroundFireForLaunch(const FRTSGroundFireSettings& GroundFireSettings);

	// Per-weapon radixite damage over time of the weapon that fired this launch (FWeaponData::RadixiteDot*);
	// both 0 = the calibre-based default. Reset on every launch because projectiles are pooled.
	float M_RadixiteDotTotalDamage = 0.f;
	float M_RadixiteDotDurationSeconds = 0.f;
	void ResetRadixiteDotForLaunch(const float RadixiteDotTotalDamage, const float RadixiteDotDurationSeconds);

	// FWeaponData::BrittleTargetDamageMlt of the weapon that fired this launch; set on every launch (pooled).
	float M_BrittleTargetDamageMlt = 1.f;

	// Molten metal of the weapon that fired this launch; reset on every launch because projectiles are pooled.
	FMoltenMetalSettings M_MoltenMetal;
	void ResetMoltenMetalForLaunch(const FMoltenMetalSettings& MoltenMetalSettings);
	void ApplyMoltenMetal(AActor* HitActor) const;

	// Begin Projectile Pool Settings

	// The manager and index of this projectile in the pool.
	FProjectilePoolSettings M_ProjectilePoolSettings;

	UPROPERTY()
	TWeakObjectPtr<URTSCameraShakeSubsystem> M_CameraShakeSubsystem;
	bool GetIsValidCameraShakeSubsystem() const;

	// Called when the projectile has finished its job for the current projectile owner.
	void OnProjectileDormant();

	void OnRestartProjectile(const FVector& NewLocation, const FRotator& LaunchRotation, const float ProjectileSpeed);

	bool GetIsValidProjectileManager() const;

	// End Projectile Pool Settings

	void OnNewDamageType(const ERTSDamageType DamageType);

	UPROPERTY()
	EWeaponShellType M_ShellType = EWeaponShellType::Shell_None;

	UPROPERTY()
	int32 M_OwningPlayer = 0;

	UPROPERTY()
	ERTSDamageType M_RTSDamageType;

	UPROPERTY()
	FVector M_ProjectileSpawn;

	UPROPERTY()
	TArray<AActor*> M_ActorsToIgnore;

	// Ignore the entire struck vehicle for this launch, including child actors such as turrets.
	UPROPERTY()
	TArray<TWeakObjectPtr<AActor>> M_BouncedActorsToIgnore;

	UPROPERTY()
	TArray<TWeakObjectPtr<UPrimitiveComponent>> M_ComponentsToIgnore;

	UPROPERTY()
	float M_Range = 0;

	UPROPERTY()
	float M_FullDamage = 0;

	UPROPERTY()
	float M_ArmorPen = 0;

	UPROPERTY()
	float M_ArmorPenAtMaxRange = 0;

	UPROPERTY()
	float M_PostPenArmorPenCarryOver = 0.0f;

	UPROPERTY()
	float M_FloorArmorPenPercentageNeededAllowOverpen = 0.0f;

	UPROPERTY()
	bool bM_CanArmorOverPenetrate = false;

	// AP-type shells punch through opted-in walls when their own hole goes through (WallChunkDamage.md).
	bool bM_CanPunchThroughWalls = false;

	// What the weapon shot at: a wall that is the target is always struck, never passed through an opening.
	TWeakObjectPtr<AActor> M_LaunchTargetActor;

	UPROPERTY()
	FPointDamageEvent M_DamageEvent;

	UPROPERTY()
	TSubclassOf<UDamageType> M_UDamageType;

	UPROPERTY()
	uint32 M_ShrapnelParticles = 0;

	UPROPERTY()
	float M_ShrapnelRange = 0;

	UPROPERTY()
	float M_ShrapnelDamage = 0;

	UPROPERTY()
	float M_ShrapnelArmorPen = 0;

	// Splash damage multiplier on infantry, taken from the firing weapon's data at launch.
	float M_ShrapnelVsInfantryMlt = 1.f;

	UPROPERTY()
	TMap<ERTSSurfaceType, FRTSSurfaceImpactData> M_ImpactVfx;

	UPROPERTY()
	UNiagaraSystem* M_BounceVfx = nullptr;

	UPROPERTY()
	USoundCue* M_BounceSound = nullptr;

	UPROPERTY()
	FVector M_ImpactScale = FVector(1, 1, 1);

	UPROPERTY()
	FVector M_BounceScale = FVector(1, 1, 1);

	UPROPERTY()
	USoundAttenuation* M_ImpactAttenuation = nullptr;

	UPROPERTY()
	USoundConcurrency* M_ImpactConcurrency = nullptr;

	/**
	 * @brief Performs an async line trace on the channel set accoording to the owning player.
	 * The line trace interval can be found in developer settings.
	 * We make use of the delta time passed (calculated in tick)
	 */
	void PerformAsyncLineTrace();
	/**
	 * @brief Keeps both projectile trace shapes on the same collision filters and stale-callback protection.
	 * @param World World receiving the collision query.
	 * @param StartLocation Beginning of the sampled flight segment.
	 * @param EndLocation End of the segment including forward padding.
	 */
	void DispatchAsyncProjectileTrace(UWorld* World, const FVector& StartLocation, const FVector& EndLocation);
	FCollisionQueryParams BuildProjectileTraceParams() const;
	void ResetAsyncTraceState();
	void IgnoreActorAfterBounce(AActor* HitActor);

	void StartFlightTimers(const float ExpectedFlightTime);

	/**
	* @brief The callback function for the async trace.
	* Calculates armor pen values and handles the hit actor.
	*/
	void OnAsyncTraceComplete(const FTraceHandle& TraceHandle, FTraceDatum& TraceDatum, const int32 TraceRequestId);

	void PlayDescentSound(USoundBase* DescentSound,
	                      USoundAttenuation* DescentAttenuation,
	                      USoundConcurrency* DescentConcurrency);

	/**
	 * @brief Stops any active descent audio and cleans up its component.
	 */
	void StopDescentSound();

	/**
	 * @brief Computes the apex height based on designer settings while preserving target accuracy.
	 * @param LaunchLocation Starting location.
	 * @param TargetLocation Adjusted target location.
	 * @param HorizontalDistance XY distance between launch and target.
	 * @param ArchSettings Designer tuning values.
	 * @return Apex height in world units.
	 */
	float CalculateDesiredApexHeight(const FVector& LaunchLocation,
	                                 const FVector& TargetLocation,
	                                 const float HorizontalDistance,
	                                 const FArchProjectileSettings& ArchSettings) const;

	/**
	 * @brief Lifts the apex of an arc that would fly into a wall or building until it clears, for weapons that opt in
	 * with bRaiseArcOverObstacles; capped at an 80 degree lob, after which it fires anyway.
	 * @param LaunchLocation Start of the trajectory.
	 * @param TargetLocation Accuracy-deviated impact location.
	 * @param ArchSettings The weapon's arch settings.
	 * @return The settings with ApexHeightOffset raised as far as needed (unchanged when the path is clear).
	 */
	FArchProjectileSettings RaiseArcOverObstacles(const FVector& LaunchLocation,
	                                              const FVector& TargetLocation,
	                                              const FArchProjectileSettings& ArchSettings);

	// Counts the clearance outcome for the field kit tests (map test builds only).
	static void RecordArcClearance(bool bBlockedAtDefaultApex, bool bStillBlocked, const FString& Blocker);

	/**
	 * @brief Applies curvature multiplier while clamping to safe values.
	 * @param BaseVerticalVelocity Velocity derived from apex height.
	 * @param CurvatureVerticalVelocityMultiplier Designer curvature control.
	 * @return Adjusted vertical launch velocity.
	 */
	float ApplyCurvatureToVerticalVelocity(const float BaseVerticalVelocity,
	                                       const float CurvatureVerticalVelocityMultiplier) const;

	/**
	 * @brief Starts the timer for the descent audio so it finishes at impact.
	 * @param TimeToTarget Calculated flight time for the arc.
	 * @param ArchSettings Designer settings containing the descent sound.
	 * @param DescentAttenuation Attenuation to reuse for the descent sound.
	 * @param DescentConcurrency Concurrency to reuse for the descent sound.
	 */
	void ScheduleDescentSound(const float TimeToTarget,
	                          const FArchProjectileSettings& ArchSettings,
	                          USoundAttenuation* DescentAttenuation,
	                          USoundConcurrency* DescentConcurrency);

	/**
	 * @brief Solves arc parameters for the primary arced launch.
	 * @param LaunchLocation Starting point of the projectile.
	 * @param TargetLocation Final target after accuracy deviation.
	 * @param ArchSettings Designer settings for apex planning.
	 * @param OutLaunchVelocity Calculated initial velocity.
	 * @param OutApexLocation Apex world location based on the solution.
	 * @param OutTimeToTarget Time to impact using the arc.
	 * @param OutHorizontalDirection Horizontal direction toward the target.
	 * @param OutGravity Magnitude of gravity used in the calculation.
	 * @return True when a valid arc exists, false when fallback is needed.
	 */
	bool CalculateArcedLaunchParameters(const FVector& LaunchLocation,
	                                    const FVector& TargetLocation,
	                                    const FArchProjectileSettings& ArchSettings,
	                                    FVector& OutLaunchVelocity,
	                                    FVector& OutApexLocation,
	                                    float& OutTimeToTarget,
	                                    FVector& OutHorizontalDirection,
	                                    float& OutGravity);

	void TransitionArcFallbackToStraight(const FVector TargetLocation, const float SafeProjectileSpeed);

	void TransitionRocketSwingToStraight(const FVector& TargetLocation, const float StraightSpeed);
	void ScheduleRocketSwingTransition(const FVector& TargetLocation, const float StraightSpeed, const float CurveTime);

	/**
	 * @brief Schedules both vertical-rocket transitions up front to avoid changing timer handles from a timer callback.
	 * @param TargetLocation Final target after accuracy deviation.
	 * @param Stage2ArcDistanceSetting Horizontal distance used to bend the second stage.
	 * @param Stage2ArcHeightOffset Vertical offset used to bend the second stage.
	 * @param Stage2ArcSpeed Speed used while curving away from the apex.
	 * @param Stage2StraightSpeed Speed used by the final straight approach.
	 * @param Stage1Time Delay before leaving the vertical launch stage.
	 * @param Stage2ArcTime Delay between the curved second stage and final straight approach.
	 */
	void ScheduleVerticalRocketTransitions(const FVector& TargetLocation,
	                                       const float Stage2ArcDistanceSetting,
	                                       const FVector& Stage2ArcHeightOffset,
	                                       const float Stage2ArcSpeed,
	                                       const float Stage2StraightSpeed,
	                                       const float Stage1Time,
	                                       const float Stage2ArcTime);

	void TransitionRailwayCannonToTarget(const FVector& TargetLocation, float DirectStageSpeed);
	void ScheduleRailwayCannonTransition(
		const FVector& TargetLocation,
		float DirectStageSpeed,
		float LaunchStageTime);

	/**
	 * @brief Rolls this rocket's salvo jitter and wobble once, so the predicted and the rail-exit solve agree.
	 * @param RailExitLocation Predicted end of the rail stage.
	 * @param RailDirection Normalized rail (launch socket forward) direction.
	 * @param TargetLocation Impact point the arc must land on.
	 * @param ProjectileSpeed Shell-adjusted projectile speed used for the arc speed cap.
	 * @param RailSpeed Rail stage speed; the arc never flies slower.
	 * @param RailRocketSettings Designer limits and jitter ranges.
	 * @return The solve request for FRailRocketArcSolver::SolveFreeFlight.
	 */
	FRailRocketArcRequest BuildRailRocketArcRequest(
		const FVector& RailExitLocation,
		const FVector& RailDirection,
		const FVector& TargetLocation,
		const float ProjectileSpeed,
		const float RailSpeed,
		const FRailRocketWeaponSettings& RailRocketSettings) const;

	void ScheduleRailRocketFreeFlight(const FRailRocketArcRequest& ArcRequest, const float ProjectileSpeed,
	                                  const float RailTime);

	/**
	 * @brief Re-solves the arc from where the rocket actually left the rail and re-times the explosion to land on
	 * the target; falls back to SetupArcedLaunch when no arc at the rail's elevation exists.
	 * @param ArcRequest Solve request with the rolled jitter; its rail exit is replaced by the current location.
	 * @param ProjectileSpeed Shell-adjusted projectile speed for the fallback launch.
	 */
	void TransitionRailRocketToFreeFlight(FRailRocketArcRequest ArcRequest, const float ProjectileSpeed);
	void DebugDrawRailRocketFreeFlight(const FRailRocketArcRequest& ArcRequest,
	                                   const FRailRocketFreeFlightSolution& FreeFlight) const;
	/**
	 * @brief Applies the second-stage arc, or immediately uses the final approach if no safe arc exists.
	 * @param TargetLocation Final target after accuracy deviation.
	 * @param Stage2ArcDistanceSetting Horizontal distance used to bend the second stage.
	 * @param Stage2ArcHeightOffset Vertical offset used to bend the second stage.
	 * @param Stage2ArcSpeed Speed used while curving away from the apex.
	 * @param Stage2StraightSpeed Speed used by the final straight approach.
	 * @param Stage2ArcTime Duration of the curved second stage.
	 */
	void TransitionVerticalRocketToArcOrStraight(const FVector& TargetLocation,
	                                             const float Stage2ArcDistanceSetting,
	                                             const FVector& Stage2ArcHeightOffset,
	                                             const float Stage2ArcSpeed,
	                                             const float Stage2StraightSpeed,
	                                             const float Stage2ArcTime);
	void TransitionVerticalRocketToStraight(const FVector& TargetLocation, const float Stage2StraightSpeed);
	/**
	 * @brief Copies barrage data into pooled projectile state before movement starts.
	 * @param WeaponData Damage values already adjusted for barrage variation.
	 * @param WeaponVfx Effects kept alive through UPROPERTY projectile members.
	 * @param ActorsToIgnore Snapshot of trace ignores for this launch.
	 * @param OwningPlayer Player id used by collision channel setup.
	 */
	void ApplyBarrageProjectileLaunchData(
		const FWeaponData& WeaponData,
		const FWeaponVFX& WeaponVfx,
		const TArray<AActor*>& ActorsToIgnore,
		const int32 OwningPlayer);
	/**
	 * @brief Spawns launch-only effects without storing raw component pointers.
	 * @param WeaponVfx Designer VFX settings whose assets are GC-visible through caller data.
	 * @param LaunchLocation World-space effect location.
	 * @param LaunchRotation Direction used by one-shot launch VFX.
	 */
	void SpawnBarrageLaunchEffects(
		const FWeaponVFX& WeaponVfx,
		const FVector& LaunchLocation,
		const FRotator& LaunchRotation) const;
	void UpdateHomingMissileCourse();
	void PrepareDirectHomingSwitchThreshold();
	void TrySwitchHomingMissileToDirectHoming(const FVector& TargetLocation);
	bool GetCanHomingMissileSwitchToDirectHoming() const;
	bool GetIsHomingMissileTooFarOff(const FVector& TargetLocation) const;
	FVector BuildHomingMissileDesiredDirection(const FVector& TargetLocation) const;
	FVector BuildBezierHomingDesiredDirection(const FVector& TargetLocation) const;
	float GetHomingMissileTimerIntervalSeconds() const;

	/**
	 * @brief Straight-line fallback when no arcing parameters can be computed.
	 * @param LaunchLocation Spawn location for the projectile.
	 * @param LaunchToTarget Vector pointing from launch to target.
	 * @param SafeProjectileSpeed Projectile speed used for timing.
	 * @param Range Range used for the timed explosion.
	 */
	void LaunchStraightFallbackDirect(const FVector& LaunchLocation,
	                                  const FVector& LaunchToTarget,
	                                  const float SafeProjectileSpeed,
	                                  const float Range);
	/**
	 * @brief Executes the two-phase fallback: initial ascent then straight line.
	 * @param LaunchLocation Starting point of the projectile.
	 * @param TargetLocation Final target after accuracy deviation.
	 * @param LaunchToTarget Vector from launch to target for rotations.
	 * @param FlatDelta Horizontal delta between launch and target.
	 * @param SafeProjectileSpeed Speed budget for both phases.
	 * @param Range Weapon range for timers.
	 * @param Gravity Magnitude of world gravity for calculations.
	 * @param ArchSettings Designer settings for apex planning.
	 */
	void LaunchStraightFallbackStartAscent(const FVector& LaunchLocation,
	                                       const FVector& TargetLocation,
	                                       const FVector& LaunchToTarget,
	                                       const FVector& FlatDelta,
	                                       const float SafeProjectileSpeed,
	                                       const float Range,
	                                       const float Gravity,
	                                       const FArchProjectileSettings& ArchSettings);
	/**
	 * @brief Calculates ascent, apex, and straight-line handover for fallback arcs.
	 * @param LaunchLocation Starting point of the projectile.
	 * @param TargetLocation Final target after accuracy deviation.
	 * @param LaunchToTarget Vector from launch to target for rotations.
	 * @param FlatDelta Horizontal delta between launch and target.
	 * @param SafeProjectileSpeed Speed budget for both phases.
	 * @param Range Weapon range for timers.
	 * @param Gravity Magnitude of world gravity for calculations.
	 * @param ArchSettings Designer settings for apex planning.
	 * @param OutLaunchVelocity Calculated initial velocity for the ascent phase.
	 * @param OutApexLocation World location of the apex.
	 * @param OutTimeToApex Time to reach the apex.
	 * @param OutTotalFlightTime Total time until impact using straight descent.
	 * @return True when valid parameters were built; false triggers straight fallback.
	 */
	bool CalculateFallbackArcParameters(const FVector& LaunchLocation,
	                                    const FVector& TargetLocation,
	                                    const FVector& LaunchToTarget,
	                                    const FVector& FlatDelta,
	                                    const float SafeProjectileSpeed,
	                                    const float Range,
	                                    const float Gravity,
	                                    const FArchProjectileSettings& ArchSettings,
	                                    FVector& OutLaunchVelocity,
	                                    FVector& OutApexLocation,
	                                    float& OutTimeToApex,
	                                    float& OutTotalFlightTime);

	/**
	 * @brief Calculates the angle between the projectile's velocity vector and the surface normal at the point of impact.
 *
 * This angle is essential for determining the interaction between the projectile and the impacted surface.
 * It influences factors such as armor penetration effectiveness and whether the projectile should bounce
 * or be absorbed based on the geometry of the collision.
 *
 * @param Velocity The current velocity vector of the projectile, representing its direction and speed.
 * @param ImpactNormal The normal vector of the surface at the collision point, indicating the orientation of the surface.
 * @return The calculated impact angle in degrees, representing the deviation between the projectile's path and the surface.
 */
	float CalculateImpactAngle(const FVector& Velocity, const FVector& ImpactNormal) const;

	/**
	 * @brief Manages the behavior of the projectile upon colliding with a surface, including reflection and state updates.
	 *
	 * When a projectile hits a surface that allows it to bounce, this function calculates the new trajectory by
	 * reflecting the velocity vector based on the impact normal. It also updates the projectile's state, such as
	 * reducing its armor penetration capability and decrementing the remaining number of allowable bounces.
	 * Additionally, it spawns visual and audio effects to indicate the bounce event.
	 *
	 * @param HitResult The result of the collision trace containing details about the impact, including location and normal.
	 * @param HitActor
	 * @param HitRotation
	 * @param ModuleDamageEvent Vehicle module event of this non-penetrating impact; resolved once, may be null.
	 * @return Returns true if the projectile successfully bounces and continues its lifecycle; otherwise, returns false.
	 */
	void HandleProjectileBounce(const FHitResult& HitResult, const EArmorPlate PlateHit, AActor* HitActor,
	                            const FRotator& HitRotation, const FVehicleModuleDamageEvent* ModuleDamageEvent = nullptr);

	/**
	 * @brief Processes the event when the projectile successfully hits an actor and ensures cleanup of associated timers.
	 *
	 * This function is invoked when the projectile impacts an actor that it should affect, such as dealing damage or triggering
	 * specific gameplay mechanics. It handles the necessary interactions with the hit actor and ensures that any ongoing
	 * trace timers are cleared to prevent further unnecessary processing.
	 *
	 * @param HitResult The result of the collision trace containing information about the impacted actor and the point of contact.
	 * @param HitActor
	 * @param HitLocation
	 * @param HitRotation
	 * @param DamageMlt
	 */
	void HandleHitActorAndClearTimer(AActor* HitActor, const FVector& HitLocation, const ERTSSurfaceType HitSurface,
	                                 const FRotator& HitRotation, const float DamageMlt,
	                                 const FVehicleModuleDamageEvent* ModuleDamageEvent = nullptr);

	/**
	 * @brief Shells through walls: any shell flies through an opening that already goes through an opted-in wall; an
	 * AP-type shell damages the wall first and flies on when the hole it cut goes through.
	 * @param HitResult Trace hit on an actor without armour.
	 * @param SurfaceType Surface of the hit, for the impact effect.
	 * @return True when the hit is handled: the shell flew on, or it damaged the wall and exploded.
	 */
	bool TryPassThroughWall(const FHitResult& HitResult, const ERTSSurfaceType SurfaceType);
	/**
	 * @brief Bursts the shell on the earth heaped against a hostile or unowned trench when it flew into it before it hit
	 * anything else. The bank has no collision, so the trace flies through it; see FieldTrenchEarthBank.
	 * @param TraceDatum The finished stretch of flight.
	 * @return True when the shell burst.
	 */
	bool TryBurstInTrenchBank(const FTraceDatum& TraceDatum);
	/** @return The struck mesh's hole component when it lets shells through; else the actor's only such component. */
	static UWallHoleDamageComponent* FindPassThroughWall(const FHitResult& HitResult);
	// Keeps flying: the wall's collision is ignored and the next trace starts where the shell struck it.
	void ContinueThroughWall(const FHitResult& HitResult);
	static bool GetIsWallPunchingShell(const EWeaponShellType ShellType);

	/**
	 * @brief Initiates and displays an explosion effect at the specified location upon projectile impact.
	 *
	 * This function is responsible for spawning visual and auditory explosion effects to provide feedback to the player
	 * and enhance the visual fidelity of the game. The explosion may include particle systems, sound cues, and other
	 * related effects that signify the destructive impact of the projectile.
	 *
	 * @param Location The world-space coordinates where the explosion effect should be spawned, typically the point of impact.
	 * @param HitRotation
	 * @param HitSurface
	 * @param HitActor
	 */
	void SpawnExplosionHandleAOE(const FVector& Location, const FRotator& HitRotation, const ERTSSurfaceType HitSurface, AActor* HitActor);

	/**
	 * @brief Creates and displays a bounce effect at the given location with the specified directional orientation.
	 *
	 * When a projectile bounces off a surface, this function generates the appropriate visual and audio effects to represent
	 * the bounce event. It ensures that the bounce direction aligns with the reflected trajectory, enhancing the realism
	 * and responsiveness of the projectile's behavior.
	 *
	 * @param Location The world-space coordinates where the bounce effect should be spawned, typically the point of impact.
	 * @param BounceDirection The rotational orientation that dictates the direction and alignment of the bounce effect, based on the reflection.
	 */
	void SpawnBounce(const FVector& Location, const FRotator& BounceDirection) const;

	void OnHitArmorCalcComponent(UArmorCalculation* ArmorCalculation, const FHitResult& HitResult, AActor* HitActor);

	/**
	 * @brief Stops shield-absorbed rounds without routing them into armor, while pass-through rounds continue tracing.
	 * @param ArmorCalculation Armor component linked to the tank's optional shield.
	 * @param HitResult Trace hit used to verify that the shield mesh itself was struck.
	 * @return True when the hit was a shield interaction and normal hit processing must stop for this trace.
	 */
	bool HandleShieldHit(UArmorCalculation* ArmorCalculation, const FHitResult& HitResult);
	void SpawnShieldAbsorbedImpact(const FVector& Location, const FRotator& ImpactRotation) const;
	FORCEINLINE void ArmorCalc_KineticProjectile(UArmorCalculation* ArmorCalculation, const FHitResult& HitResult,
	                                             AActor* HitActor);
	FORCEINLINE void ArmorCalc_FireProjectile(UArmorCalculation* ArmorCalculation, const FHitResult& HitResult,
	                                          AActor* HitActor);
	bool GetCanArmorOverPenetrate(const float EffectiveArmor, const float AdjustedArmorPen) const;

	/**
	 * @brief Lets charged side plates (KV-5 "Kontur") break up a HEAT jet that is about to penetrate.
	 * @param ArmorCalculation Armor of the vehicle; links to its electric armor, if it has any.
	 * @param PlateHit The plate the shell went through.
	 * @param HitLocation World location of the impact.
	 * @return Damage multiplier of the broken jet; 1 when no charge was spent.
	 */
	float GetElectricArmorDamageMlt(const UArmorCalculation& ArmorCalculation, EArmorPlate PlateHit,
	                                const FVector& HitLocation) const;

	/**
	 * @brief Damage multiplier for a kinetic penetration: side and rear plates take more. With the realistic vehicle
	 * balance an overmatching hit, or a flanking hit that detonates the ammunition, makes this hit lethal.
	 * @param HitActor The penetrated actor; only tanks can be overmatched or detonate.
	 * @param PlateHit The plate the shell went through.
	 * @param PenAtImpact Armor pen left when the shell hit.
	 * @param EffectiveArmor Plate armor after the impact angle.
	 * @param bOutAmmoDetonation Retains the result of the host roll for replay.
	 * @param bOutArmorDestroyed Set when the hit overmatched the armor, so the caller shows the armor destroyed text.
	 * @return The multiplier to apply to the full damage of this hit.
	 */
	float GetKineticPenDamageMlt(AActor* HitActor, EArmorPlate PlateHit, float PenAtImpact, float EffectiveArmor,
	                             bool& bOutArmorDestroyed, bool& bOutAmmoDetonation) const;

	/**
	 * @brief Picks how an overmatched tank dies: front hits mix the regular death, an ammo detonation and a fuel
	 * explosion so several kills in a row look different; side and rear hits play the regular death.
	 * @param Tank The overmatched tank.
	 * @param PlateSide Side of the tank the shell went through.
	 * @return Whether an ammunition explosion actually started.
	 */
	static bool StartOvermatchDeath(ATankMaster& Tank, EArmorPlateDamageType PlateSide);
	float GetLethalDamageMlt(const ATankMaster& Tank, float DamageMlt) const;

	/**
	 * @brief Builds the module damage event of a kinetic armor hit so module damage resolves exactly once per impact.
	 * @param ArmorCalculation Armor component that resolved the hit.
	 * @param HitResult Impact on the registered armor mesh.
	 * @param PlateHit Resolved plate.
	 * @param PlateRegistrationId Stable plate registration used for module routing.
	 * @param EffectiveArmor Effective armor of the impact.
	 * @param bPenetrated Existing penetration result.
	 * @param bOverpenetrating Whether the round continues through the victim.
	 * @return Event passed to TakeDamage, or applied directly when the round bounces.
	 */
	FVehicleModuleDamageEvent MakeKineticModuleDamageEvent(UArmorCalculation* ArmorCalculation, const FHitResult& HitResult,
	                                                       EArmorPlate PlateHit, int32 PlateRegistrationId,
	                                                       float EffectiveArmor, bool bPenetrated, bool bOverpenetrating);
	void OnOverPenetratingArmorHit(AActor* HitActor, const FHitResult& HitResult, const ERTSSurfaceType HitSurface,
	                               const FRotator& HitRotation, const float DamageMlt,
	                               const FVehicleModuleDamageEvent* ModuleDamageEvent);

	/** @brief Only notifies if the owning player is 1. */
	void ProjectileHitPropagateNotification(const bool bBounced);


	UPROPERTY()
	TObjectPtr<UProjectileMovementComponent> M_ProjectileMovement;

	// Cached gravity scale so pooled projectiles can reset between different weapon types.
	UPROPERTY()
	float M_DefaultGravityScale = 0.0f;

	// The Blueprint's own setting; a rail rocket turns rotation-follows-velocity on for its arc, every restart resets it.
	UPROPERTY()
	bool bM_DefaultRotationFollowsVelocity = false;

	UPROPERTY()
	UNiagaraComponent* M_NiagaraComponent;

	FProjectileVfxSettings M_ProjectileVfxSettings;

	void SetupNiagaraWithPrjVfxSettings(const FProjectileVfxSettings& NewSettings);
	// Decided on every launch: the manager's trail batcher draws this shell and its own Niagara system stays off.
	bool bM_IsDrawnByTankShellTrailBatcher = false;
	/** @return Whether a launch with this effect type is drawn by the trail batcher; never for infantry weapons. */
	bool DecideIsDrawnByTankShellTrailBatcher(const EProjectileNiagaraSystem Type) const;
	UNiagaraSystem* GetSystemFromType(const EProjectileNiagaraSystem Type);
	bool GetIsValidProjectileMovement();
	bool GetIsValidNiagara();
	bool GetCanSetParametersOnSystem(const EProjectileNiagaraSystem Type) const;
	FLinearColor GetColorOfShell(const EWeaponShellType ShellType, const EProjectileNiagaraSystem SystemType) const;
	float GetWidthOfShell(const float WeaponCalibre, const EWeaponShellType ShellType) const;

	int32 M_MaxBounces = DeveloperSettings::GameBalance::Weapons::Projectiles::MaxBouncesPerProjectile;

	UPROPERTY()
	FTimerHandle M_ExplosionTimerHandle;

	UPROPERTY()
	FTimerHandle M_LineTraceTimerHandle;

	UPROPERTY()
	FTimerHandle M_DescentSoundTimerHandle;

	UPROPERTY()
	FTimerHandle M_ArcFallbackTimerHandle;

	UPROPERTY()
	FTimerHandle M_RocketSwingTimerHandle;

	UPROPERTY()
	FTimerHandle M_VerticalRocketStraightTimerHandle;

	UPROPERTY()
	FTimerHandle M_RailwayCannonTransitionTimerHandle;

	// Rail rocket: end of the straight rail stage, start of the ballistic arc.
	UPROPERTY()
	FTimerHandle M_RailRocketTransitionTimerHandle;

	UPROPERTY()
	FTimerHandle M_HomingMissileTimerHandle;

	UPROPERTY()
	FTimerHandle M_BarrageProjectileTimerHandle;

	UPROPERTY()
	FProjectileHomingMissileRuntimeState M_HomingMissileRuntimeState;

	UPROPERTY()
	TWeakObjectPtr<UAudioComponent> M_DescentAudioComponent;

	ECollisionChannel M_TraceChannel;

	// time (in seconds) at which we last did a trace
	double M_LastTraceTime;

	// Start point used by async trace to sweep the full travelled segment between trace dispatches.
	FVector M_LastTraceLocation = FVector::ZeroVector;

	// Homing missiles use a visible rocket body, so sweep a small radius instead of a ray to avoid tunneling past armor.
	float M_ProjectileTraceRadius = 0.0f;

	// Identity of the current launch and its armor impacts; drives the deterministic vehicle module rolls.
	uint32 M_ModuleShotActivationId = 0;
	uint32 M_ModuleImpactOrdinal = 0;

	// Used to ignore stale async callbacks after dormancy or relaunch state changes.
	int32 M_TraceRequestId = 0;

	bool bM_HasLastTraceLocation = false;

	bool bM_TraceInFlight = false;

	// To ensure that a projectile cannot trigger a voice line after a bounce.
	bool bM_AlreadyNotified = false;

	void DebugProjectile(const FString& Message) const;

	// Set to the value set in the derived blueprint.
	UPROPERTY()
	FVector M_BasicScale = FVector(1.0f, 1.0f, 1.0f);

	void ScaleNiagaraSystemDependingOnType(const EProjectileNiagaraSystem Type, const float WeaponCalibre) const;

	/**
	 * @brief Checks the armor and rolls dice on whether a He or Heat projectile should explode on bounce.
	 * Will display text to inform the player on what happened.
	 * @param Location Hit location.
	 * @param ArmorPlateHit The armor plate hit used to calculate the armor damage type.
	 * @param HitActor The actor hit.
	 * @param HitRotator The impact rotation for the he heat bounce or damage explosion.
	 * @param ModuleDamageEvent Vehicle module event of this impact; resolved once for chip or shatter, may be null.
	 * @return True if the explosion and dormancy are handled by this function, false otherwise.
	 */
	bool OnBounce_HandleHeHeatModuleDamage(const FVector& Location, EArmorPlate ArmorPlateHit, AActor* HitActor,
	                                       const FRotator& HitRotator, const FVehicleModuleDamageEvent* ModuleDamageEvent);
	bool CanHeHeatDamageOnBounce(EArmorPlate PlateHit, EArmorPlateDamageType& OutArmorPlateDamageType) const;
	void CreateHeHeatBounceDamageText(const FVector& Location, const EArmorPlateDamageType DamageType) const;
	void ShowShellShatteredText(const FVector& Location) const;
	/** @return True for a non-penetrating hit on a vehicle whose modules replace the legacy stun. */
	static bool GetIsNonPenetratingVehicleModuleHit(const FVehicleModuleDamageEvent* ModuleDamageEvent);
	void OnArmorPen_DisplayText(const FVector& Location, const EArmorPlate PlatePenetrated);
	void OnArmorOverPen_DisplayText(const FVector& Location);
	void OnArmorPen_HeDisplayText(const FVector& Location);
	void OnArmorDestroyed_DisplayText(const FVector& Location);

	void HandleAoe(const FVector& HitLocation,AActor* HitActor);

	void DebugArmorHit(const float Armor, const float EffectiveArmor, const float AdjustedPen,
	                   const FVector& HitLcation, const bool bArmorPenned);

	void He_Heat_AttemptStunOnBounce(const AActor* HitActor) const;
	void He_Heat_AttemptStunOnPen(const AActor* HitActor) const;
};
