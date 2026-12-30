// Copyright (c) Bas Blokzijl. All rights reserved.
#pragma once
#include "CoreMinimal.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponSystems.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponNameConversion.h"
#include "Engine/DamageEvents.h"
#include "NiagaraSystem.h"
#include "RTS_Survival/Weapons/WeaponData/RTSDamageTypes/RTSDamageTypes.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/Behaviours/Derived/CryoChill/CryoChill.h"
#include "RTS_Survival/Physics/RTSSurfaceSubtypes.h"
#include "RTS_Survival/Subsystems/FireSubsystem/GroundFire/RTSGroundFireSettings.h"
#include "RTS_Survival/Weapons/LaserWeapon/LaserWeaponData.h"
#include "RTS_Survival/Weapons/Projectile/ProjectileVfxSettings/ProjectileVfxSettings.h"
#include "Sound/SoundCue.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponShellType/WeaponShellType.h"
#include "RTS_Survival/Weapons/SmallArmsProjectileManager/MuzzleVfx/SmallArmsMuzzleClass.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"
#include "WeaponData.generated.h"
class URTSCameraShakeSubsystem;
class URTSOptimizer;
enum class EProjectileNiagaraSystem : uint8;
enum class EShieldDamageResult : uint8;
class UArmorCalculation;
class UPrimitiveComponent;
class ASmallArmsProjectileManager;
class UTraceImpactVfxBatcher;
class USmallArmsMuzzleVfxBatcher;
class USoundBase;
class USoundAttenuation;
class USoundConcurrency;
class AArchProjectile;
class AShellCase;
class AProjectile;
class RTS_SURVIVAL_API ACPPController;
class URTSHidableInstancedStaticMeshComponent;
enum class EWeaponSystemType : uint8;
enum class EWeaponName : uint32;
enum class EWeaponFireMode : uint8;
class RTS_SURVIVAL_API IWeaponOwner;
enum class EWeaponIgnoredActorReason : uint8
{
	External = 1 << 0,
	Cover = 1 << 1
};
ENUM_CLASS_FLAGS(EWeaponIgnoredActorReason)
/** One weak actor plus independent systems that currently require it to be ignored. */
struct FWeaponIgnoredActorEntry
{
	TWeakObjectPtr<AActor> Actor;
	uint8 ReasonMask = 0;
};
/**
 * @brief Behaviour-driven attribute adjustments applied to weapon data.
 */
USTRUCT(BlueprintType)
struct FBehaviourWeaponAttributes
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	float Damage = 0.0f;
	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	float Range = 0.0f;
	// Gun diameter in mm.
	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	int32 WeaponCalibre = 0;
	// Base cooldown time between individual shots, measured in seconds.
	UPROPERTY(BlueprintReadOnly)
	float BaseCooldown = 0.0f;
	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	float ReloadSpeed = 0.0f;
	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	int32 Accuracy = 0;
	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	int32 MagSize = 0;
	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	float ArmorPenetration = 0.0f;
	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	float ArmorPenetrationMaxRange = 0.0f;
	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	float TnTGrams = 0.0f;
	// Range of the Area of Effect (AOE) explosion in centimeters, applicable for AOE-enabled projectiles.
	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	float ShrapnelRange = 0.0f;
	// Damage dealt by each projectile in an AOE attack, relevant for AOE-enabled projectiles.
	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	float ShrapnelDamage = 0.0f;
	// Number of shrapnel particles generated in an AOE attack, applicable for AOE-enabled projectiles.
	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	int32 ShrapnelParticles = 0;
	// Factor used for armor penetration calculations before damage application in AOE attacks.
	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	float ShrapnelPen = 0.0f;
	// The angle cone of the flame weapon in degrees.
	UPROPERTY(BlueprintReadOnly)
	float FlameAngle = 0.f;
	// Used by flame and laser weapons for damage per burst (one full iteration).
	UPROPERTY(BlueprintReadOnly)
	int32 DamageTicks = 0;
};
// Used by the health component to notify when the health bar UI needs to change the shell type icon.
DECLARE_MULTICAST_DELEGATE_OneParam(FOnShellTypeChanged, EWeaponShellType);
// To keep track of how many bullets are left in the mag.
DECLARE_MULTICAST_DELEGATE_OneParam(FOnMagConsumed, int32);
/** @return read-only map of shell→color, initialized on first use. */
RTS_SURVIVAL_API const TMap<EWeaponShellType, FLinearColor>& GLOBAL_GetShellColorMap();
/** @return color for a shell, or Transparent if not configured. */
RTS_SURVIVAL_API FLinearColor GLOBAL_GetShellColor(EWeaponShellType ShellType);
/** Copy current designer settings into the global cache (e.g., call on game start or after settings tweak). */
RTS_SURVIVAL_API void GLOBAL_RefreshShellColorsFromSettings();
UENUM(BlueprintType, Blueprintable)
enum class EWeaponLaunchSettingsType : uint8
{
	// Use the regular launch vfx as provided without setting parameters.
	None,
	// Color the launch vfx based on the shell type.
	ColorByShellType,
	// Set launch and smoke colors directly from LaunchEffectSettings.
	DirectSetColorOnTanklaunchSmoke,
	// Scale the lifetime and size directly based on struct settings.
	DirectLifeTimeSizeScale
};
/**
 * @brief Set on a weapon whose shell throws molten metal: a vehicle it hits burns and has weaker armour for a while.
 */
USTRUCT(BlueprintType)
struct FMoltenMetalSettings
{
	GENERATED_BODY()

	// Damage of the whole burn; a new hit starts the burn over, it does not stack.
	UPROPERTY(BlueprintReadWrite, EditDefaultsOnly)
	float TotalDamage = 0.f;

	UPROPERTY(BlueprintReadWrite, EditDefaultsOnly)
	float DurationSeconds = 0.f;

	// Multiplier on every armour plate of the vehicle while it burns.
	UPROPERTY(BlueprintReadWrite, EditDefaultsOnly)
	float ArmorMlt = 1.f;

	bool GetIsEnabled() const
	{
		return TotalDamage > 0.f && DurationSeconds > 0.f;
	}
};

/**
 * @brief contains the primitve data of a weapon like range, damage and reload speed.
 */
USTRUCT(Blueprintable)
struct FWeaponData
{
	GENERATED_BODY()
	// Not Blueprint-visible: EWeaponName is uint32. The details panel still edits it through reflection.
	UPROPERTY(EditDefaultsOnly)
	EWeaponName WeaponName = EWeaponName::DEFAULT_WEAPON;
	UPROPERTY(BlueprintReadWrite,EditDefaultsOnly)
	ERTSDamageType DamageType = ERTSDamageType::None;
	UPROPERTY(BlueprintReadWrite,EditDefaultsOnly)
	EWeaponShellType ShellType = EWeaponShellType::Shell_AP;
	UPROPERTY(BlueprintReadWrite,EditDefaultsOnly)
	TArray<EWeaponShellType> ShellTypes = {EWeaponShellType::Shell_AP};
	// Gun diameter in mm.
	UPROPERTY(BlueprintReadWrite,EditDefaultsOnly)
	float WeaponCalibre = 0.f;
	// Explosive payload tnt equivalent in grams.
	UPROPERTY(BlueprintReadWrite,EditDefaultsOnly)
	float TNTExplosiveGrams = 0.f;
	// Base damage dealt by one bullet.
	UPROPERTY(BlueprintReadWrite,EditDefaultsOnly)
	float BaseDamage = 0.0f;
	// Percentage variance used to create fluctuation in damage output.
	UPROPERTY(BlueprintReadWrite,EditDefaultsOnly)
	int32 DamageFlux = 0;
	// Effective range of the weapon in centimeters.
	UPROPERTY(BlueprintReadWrite,EditDefaultsOnly)
	float Range = 0.0f;
	// Factor used for armor penetration calculations before damage application.
	UPROPERTY(BlueprintReadWrite,EditDefaultsOnly)
	float ArmorPen = 0.0f;
	// The armor pen at max range of the projectile.
	UPROPERTY(BlueprintReadWrite,EditDefaultsOnly)
	float ArmorPenMaxRange = 0.0f;

	// Maximum number of bullets in the magazine before requiring a reload.
	UPROPERTY(BlueprintReadWrite,EditDefaultsOnly)
	int32 MagCapacity = 0;

	// Time taken to reload the entire magazine, measured in seconds.
	UPROPERTY(BlueprintReadWrite,EditDefaultsOnly)
	float ReloadSpeed = 0.0f;

	// Base cooldown time between individual shots, measured in seconds.
	UPROPERTY(BlueprintReadWrite,EditDefaultsOnly)
	float BaseCooldown = 0.0f;

	// Percentage variance used to create fluctuation in the cooldown and reload time.
	UPROPERTY(BlueprintReadWrite,EditDefaultsOnly)
	int32 CooldownFlux = 0;

	// Accuracy rating of the weapon, ranging from 1 to 100 (100 indicating perfect accuracy).
	UPROPERTY(BlueprintReadWrite,EditDefaultsOnly)
	int32 Accuracy = 0;

	// Range of the Area of Effect (AOE) explosion in centimeters, applicable for AOE-enabled projectiles.
	UPROPERTY(BlueprintReadWrite,EditDefaultsOnly)
	float ShrapnelRange = 0.0f;

	// Damage dealt by each projectile in an AOE attack, relevant for AOE-enabled projectiles.
	UPROPERTY(BlueprintReadWrite,EditDefaultsOnly)
	float ShrapnelDamage = 0.0f;

	// Number of shrapnel particles generated in an AOE attack, applicable for AOE-enabled projectiles.
	UPROPERTY(BlueprintReadWrite,EditDefaultsOnly)
	int32 ShrapnelParticles = 0;

	// Factor used for armor penetration calculations before damage application in AOE attacks.
	UPROPERTY(BlueprintReadWrite,EditDefaultsOnly)
	float ShrapnelPen = 0.0f;

	// Multiplies shrapnel damage on infantry only; artillery and anti-infantry guns raise it above 1.
	UPROPERTY(BlueprintReadWrite,EditDefaultsOnly)
	float ShrapnelVsInfantryMlt = 1.0f;

	UPROPERTY(BlueprintReadWrite,EditDefaultsOnly)
	float ProjectileMovementSpeed = 6000;

	UPROPERTY(BlueprintReadWrite,EditDefaultsOnly)
	FBehaviourWeaponAttributes BehaviourAttributes;

	// Lingering burning ground left by each projectile impact (incendiary weapons); off by default.
	UPROPERTY(BlueprintReadWrite,EditDefaultsOnly)
	FRTSGroundFireSettings GroundFire;

	// Per-weapon radixite damage over time: total damage of one hit's effect. Used with RadixiteDotDurationSeconds;
	// when either is 0 the calibre-based default applies. Projectiles apply it for Shell_Radixite only, lasers on
	// every hit. Each hit restarts the effect (refresh), it does not stack.
	UPROPERTY(BlueprintReadWrite,EditDefaultsOnly)
	float RadixiteDotTotalDamage = 0.f;

	// Duration in seconds of the per-weapon radixite damage over time (see RadixiteDotTotalDamage).
	UPROPERTY(BlueprintReadWrite,EditDefaultsOnly)
	float RadixiteDotDurationSeconds = 0.f;

	// Projectiles only: the burn and armour loss a direct hit leaves on a vehicle. Off by default.
	UPROPERTY(BlueprintReadWrite,EditDefaultsOnly)
	FMoltenMetalSettings MoltenMetal;

	// Flame throwers only: the spray slows whatever it hits and makes vehicle armour brittle. Off by default.
	UPROPERTY(BlueprintReadWrite,EditDefaultsOnly)
	FCryoChillSettings Chill;

	// Projectiles only: damage multiplier of a penetrating kinetic hit on a vehicle made brittle by a cold spray.
	UPROPERTY(BlueprintReadWrite,EditDefaultsOnly)
	float BrittleTargetDamageMlt = 1.f;

	// Random burst weapons: play the launch sound on a burst's first shot only, for a launch sound that already
	// holds a whole burst (the Flakvierling's recorded quad volleys). Other fire modes play it on every shot.
	UPROPERTY(BlueprintReadWrite,EditDefaultsOnly)
	bool bPlayLaunchSoundOncePerBurst = false;

	// Random burst weapons: play the fire animation (owner's PlayWeaponAnimation: recoil montage, vehicle fire
	// feedback) on every round of the burst instead of once at its start. For guns whose rounds are far enough apart
	// to see each kick (the Sd.Kfz. 7/1 Flakvierling's quad volleys 0.5 s apart).
	UPROPERTY(BlueprintReadWrite,EditDefaultsOnly)
	bool bPlayFireAnimationPerBurstRound = false;

	void CopyWeaponDataValues(const FWeaponData* WeaponData);

	bool GetHasRadixiteDotOverride() const
	{
		return RadixiteDotTotalDamage > 0.f && RadixiteDotDurationSeconds > 0.f;
	}

	// Only meaningful when GetHasRadixiteDotOverride() is true.
	float GetRadixiteDotDamagePerSecond() const
	{
		return GetHasRadixiteDotOverride() ? RadixiteDotTotalDamage / RadixiteDotDurationSeconds : 0.f;
	}
};

USTRUCT(BlueprintType)
struct FLaunchEffectSettings
{
	GENERATED_BODY()

	bool HasLaunchSettings() const;

	// Whether to use custom launch effect settings.
	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	EWeaponLaunchSettingsType UseLaunchSettings = EWeaponLaunchSettingsType::None;

	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	UNiagaraSystem* LaunchEffect = nullptr;

	// Extra multiplier used together with the weapon calibre to determine the lifetime of the launch effect.
	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	float LifeTimeMlt = 1.f;

	// Extra multiplier to scale the light intensity of the launch effect.
	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	float LightIntensityMlt = 1.f;

	// Whether to use launch smoke on the muzzle effect
	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	bool bUseMuzzleLaunchSmoke = true;

	// Whether to use ground smoke on the launch vfx.
	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	bool bUseGroundLaunchSmoke = false;

	// How much the z offset is for  hte ground launchsmoke.
	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	float GroundZOffset = -300;

	// To directly scale the size; used for small arms launch effect settings.
	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	float SizeMlt = 1.f;

	// Direct color used by DirectSetColorOnTanklaunchSmoke.
	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	FLinearColor DirectSetColorOnTanklaunchSmoke = FLinearColor::White;
};

// Provides different vfx for different shells
USTRUCT(BlueprintType)
struct FShellVfxOverwrites
{
	GENERATED_BODY()

	// The Impact data used by HE and HEAT shells for impacts, empty fields will use the
	// AP impacts instead.
	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	TMap<ERTSSurfaceType, FRTSSurfaceImpactData> HeAndHeat_ImpactOverwriteData;

	// The impact data used by HE And HEAT shells when bouncing.
	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	FRTSSurfaceImpactData HeAndHeat_BounceOverWriteData;

	void HandleWeaponShellChange(const EWeaponShellType OldType,
	                             const EWeaponShellType NewType,
	                             USoundCue*& OutBounceSound,
	                             UNiagaraSystem*& OutBounceVfx,
	                             TMap<ERTSSurfaceType, FRTSSurfaceImpactData>& OutImpacts);

	bool GetIsUsingHeBounceOverwrite() const { return bIsUsingHeBounceOverwrite; }

private:
	// When an overwrite shell data is used the regular AP data is stored here.
	UPROPERTY()
	TMap<ERTSSurfaceType, FRTSSurfaceImpactData> M_CachedAPImpacts;
	// When an overwrite shell data is used the regular AP data is stored here.
	UPROPERTY()
	FRTSSurfaceImpactData M_CachedAPBounce;

	bool bIsApStored = false;
	bool bIsUsingHeBounceOverwrite = false;

	bool UsesAPImpacts(const EWeaponShellType Type) const;
	bool GetShellUsesHeImpacts(const EWeaponShellType ShellType) const;
	void SetOutEffectsToUseHeAndHeat(TMap<ERTSSurfaceType, FRTSSurfaceImpactData>& OutImpacts) const;
	void SetBounceToHeAndHeat(USoundCue*& BounceSound, UNiagaraSystem*& BounceSystem);

	bool HasAnyHeAndHeatOverwrites() const;
	void RestoreImpactsWithStoredAP(
		USoundCue*& OutBounceSound,
		UNiagaraSystem*& OutBounceVfx,
		TMap<ERTSSurfaceType, FRTSSurfaceImpactData>& OutImpacts);
};

/**
 * @brief Looks at the shell type of the weapon data and returns a new weapon data struct with the fields set
 * in line with that weapon shell type. This means that the underlying WeaponData that contains the primitive values for that
 * weapon is not changed. Note that when the shell type is APHE or AP we assume it is a base type and return the struct itself.
 * @return FWeaponData struct with the values for the shell type set.
 */
static FWeaponData GLOBAL_GetWeaponDataForShellType(const FWeaponData& OldWeaponData);

USTRUCT(BlueprintType)
struct FWeaponVFX
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	USoundCue* LaunchSound = nullptr;

	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	USoundCue* BounceSound = nullptr;

	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	FLaunchEffectSettings LaunchEffectSettings;

	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	TMap<ERTSSurfaceType, FRTSSurfaceImpactData> SurfaceImpactEffects;

	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	FShellVfxOverwrites ShellSpecificVfxOverwrites;

	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	UNiagaraSystem* BounceEffect = nullptr;

	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	FVector LaunchScale = FVector(1.0f);

	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	FVector ImpactScale = FVector(1.0f);

	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	FVector BounceScale = FVector(1.0f);

	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	USoundAttenuation* ImpactAttenuation = nullptr;

	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	USoundConcurrency* ImpactConcurrency = nullptr;

	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	USoundAttenuation* LaunchAttenuation = nullptr;

	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	USoundConcurrency* LaunchConcurrency = nullptr;
};

USTRUCT(BlueprintType, Blueprintable)
struct FWeaponShellCase
{
	GENERATED_BODY()

	// === Public API =============================================
	void InitShellCase(UMeshComponent* NewAttachMeshComponent, UWorld* WorldSpawnedIn);
	void SpawnShellCase() const;
	// Also sets the amount of bullets fired.
	void SpawnShellCaseStartRandomBurst(const int BurstAmount) const;

protected:
	// --- Designer settings ---------------------------------------------------
	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	FName ShellCaseSocketName = NAME_None;

	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	UNiagaraSystem* ShellCaseVfx = nullptr;

	// Whether to set the parameters in this struct on the spawned vfx system (set once).
	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	bool AdjustVfxParams = false;

	// Multiplies how long the casing vfx lives.
	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	float LifetimeMlt = 1.f;

	// Multiplies the size of the casing mesh -> 0.5 for ~45 mm.
	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	float MeshSizeMlt = 0.5f;

	// Multiplies the size of the casing smoke -> 0.5 for ~45mm.
	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	float SpriteSizeMlt = 0.5f;

	// Multiplies casing speed.
	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	float SpeedMlt = 1.f;

	// --- Runtime state -------------------------------------------------------
	UPROPERTY()
	UWorld* World = nullptr;

	UPROPERTY()
	UMeshComponent* AttachMeshComponent = nullptr;

	// Single pooled Niagara component per weapon (single shell-case system).
	UPROPERTY(Transient)
	mutable TWeakObjectPtr<UNiagaraComponent> M_CachedShellCaseNiagara;

	// Have we already applied the static params to the current component?
	UPROPERTY(Transient)
	mutable bool bM_StaticParamsInitialized = false;

private:
	/** Get or create the pooled shell-case Niagara component (one per weapon). */
	UNiagaraComponent* GetOrCreateShellCaseComp() const;

	/** Apply static (one-time) parameters if not done yet for the current component. */
	void InitializeStaticParamsIfNeeded(UNiagaraComponent* NiagaraComp) const;

	/** Clean restart for the current shot/burst. */
	static void RestartNiagara(UNiagaraComponent* NiagaraComp);
};

USTRUCT()
struct FSlot
{
	GENERATED_BODY()

	UPROPERTY()
	UNiagaraComponent* Niagara = nullptr;
	UPROPERTY()
	UNiagaraSystem* LastNiagaraAsset = nullptr;
	UPROPERTY()
	UAudioComponent* Audio = nullptr;
	UPROPERTY()
	USoundBase* LastSoundAsset = nullptr;
};

/**
 * @brief Small, cache-friendly pool that reuses world-space impact emitters per weapon.
 * - Keeps N slots. Each slot owns one UNiagaraComponent and one UAudioComponent.
 * - On each impact we advance an index and reuse that slot:
 *     - If the requested Niagara/Sound asset matches what the slot last used → just restart.
 *     - Else swap the asset(s), relocate, and restart.
 * - Attenuation/Concurrency are fixed per pool instance (per weapon) and applied to audio components.
 */
USTRUCT()
struct FWeaponImpactPool
{
	GENERATED_BODY()

public:
	/** Initialize the pool. Safe to call multiple times; reinitializes if capacity changes. */
	void Initialize(
		UWorld* InWorld,
		USoundAttenuation* InAttenuation,
		USoundConcurrency* InConcurrency,
		int32 InCapacity, float WeaponCalibre);

	/** Play a penetrating impact (surface-specific effect & sound). */
	void PlayImpact(
		const FVector& Location,
		const FRotator& Rotation,
		UNiagaraSystem* NiagaraSystem,
		const FVector& NiagaraScale,
		USoundBase* Sound);

	/** Play a non-penetration bounce (shared effect & sound). */
	void PlayBounce(
		const FVector& Location,
		const FRotator& Rotation,
		UNiagaraSystem* NiagaraSystem,
		const FVector& NiagaraScale,
		USoundBase* Sound, const bool bIsUsingHEBounceOverwrite);

	/** Play only the sound of an impact; for weapons whose impact visuals are drawn elsewhere. */
	void PlaySound(const FVector& Location, USoundBase* Sound);

	/** Play only the sound of a bounce (Bounce Loudness by calibre); for weapons whose bounce visuals are drawn elsewhere. */
	void PlayBounceSound(const FVector& Location, USoundBase* Sound);

	void Cleanup();

	/** Heuristic to size pool based on weapon stats. */
	static int32 RecommendCapacity(const FWeaponData& Data,
	                               EWeaponFireMode FireMode, float BurstCooldown);

private:
	UPROPERTY()
	TArray<FSlot> Slots;

	// Keep world pointer weak so we don’t keep a world alive inadvertently.
	UPROPERTY()
	TWeakObjectPtr<UWorld> World;

	UPROPERTY()
	USoundAttenuation* Attenuation = nullptr;

	UPROPERTY()
	USoundConcurrency* Concurrency = nullptr;

	int32 Capacity = 0;
	int32 NextIndex = 0;

private:
	/** Returns the next slot to use (grows array lazily if capacity increased). */
	FSlot& NextSlot();

	/** Ensure the slot owns a Niagara component; create if missing. */
	UNiagaraComponent* GetOrCreateNiagara(FSlot& Slot);

	/** Ensure the slot owns an Audio component; create if missing. */
	UAudioComponent* GetOrCreateAudio(FSlot& Slot);

	/** Core: set assets (if changed), position, and restart both emitters. */
	void Activate(
		FSlot& Slot,
		const FVector& Location,
		const FRotator& Rotation,
		UNiagaraSystem* NiagaraSystem,
		const FVector& NiagaraScale,
		USoundBase* Sound, const bool bIsUsingHeBounceOverwrite, const float VolumeMultiplier);

	/**
	 * @brief Swap the sound of the slot's audio component if needed, relocate and play it.
	 * @param VolumeMultiplier Set on every play (1 for impacts), so a reused slot never keeps a bounce boost.
	 */
	void PlaySlotAudio(FSlot& Slot, const FVector& Location, const FRotator& Rotation, USoundBase* Sound,
	                   const float VolumeMultiplier);

	// Scales bounce vfx of he overwrites and sets the Bounce Loudness of bounce sounds.
	float M_WeaponCalibre = 1.f;
};

/** How a weapon state hands its shots to the small arms muzzle batcher instead of its own launch effect. */
USTRUCT()
struct FWeaponStateSmallArmsMuzzle
{
	GENERATED_BODY()

	// None: the weapon draws its own launch effect. Set on init from the weapon name and launch effect.
	ESmallArmsMuzzleClass MuzzleClass = ESmallArmsMuzzleClass::None;

	// The launch effect MuzzleClass was decided for; a behaviour that swaps the weapon's launch effect
	// (UBehWeaponOverwriteVFX) makes the weapon decide again on its next shot. Only compared, never used.
	UPROPERTY()
	TWeakObjectPtr<UNiagaraSystem> DecidedForLaunchEffect;

	// Found on the first shot; the batcher lives on the projectile manager, which the base weapon state does not know.
	UPROPERTY()
	TWeakObjectPtr<USmallArmsMuzzleVfxBatcher> Batcher;

	// World time of the last search for the batcher; a missing batcher is searched for at most once a second.
	double LastBatcherSearchSeconds = -1.0;

	// World time of the last smoke puff; automatic weapons puff at most once per MinSecondsBetweenSmokePuffs.
	double LastSmokePuffSeconds = -1000.0;

	// SingleBurst draws the launch effect once, when the burst starts; batched weapons flash on the other rounds too.
	// True from the burst start until its first round is fired, whose flash the burst start already drew.
	bool bIsBurstStartRoundPending = false;
};

/**
 * @brief contains logic for firing all different weapon systems in the game. Public interface contains the Fire function.
 * This function calls a function pointer whicsh is set according to the mode of fire that is chosen for this weapon on Init.
 * Each of these different fire modes call a virtual function FireWeaponSystem which is implemented in derived classes
 * as direct hit, trace or projectile.
 * @note --------------------------------------------------------------
 * Uses the weapon owner interface to implement vfx, sounds and hit updates on any owner.
 * @note --------------------------------------------------------------
 */
UCLASS()
class RTS_SURVIVAL_API UWeaponState : public UObject
{
	GENERATED_BODY()

	// To use the pooling impacts.
	friend RTS_SURVIVAL_API AProjectile;
#if WITH_DEV_AUTOMATION_TESTS
	friend struct FVehicleModuleTestAccess;
	friend class FRTSNetSoldierPresentationTest;
#endif
public:
	UWeaponState();
	float GetReloadSecondsLeft() const;
	int32 NetCopy_WeaponIndex() const { return WeaponIndex; }
	void NetCopy_WakePose();
	bool NetCopy_IsLoopFiring() const
	{
		return bM_NetLoop;
	}
	/**
	 * @brief Use the host cadence without starting a local magazine or cooldown.
	 * @param NumRounds Actual rounds after magazine truncation.
	 * @param Interval Host timer period.
	 * @param AimPoint World-space target before dispersion.
	 * @param Late Seconds behind the first round.
	 * @param HostSeconds Reject a delayed stop for a previous trigger.
	 * @param SourceActor End scheduled rounds when the firing unit dies or leaves.
	 */
	void NetCopy_PlayBurst(int32 NumRounds, float Interval, const FVector& AimPoint, float Late, double HostSeconds, AActor& SourceActor);
	void NetCopy_SetLoopFiring(bool bFiring, const FVector& AimPoint);
	void NetCopy_TrackLoopActor(AActor* Target)
	{
		M_NetLoopActor = Target;
	}
	bool NetCopy_HasLoopActor() const
	{
		return M_NetLoopActor.IsValid();
	}
	void NetCopy_PlayLaunch(const FVector& Direction, bool bFirst = true);
	/** @brief Guest: a reload, a charge or an aim that the host told about. */
	static void NetCopy_PlayCue(const struct FRTSNetCuePlayArgs& Args);
protected:
	bool bM_NetClient = false;
	bool bM_ReplayingRound = false;
private:
	void NetNoteTrigger(int32 Count, float Interval);
	void NetCopy_PlayRound(bool bFirst);
	void NetCopy_PlayLoopRound();
	int32 M_NetLoopRound = 0;
	bool bM_NetLoop = false;
	/** @brief Animate and sound a reload of the host. The guest's own magazine follows the host separately. */
	void NetCopy_Reload(float Seconds);
	FTimerHandle M_NetRounds;
	FTimerHandle M_NetReload;
	double M_NetBurstTime = -1.;
	UPROPERTY()
	TWeakObjectPtr<AActor> M_NetLoopActor;
public:
	// Virtual destructor for inheritance
	virtual ~UWeaponState() override;

	/** Fired exactly once per shot for Single mode, and once per completed burst for burst modes.
	 * Also fires with FULL MAG after reload*/
	FOnMagConsumed OnMagConsumed;
	FSimpleMulticastDelegate OnReloadTimerChanged;
	bool HasNetMagazine() const { return M_NetMagazine.IsValid(); }

	float GetTurretYawLimit() const;
	void UpgradeWeaponWithExtraShellType(const EWeaponShellType ExtraShellType);
	void UpgradeWeaponWithRangeMlt(const float RangeMlt);

	// Registers or unregisters an actor to be ignored by this weapon when firing.
	void RegisterActorToIgnore(AActor* RTSValidActor, const bool bRegister);
	void RegisterActorToIgnoreForReason(
		AActor* RTSValidActor,
		EWeaponIgnoredActorReason Reason,
		bool bRegister);
	bool GetIsActorIgnored(const AActor* Actor) const;

	FName GetWeaponSocket() const
	{
		return FireSocketName;
	}

	/**
	 * @brief Fire the weapon.
	 * @param AimPointOpt Optional explicit aim point (world-space). Most weapons ignore it and
	 *        use IWeaponOwner::GetFireDirection(). Arching weapons need it.
	 */
	void Fire(const FVector& AimPointOpt);

	/**
	 * @brief Stops the weapon timer.
	 * @param bStopReload Whether to stop the reload timer. If true then the weapon needs to restart reloading
	 * on the next target.
	 * @param bStopCoolDown Will stop the cooldown timer; means the weapon is ready for fire immediatly after.
	 */
	void StopFire(
		const bool bStopReload = false,
		const bool bStopCoolDown = false);

	void DisableWeapon();

	/** @return The range of this weapon in cm. */
	float GetRange() const;

	/** @return The range of this weapon in cm including behaviour adjustments. */
	float GetWeaponRangeBehaviourAdjusted() const;

	/**
	 * @brief Ground weapons engage aircraft beyond their range, so shots at one must fly that far too.
	 * @return The anti-air range multiplier when the owner's target is an aircraft, 1 otherwise.
	 */
	float GetFlightRangeMltForCurrentTarget() const;

	/**
	 * @brief Shells fired at an aircraft fly faster so anti-air can hit it; ground fire keeps the weapon's speed.
	 * @return The anti-air projectile speed multiplier when the owner's target is an aircraft, 1 otherwise.
	 */
	float GetProjectileSpeedMltForCurrentTarget() const;

	/** @return The actor this weapon is shooting at right now; null for ground fire or without a target. */
	AActor* GetCurrentTargetActor() const;

	void ForceInstantReload();
	bool IsWeaponFullyLoaded() const;

	/** @return The weapon data of this weapon disregarding any changes that are made to fired projectiles by the
	 * shell type, only returns pure primitive weapon data values. */
	const FWeaponData& GetRawWeaponData() const;

	/** @return Speed in cm/s of the shells fired now: the raw speed with the loaded shell type's multiplier. */
	float GetShellAdjustedProjectileSpeed() const;

	/** @return Speed in cm/s at which this weapon's shot flies at an aircraft; a turret aims that far ahead. */
	virtual float GetProjectileSpeedAgainstAircraft() const;
	UMeshComponent* GetWeaponMeshComponent() const { return MeshComponent; }
	UObject* GetWeaponOwnerObject() const { return WeaponOwner.GetObject(); }

	/** @brief Restricts only this weapon while a module-owned behaviour is active. */
	void SetModuleFireRestriction(UObject* Source, bool bBlocked);
	void SetModuleReloadRestriction(UObject* Source, bool bBlocked);
	/** @return True while any source restricts firing (a module behaviour, cover or a suppression). */
	bool GetIsFireRestricted() const { return GetHasModuleRestriction(M_ModuleFireRestrictionSources); }

	FWeaponVFX* GetWeaponVfx();
	const FWeaponVFX* GetWeaponVfx() const;

	inline int32 GetCurrentMagCapacity() const { return M_CurrentMagCapacity; };

	/** @return Whether a full magazine reload is running (not the cooldown between shots). */
	bool GetIsReloading() const;

	/** @return Progress of the running magazine reload in [0, 1]; 0 while not reloading. */
	float GetReloadProgress() const;

	/**
	 * @brief Holds a running magazine reload without losing its progress, e.g. for a crane that cannot load on the move.
	 * @param bPause True holds the reload timer, false lets it run on.
	 */
	void SetReloadPaused(bool bPause);

	/** Reloads a magazine that misses rounds without waiting for the next shot, for guns that others bring ammunition. */
	void StartReloadWhenNotFull();

#if !UE_BUILD_SHIPPING || RTS_WITH_MAP_TESTS
	/** Test hook (offscreen UI captures): starts a magazine reload as if the magazine had run empty. */
	void Debug_StartReload() { Reload(); }
#endif

	virtual FWeaponData* GetWeaponDataToUpgrade();

	/**
	 * @brief Apply or remove behaviour-driven weapon attribute modifications.
	 * @param BehaviourWeaponAttributes Incoming attribute deltas provided by a behaviour.
	 * @param bAddUpgrade When true apply the upgrade, otherwise remove it.
	 */
	virtual void Upgrade(const FBehaviourWeaponAttributes& BehaviourWeaponAttributes, const bool bAddUpgrade = true);

	/** @return The weapon data of this weapon, values adjusted for the type of selected shell. */
	FWeaponData GetWeaponDataAdjustedForShellType() const;

	/** @return Rounds per minute over a whole magazine, with its reload and the pauses between bursts. */
	float GetAverageRoundsPerMinute() const;

	/** @brief Change the weapon's shell type, will only do this if the provided type is part of the shelltypes array.
	 * @param NewShellType The new shell type to set.
	 * @return Whether the shell type was changed.
	 */
	bool ChangeWeaponShellType(const EWeaponShellType NewShellType);

	/**
	 * @brief Hands the weapon to another player: from the next shot on it traces on that player's channel and skips
	 * that player's units and allies. Weapon owners call it when their unit changes owner at runtime.
	 */
	void ChangeOwningPlayer(const int32 NewOwningPlayer);

	int32 GetOwningPlayer() const { return OwningPlayer; }

	/**
	 * @brief Overwrites the cached weapon data directly, bypassing lookup by enum/game state.
	 * @param NewWeaponData The weapon values to cache on this state.
	 */
	void OverwriteCachedWeaponData(const FWeaponData& NewWeaponData);

	FOnShellTypeChanged OnWeaponShellTypeChanged;

	void SetIsAircraftWeapon(const bool NewbIsAircraftWeapon) { bIsAircraftWeapon = NewbIsAircraftWeapon; };

protected:
	virtual void BeginDestroy() override;

	virtual void OnStopFire();
	virtual void OnDisableWeapon();
	virtual void OnReloadFinished_PostReload();

	// Called on every Fire request the owner makes (also while reloading or on cooldown); the sniper's aim laser
	// uses it as the heartbeat that the weapon is still engaging.
	virtual void OnFireRequested() {}

	// The explicit aim point for this shot.
	FVector ExplicitAimPoint = FVector::ZeroVector;

	// Identifies the weapon on the owner
	int32 WeaponIndex;

	// How this weapon resolves its attack.
	UPROPERTY()
	EWeaponSystemType WeaponHitType;

	// Contains the basic stats of the weapon.
	UPROPERTY()
	FWeaponData WeaponData;

	void InitWeaponState(
		int32 NewOwningPlayer,
		const int32 NewWeaponIndex,
		const EWeaponName NewWeaponName,
		const EWeaponFireMode NewWeaponFireMode,
		TScriptInterface<IWeaponOwner> NewWeaponOwner,
		UMeshComponent* NewMeshComponent,
		const FName NewFireSocketName,
		UWorld* NewWorld,
		FWeaponVFX NewWeaponVFX,
		FWeaponShellCase NewWeaponShellCase,
		const float NewBurstCooldown = 0.0f,
		const int32 NewSingleBurstAmountMaxBurstAmount = 0,
		const int32 NewMinBurstAmount = 0,
		const bool bNewCreateShellCasingOnEveryRandomBurst = false, const bool bIsLaserOrFlame = false);

	UPROPERTY()
	TSubclassOf<UDamageType> DamageTypeClass;
	UPROPERTY()
	FDamageEvent DamageEvent;
	// call this once in InitWeaponState and whenever WeaponData.DamageType changes
	void RefreshDamageTypeClass();

	// Determines the collision channel used for weapon traces; always from FRTSPlayerCollision for the owning player
	// and only complete together with the ignore mask AppendIgnoredActorsToQuery sets.
	ECollisionChannel TraceChannel;

	// The weapon component either static mesh or skeletal mesh.
	UPROPERTY()
	UMeshComponent* MeshComponent = nullptr;

	// The socket the weapon fires from.
	UPROPERTY()
	FName FireSocketName;

	typedef void (UWeaponState::*FireModeFunction)();
	FireModeFunction FireModeFunc;

	void FireSingleShot();
	void FireSingleBurst();
	virtual bool GetShouldPlayWeaponAnimationBeforeFire() const;
	void FireRandomBurst();

	virtual void FireWeaponSystem();

	// True when the weapon or an actor it is attached to is hidden, e.g. an enemy squad in the fog of war.
	bool GetIsWeaponHiddenInGame() const;

	EShieldDamageResult HandleTraceShieldHit(const FHitResult& TraceHit, const FVector& LaunchLocation) const;
	float CalculateTraceArmorPenAtImpact(const FVector& LaunchLocation, const FVector& ImpactLocation) const;
	/**
	 * @brief Resolves armor penetration of a trace hit.
	 * @param TraceHit The trace impact.
	 * @param OutHitActor [out] Actor (or parent) that owns the hit component.
	 * @return Whether the trace penetrated; actors without armor calculation are always penetrated.
	 */
	bool DidTracePen(const FHitResult& TraceHit, AActor*& OutHitActor) const;
	bool DidTracePenArmorCalcComponent(UArmorCalculation* ArmorCalculation, const FHitResult& HitResult) const;

	// The class that encapsulates this weapon state.
	UPROPERTY()
	TScriptInterface<IWeaponOwner> WeaponOwner;

	// The world this weapon is spawned in.
	UPROPERTY()
	UWorld* World;

	/** @return The launch location and forward vector of the weapon. */
	TPair<FVector, FVector> GetLaunchAndForwardVector() const;

	/**
	 * Damages the hit actor with the calculated damage value also does penetration calculation setups.
	 * @param HitActor
	 * @param BaseDamageToFlux 
	 * @return Whether the actor was killed.
	 */
	bool FluxDamageHitActor_DidActorDie(AActor* HitActor, const float BaseDamageToFlux);

	/**
	 * Notifies the weapon owner that the actor was killed.
	 * @param KilledActor The actor that was killed by the weapon.
	 * @pre Assumes that the weapon owner is valid.
	 */
	void OnActorKilled(AActor* KilledActor) const;

	UPROPERTY()
	int32 OwningPlayer;

	/**
	 * Create VFX at the hit location.
	 * @param HitLocation Where the Weapon hit something.
	 * @param HitSurface
	 * @param ImpactRotation
	 */
	virtual void CreateWeaponImpact(const FVector& HitLocation, const ERTSSurfaceType HitSurface,
	                                const FRotator& ImpactRotation = FRotator::ZeroRotator);

	/**
	 * Creates a bounce vfx of the provided weaponVFX.
	 * @param HitLocation Where the bounce occurred
	 * @param BounceNormal The normal of the surface the weapon bounced off.
	 * @param bHandleSound
	 */
	void CreateWeaponNonPenVfx(const FVector& HitLocation, const FRotator& BounceNormal, bool bHandleSound);

	// Plays an impact sound through this weapon's pooled audio components, without any impact visuals.
	void PlayPooledImpactSound(const FVector& HitLocation, USoundBase* Sound);

	// Bounce counterpart of PlayPooledImpactSound: louder for bigger calibres (Bounce Loudness).
	void PlayPooledBounceSound(const FVector& HitLocation, USoundBase* Sound);

	UPROPERTY()
	FWeaponVFX M_WeaponVfx;

	void ReportErrorForWeapon(const FString& ErrorMessage) const;

	/**
	 * Creates a Launch VFX attached to the weapon.
	 * @param LaunchLocation The location the weapon is launched from.
	 * @param ForwardVector The forward vector of the weapon.
	 * @param bCreateShellCase Whether to create a shell case.
	 */
	virtual void CreateLaunchVfx(
		const FVector& LaunchLocation,
		const FVector& ForwardVector,
		const bool bCreateShellCase = true);

	/**
	 * @brief Spawn/restart pooled muzzle VFX at a socket (also drives ground/muzzle smoke).
	 *        Components are created once per socket and kept; subsequent fires just restart them.
	 * @param SocketName      Socket to attach to (must exist).
	 * @param LaunchRotation  Socket rotation at fire time.
	 * @param LaunchLocation  Socket location at fire time.
	 */
	void CreateLaunchAndSmokeVfx(
		const FName SocketName,
		const FRotator& LaunchRotation,
		const FVector& LaunchLocation);


	// Protected as some derivatives like the multi trace weapon overwrite the way weapon launch VFX works.
	UPROPERTY()
	FWeaponShellCase WeaponShellCase;

	// Checks if the weapon has enough bulelts left for a full single burst again; if not we already reload
	void OnCooldownShutDown();

	// Whether this weapon is mounted on an aircraft; if so it uses a different accuracy calculation.
	UPROPERTY()
	bool bIsAircraftWeapon = false;

	// Weak references prevent cargo or cover providers from being kept alive by a weapon.
	TArray<FWeaponIgnoredActorEntry> M_IgnoredActorEntries;

	/**
	 * @brief Every trace of the weapon calls this on its params: it adds the ignored actors and the ignore mask of
	 * the owning player, without which a shot hits the units of its own player and allies.
	 * @param QueryParams Params of a trace by channel; an object-type query does not read the mask.
	 */
	void AppendIgnoredActorsToQuery(FCollisionQueryParams& QueryParams) const;
	TArray<AActor*> BuildValidIgnoredActorArray() const;

	EWeaponFireMode GetMyFireMode()const;

	/** @return Whether this shot plays the launch sound; false for a random burst's later shots when the weapon's
	 * VFX plays it once per burst. Marks the burst's sound as played. */
	bool ConsumeLaunchSoundForShot();

	/** @brief Changes the fire mode set at Init to random bursts of this many shots; not while a burst is running. */
	void SetRandomBurstMode(const int32 ShotsPerBurst, const float SecondsBetweenShots)
	{
		InitWeaponMode(EWeaponFireMode::RandomBurst, ShotsPerBurst, ShotsPerBurst, SecondsBetweenShots);
	}

private:
	UPROPERTY()
	TArray<TWeakObjectPtr<UObject>> M_ModuleFireRestrictionSources;

	UPROPERTY()
	TArray<TWeakObjectPtr<UObject>> M_ModuleReloadRestrictionSources;

	static bool GetHasModuleRestriction(const TArray<TWeakObjectPtr<UObject>>& Sources);

	// Pools world-space impact Niagara & audio per-weapon. NEW
	UPROPERTY()
	FWeaponImpactPool M_ImpactPool;


	// ---------------------------- NIAGARA LAUNCH CACHING ------------------------------------
	/**
     * @brief Get or create (and attach) the pooled launch Niagara component for a socket.
     *        Initializes only static parameters once; does not set shell colors here.
     * @param SocketName     Socket to attach to (must exist).
     * @param LaunchRotation Current socket rotation.
     * @param LaunchLocation Current socket location.
     * @return Valid UNiagaraComponent* on success, nullptr on failure.
     */
	UNiagaraComponent* GetOrCreateLaunchNiagaraForSocket(
		const FName& SocketName,
		const FRotator& LaunchRotation,
		const FVector& LaunchLocation);


	/** Initialize static (one-time) launch VFX parameters on a newly created Niagara component. */
	void InitializeLaunchNiagaraStaticParams(UNiagaraComponent* NiagaraComp) const;

	void SetColorByShellTypeInitParams(UNiagaraComponent* NiagaraComp) const;
	void SetDirectSetColorOnTanklaunchSmokeInitParams(UNiagaraComponent* NiagaraComp) const;
	void SetDirectLifeTimeSizeScaleInitParams(UNiagaraComponent* NiagaraComp) const;

	/**
	 * @brief If the current WeaponData.ShellType differs from the last applied, push the new
	 *        shell color(s) to ALL cached launch Niagara components (both muzzle & ground smoke),
	 *        then remember the shell type. No-ops otherwise.
	 */
	void UpdateAllCachedLaunchColorsIfShellChanged();

	// --- cached pooled Niagara per socket (launch/muzzle system) ---
	// Lifetime-owned by the weapon; components are attached to MeshComponent at the socket.
	UPROPERTY()
	TMap<FName, TWeakObjectPtr<UNiagaraComponent>> M_LaunchNiagaraBySocket;

	// --- last shell used to initialize colors on cached launch systems ---
	UPROPERTY()
	EWeaponShellType M_LastShellTypeForLaunchVfx = EWeaponShellType::Shell_None;

	// --------------------------- END Niagara Launch Caching ---------------------------

	// Infantry small arms draw their flash and smoke through the shared muzzle batcher; see InitSmallArmsMuzzle.
	UPROPERTY()
	FWeaponStateSmallArmsMuzzle M_SmallArmsMuzzle;

	// Picks the muzzle class once on init; stays None for weapons that keep their own launch effect.
	void InitSmallArmsMuzzle();

	/**
	 * @brief Hands the shot to the small arms muzzle batcher when this weapon is drawn by it.
	 * @param FireDirection Direction the barrel points.
	 * @param LaunchLocation World location of the barrel end.
	 * @return True when the shot needs no launch effect of its own: drawn by the batcher, or hidden by the fog of war.
	 */
	bool TryDrawBatchedSmallArmsMuzzle(const FVector& FireDirection, const FVector& LaunchLocation);

	USmallArmsMuzzleVfxBatcher* GetSmallArmsMuzzleBatcher();

	// A SingleBurst round after the first: batched small arms flash on every round, other weapons keep one effect per burst.
	void DrawBatchedSmallArmsMuzzleForBurstRound();


	// Name of the weapon to access data in the player controller.
	UPROPERTY()
	EWeaponName M_WeaponName;

	// Determines how the weapon handles launch effects and the amount of bullets fired.
	UPROPERTY()
	EWeaponFireMode M_WeaponFireMode;

	// The current magazine capacity of the weapon orignally set to the max capacity in the weapon data.
	UPROPERTY()
	int32 M_CurrentMagCapacity = 0;
	friend struct FRTSOwnerView;
	// Present even for a stopped timer while this mount has an owner row.
	TSharedPtr<struct FRTSOwnerMagazine> M_NetMagazine;
	float NetCopy_ReloadProgress() const;

	UPROPERTY()
	bool bM_IsOnCooldown = false;

	UPROPERTY()
	bool bM_IsReloading = false;

	// If set to false then onRandomBurst will not create a shell casing effect for each single bullet fired
	// but only at the beginning of the burst.
	UPROPERTY()
	bool bM_CreateShellCaseOnEachRandomBurst = false;

	// Set once the running random burst has played its launch sound (FWeaponData::bPlayLaunchSoundOncePerBurst).
	bool bM_BurstLaunchSoundPlayed = false;


	FTimerHandle M_WeaponTimerHandle;
	// Bound to the cooldown function when Init.
	FTimerDelegate M_CoolDownDel;
	// Bound to the reload function when Init.
	FTimerDelegate M_ReloadDel;
	// Bound to the SingleBurst function if this weapon is on SingleBurst mode.
	FTimerDelegate M_BurstModeDel;

	// Amount of bullets left in current (ongoing) burst.
	int32 M_AmountLeftInBurst = 0;

	int32 M_MaxBurstAmount = 0;
	int32 M_MinBurstAmount = 0;
	float M_BurstCooldown = 0.0f;

	/**
	 * @brief Sets up the penetration data for the weapon in the damage event.
	 * @param ArmorPen The armor penetration value of the weapon.
	 */
	void SetupPenetrationData(
		const float ArmorPen);

	// Sets a timer to reload the weapon.
	void Reload();

	// When the reload timer finishes.
	void OnReloadFinished();

	// Sets up the cooldown timer for the weapon.
	void CoolDown();

	// When the cooldown timer finishes.
	void OnCoolDownFinished();

	/**
	 * @param BaseTime How long the base time is. 
	 * @param FluxPercentage The percentage of fluctuation.
	 * @return A randomized time value within the specified range.
	 */
	float GetTimeWithFlux(float BaseTime, int32 FluxPercentage) const;

	void UpdateWeaponDataForOwningPlayer(const EWeaponName WeaponNameObtainValues, const int32 OwningPlayerOfWeapon);

	// Starts the weapon timer with burst
	void InitSingleBurstMode();

	// Fires the weapon, reduces current burst and mag and checks
	// if this was the last burst in this mode; if so stops burst mode.
	void OnSingleBurst();

	void InitRandomBurst();

	void OnRandomBurst();

	// Will cooldown the weapon if no more bullets are left in the mag.
	void OnStopBurstMode();

	void InitWeaponMode(
		const EWeaponFireMode FireMode,
		const uint32 MaxBurstAmount,
		const uint32 MinBurstAmount,
		const float BurstCooldown);
};

// To provide parameters to initialise a direct hit weapon.
USTRUCT(Blueprintable, BlueprintType)
struct FInitWeaponStateDirectHit
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	int32 OwningPlayer = 0;

	// FName because EWeaponName is uint32 and so not Blueprint-exposable; resolve it with GetWeaponNameEnum().
	// Keep the default at T26_Mg: Blueprints that left the pin at its default rely on it.
	UPROPERTY(BlueprintReadWrite, EditAnywhere, meta = (GetOptions = "RTSBlueprintFunctionLibrary.GetWeaponNameOptions"))
	FName WeaponName = FName(TEXT("T26_Mg"));

	EWeaponName GetWeaponNameEnum() const { return Global_GetWeaponNameFromFName(WeaponName); }

	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	EWeaponFireMode WeaponBurstMode = EWeaponFireMode::Single;

	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	TScriptInterface<IWeaponOwner> WeaponOwner;

	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	UMeshComponent* MeshComponent = nullptr;

	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	FName FireSocketName = NAME_None;

	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	FWeaponVFX WeaponVFX;

	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	FWeaponShellCase WeaponShellCase;

	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	float BurstCooldown = 0.0f;

	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	int32 SingleBurstAmountMaxBurstAmount = 1;

	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	int32 MinBurstAmount = 1;

	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	bool CreateShellCasingOnEveryRandomBurst = false;
};

/**
 * @brief Implements FireWeaponSystem with a direct hit system.
 */
UCLASS()
class RTS_SURVIVAL_API UWeaponStateDirectHit : public UWeaponState
{
	GENERATED_BODY()

public:
	void InitDirectHitWeapon(
		const int32 NewOwningPlayer,
		const int32 NewWeaponIndex,
		const EWeaponName NewWeaponName,
		const EWeaponFireMode NewWeaponBurstMode,
		TScriptInterface<IWeaponOwner> NewWeaponOwner,
		UMeshComponent* NewMeshComponent,
		const FName NewFireSocketName,
		UWorld* NewWorld,
		FWeaponVFX NewWeaponVFX,
		FWeaponShellCase NewWeaponShellCase,
		const float NewBurstCooldown = 0.0f,
		const int32 NewSingleBurstAmountMaxBurstAmount = 0,
		const int32 NewMinBurstAmount = 0,
		const bool bNewCreateShellCasingOnEveryRandomBurst = false);

protected:
	// If target actor is RTS valid then fire direct hit.
	virtual void FireWeaponSystem() override final;

private:
	/**
	 * @brief Determines with random if the weapon will hit the target depending on accuracy.
	 * @param HitActor The actor that the weapon will try to hit.
	 * @pre Assumes that HitActor is RTS valid, assumes that WeaponOwner is valid.
	 */
	void FireDirectHit(AActor* HitActor);
};


// To provide parameters to initialise a trace weapon.
USTRUCT(Blueprintable, BlueprintType)
struct FInitWeaponStatTrace : public FInitWeaponStateDirectHit
{
	GENERATED_BODY()


	// Affects the visual of the projectile fired.
	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	int32 TraceProjectileType = 1;
};


/**
 * @brief Implements FireWeaponSystem with a trace system.
 */
UCLASS()
class RTS_SURVIVAL_API UWeaponStateTrace : public UWeaponState
{
	GENERATED_BODY()

public:
	UWeaponStateTrace();

	void InitTraceWeapon(
		const int32 NewOwningPlayer,
		const int32 NewWeaponIndex,
		const EWeaponName NewWeaponName,
		const EWeaponFireMode NewWeaponBurstMode,
		TScriptInterface<IWeaponOwner> NewWeaponOwner,
		UMeshComponent* NewMeshComponent,
		const FName NewFireSocketName,
		UWorld* NewWorld,
		FWeaponVFX NewWeaponVFX,
		FWeaponShellCase NewWeaponShellCase,
		const float NewBurstCooldown = 0.0f,
		const int32 NewSingleBurstAmountMaxBurstAmount = 0,
		const int32 NewMinBurstAmount = 0,
		const bool bNewCreateShellCasingOnEveryRandomBurst = false,
		const int32 TraceProjectileType = 1);

	void SetupProjectileManager(ASmallArmsProjectileManager* ProjectileManager);

protected:
	virtual void FireWeaponSystem() override;

	/** @note protected as also used by multi trace weapon version */
	void OnAsyncTraceComplete(
		FTraceDatum& TraceDatum,
		const float ProjectileLaunchTime,
		const FVector& LaunchLocation,
		const FVector& TraceEnd,
		TArray<TWeakObjectPtr<UPrimitiveComponent>> IgnoredShieldComponents = {});

	// False when a subclass fires the pooled tracer itself (aircraft strafe gun: tracer at once, impact on arrival).
	virtual bool GetFiresTracerOnTraceComplete() const { return true; }

	// Draw the resolved shot with the projectile pool unless the mount supplies its own tracer.
	virtual void FireTracerProjectile(const FVector& LaunchLocation, const FVector& EndLocation,
	                          const float ProjectileLaunchTime) const;

	// Null until the projectile manager has loaded.
	ASmallArmsProjectileManager* GetTraceProjectileManager() const { return M_ProjectileManager.Get(); }

	/**
	 * @brief Resolves a trace that hit an RTS actor: penetration, damage and impact; the sniper overrides it to kill
	 * infantry outright.
	 * @param TraceHit The blocking hit of the trace.
	 * @param OutEndLocation [out] Where the visual tracer ends.
	 * @param ImpactRotation Impact orientation aligned with the surface normal.
	 * @param SurfaceTypeHit Picks the impact effect and sound.
	 */
	virtual void OnAsyncTraceHitValidActor(const FHitResult& TraceHit, FVector& OutEndLocation,
	                                       const FRotator& ImpactRotation, const ERTSSurfaceType SurfaceTypeHit);

	/**
	 * @brief Draws a trace hit with the centralised trace impact system; the impact systems configured on
	 * the weapon are ignored, only its impact sound is used. Falls back to the weapon's own when not available.
	 * @param HitLocation Where the trace hit.
	 * @param HitSurface Picks the effect and the sound.
	 * @param ImpactNormal Surface normal the effect is oriented along.
	 * @param ImpactRotation Same orientation as a rotator, for the fallback.
	 */
	void CreateTraceImpact(
		const FVector& HitLocation,
		const ERTSSurfaceType HitSurface,
		const FVector& ImpactNormal,
		const FRotator& ImpactRotation);

private:
	/**
	 * @brief Spawns a trace from the provided location using the collision channel of this weapon state.
	 * @pre WeaponOwner is valid.
	 */
	void FireTrace(const FVector& Direction);

	/**
	 * @brief Continues a hitscan after a pass-through shield without allowing that shield to block armor behind it.
	 * @param ShieldHit Shield surface hit that supplies the continuation point and ignored component.
	 * @param ProjectileLaunchTime Original shot time retained for the visual projectile.
	 * @param LaunchLocation Original muzzle location retained for the visual projectile.
	 * @param TraceEnd Original hitscan endpoint.
	 * @param IgnoredShieldComponents Shield meshes already crossed by this shot.
	 * @return True when the continuation trace was submitted.
	 */
	bool ContinueTracePastShield(
		const FHitResult& ShieldHit,
		float ProjectileLaunchTime,
		const FVector& LaunchLocation,
		const FVector& TraceEnd,
		TArray<TWeakObjectPtr<UPrimitiveComponent>> IgnoredShieldComponents);


	TWeakObjectPtr<ASmallArmsProjectileManager> M_ProjectileManager;

	// Type of projectile used for the trace; alters visuals.
	int32 M_TraceProjectileType = 1;

	/**
	 *  
	 * @param HitResult 
	 * @param HitActor The actor hit.
	 */
	inline void OnActorPenArmor(const FHitResult& HitResult, AActor* HitActor);

	void OnAsyncTraceNoHit(const FVector& TraceEnd);

	// Same as CreateTraceImpact, for a trace that did not penetrate the armor it hit.
	void CreateTraceBounce(const FVector& HitLocation, const FVector& ImpactNormal, const FRotator& ImpactRotation);

	// Null when the centralised trace impact drawing cannot be used.
	UTraceImpactVfxBatcher* GetReadyTraceImpactVfxBatcher() const;
};

USTRUCT(Blueprintable, BlueprintType)
struct FInitWeaponStateProjectile : public FInitWeaponStateDirectHit
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	EProjectileNiagaraSystem ProjectileSystem = EProjectileNiagaraSystem::TankShell;
};

/** Designer settings for the two-stage railway-cannon flight path. */
USTRUCT(BlueprintType)
struct FRailwayCannonWeaponSettings
{
	GENERATED_BODY()

	// The projectile switches to direct flight after climbing this far above its launch socket.
	UPROPERTY(BlueprintReadWrite, EditAnywhere, meta=(ClampMin="0.0", UIMin="0.0", Units="cm"))
	float TransitionHeightAboveLaunch = 500.0f;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, meta=(ClampMin="0.1", UIMin="0.1"))
	float LaunchStageSpeedMultiplier = 1.0f;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, meta=(ClampMin="0.1", UIMin="0.1"))
	float DirectStageSpeedMultiplier = 1.0f;
};

/** TurretsMaster-only setup data for a railway cannon weapon. */
USTRUCT(Blueprintable, BlueprintType)
struct FInitWeaponStateRailwayCannon : public FInitWeaponStateProjectile
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	FRailwayCannonWeaponSettings RailwayCannonSettings;
};

USTRUCT(Blueprintable, BlueprintType)
struct FInitWeaponStateRailgun
{
	GENERATED_BODY()

	// Base projectile setup used by the railgun weapon state.
	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	FInitWeaponStateProjectile ProjectileWeaponParameters;

	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	TObjectPtr<USoundBase> ReloadSound = nullptr;

	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	TObjectPtr<USoundAttenuation> ReloadSoundAttenuation = nullptr;

	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	TObjectPtr<USoundConcurrency> ReloadSoundConcurrency = nullptr;

	// Applied after base weapon data has been loaded from game state.
	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	float ProjectileSpeedMultiplier = 1.0f;

	// Armor penetration retained after a successful over-penetration.
	UPROPERTY(BlueprintReadWrite, EditAnywhere, meta=(ClampMin="0.0", ClampMax="1.0", UIMin="0.0", UIMax="1.0"))
	float PostPenArmorPenCarryOver = 0.8f;

	// Over-penetration is allowed only when required penetration is at or below this percentage.
	UPROPERTY(BlueprintReadWrite, EditAnywhere, meta=(ClampMin="0.0", ClampMax="1.0", UIMin="0.0", UIMax="1.0"))
	float FloorArmorPenPercentageNeededAllowOverpen = 0.5f;

	// Seconds the weapon charges before every shot (coilgun); 0 fires instantly. Only used with single fire mode.
	// The owner is told through IWeaponOwner::OnWeaponChargeUpStarted so it can animate the charge.
	UPROPERTY(BlueprintReadWrite, EditAnywhere, meta=(ClampMin="0.0", UIMin="0.0"))
	float ChargeUpTime = 0.f;

	// Played at the weapon when a charge-up starts; uses the reload sound attenuation and concurrency.
	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	TObjectPtr<USoundBase> ChargeUpSound = nullptr;
};

USTRUCT(BlueprintType)
struct FArchProjectileSettings
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	float ApexHeightMultiplier = 1.0f;

	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	float ApexHeightOffset = 0.0f;

	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	float MinApexOffset = 0.0f;

	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	float CurvatureVerticalVelocityMultiplier = 1.0f;

	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	USoundBase* DescentSound = nullptr;

	// Raise the arc over walls and buildings on its path, as squad grenades do (the Rifle-Grenade Gunner kit).
	// Off for mortars and the roof launchers: those lob at their own apex and land on the wall in between.
	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	bool bRaiseArcOverObstacles = false;

	// The projectile leaves this long after the shot, for a thrower whose fire animation first has to swing. The arc
	// starts where the launch socket is by then.
	UPROPERTY(BlueprintReadWrite, EditAnywhere, meta = (ClampMin = "0"))
	float LaunchDelaySeconds = 0.f;

	// Optional mesh that flies instead of a tank shell (the Fasswerfer's fuel drum). Only seen with a projectile
	// system that draws a mesh, so set the weapon's ProjectileSystem to AttachedRocket.
	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	TObjectPtr<UStaticMesh> ProjectileMesh = nullptr;
};

USTRUCT(BlueprintType)
struct FSplitterArcWeaponSplitSettings
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, EditAnywhere, meta=(ClampMin="1", UIMin="1"))
	int32 SplitProjectileCount = 3;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, meta=(ClampMin="0.0", UIMin="0.0"))
	float SplitSpreadRadius = 250.0f;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, meta=(ClampMin="0.0", UIMin="0.0"))
	float SplitCalibreMultiplier = 1.0f;

	// The split multipliers below apply on top of the shell-adjusted stats (the shell type's multipliers, as the main
	// shell gets them), so 1.0 = the same value as the main shell when fired.
	UPROPERTY(BlueprintReadWrite, EditAnywhere, meta=(ClampMin="0.0", UIMin="0.0"))
	float SplitDamageMultiplier = 1.0f;

	// Pen and pen at max range of each split shell, e.g. 0.5 = half the main shell's pen.
	UPROPERTY(BlueprintReadWrite, EditAnywhere, meta=(ClampMin="0.0", UIMin="0.0"))
	float SplitArmorPenMultiplier = 1.0f;

	// Scales shrapnel range, damage and pen together; for a fraction F of the blast area use sqrt(F) (1/6 -> 0.408).
	UPROPERTY(BlueprintReadWrite, EditAnywhere, meta=(ClampMin="0.0", UIMin="0.0"))
	float SplitAoeMultiplier = 1.0f;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, meta=(ClampMin="0.0", UIMin="0.0"))
	float SplitProjectileSpeedMultiplierMin = 0.85f;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, meta=(ClampMin="0.0", UIMin="0.0"))
	float SplitProjectileSpeedMultiplierMax = 1.15f;

	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	TObjectPtr<USoundBase> SplitSound = nullptr;

	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	TObjectPtr<USoundAttenuation> SplitSoundAttenuation = nullptr;

	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	TObjectPtr<USoundConcurrency> SplitSoundConcurrency = nullptr;

	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	TObjectPtr<UNiagaraSystem> SplitNiagaraSystem = nullptr;

	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	TObjectPtr<UNiagaraSystem> SplitProjectileImpactNiagaraSystem = nullptr;
};

USTRUCT(BlueprintType)
struct FSplitterArcWeaponSettings
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	FArchProjectileSettings ArchSettings;

	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	FSplitterArcWeaponSplitSettings SplitSettings;
};


/** @brief Fires pooled shells and supplies the same weapon presentation for remote launches. */
UCLASS()
class UWeaponStateProjectile : public UWeaponState
{
	GENERATED_BODY()
	friend class AProjectile;
public:
	void PlayFireShake();
	void InitProjectileWeapon(
		const int32 NewOwningPlayer,
		const int32 NewWeaponIndex,
		const EWeaponName NewWeaponName,
		const EWeaponFireMode NewWeaponBurstMode,
		TScriptInterface<IWeaponOwner> NewWeaponOwner,
		UMeshComponent* NewMeshComponent,
		const FName NewFireSocketName,
		UWorld* NewWorld,
		EProjectileNiagaraSystem ProjectileNiagaraSystem,
		FWeaponVFX NewWeaponVFX,
		FWeaponShellCase NewWeaponShellCase,
		const float NewBurstCooldown = 0.0f,
		const int32 NewSingleBurstAmountMaxBurstAmount = 0,
		const int32 NewMinBurstAmount = 0,
		const bool bNewCreateShellCasingOnEveryRandomBurst = false);
	/**
	 * Notifies weapon owner of the killed actor.
	 * @param KilledActor The actor that was killed by the projectile.
	 */
	void OnProjectileKilledActor(AActor* KilledActor) const;

	void OnProjectileHit(const bool bBounced) const;


	void SetupProjectileManager(ASmallArmsProjectileManager* ProjectileManager);


	void CopyStateFrom(const UWeaponStateProjectile* Other);

protected:
	virtual void FireWeaponSystem() override;
	virtual bool GetCanArmorOverPenetrate() const;
	virtual float GetPostPenArmorPenCarryOver() const;
	virtual float GetFloorArmorPenPercentageNeededAllowOverpen() const;

	bool GetIsValidProjectileManager() const;
	bool GetIsValidCameraShakeSubsystem() const;
	bool GetIsValidOwningActorOptimizationComponent() const;

	ASmallArmsProjectileManager* GetProjectileManager() const;

	EProjectileNiagaraSystem GetProjectileNiagaraSystem() const;

	/**
	 * @brief Reuses the normal projectile damage, penetration, pooling, and VFX setup for specialized flight paths.
	 * @param ShellAdjustedData Weapon data after applying the selected shell type.
	 * @param Projectile Pooled projectile to initialize.
	 * @param LaunchLocation World-space launch location.
	 * @param LaunchRotation World-space initial launch rotation.
	 */
	void FireProjectileWithShellAdjustedStats(
		const FWeaponData& ShellAdjustedData,
		AProjectile* Projectile,
		const FVector& LaunchLocation,
		const FRotator& LaunchRotation);

private:
	// Determines the type of projectile niagara system to set.
	UPROPERTY()
	EProjectileNiagaraSystem M_ProjectileNiagaraSystem;

	UPROPERTY()
	TWeakObjectPtr<URTSCameraShakeSubsystem> M_CameraShakeSubsystem;

	UPROPERTY()
	TWeakObjectPtr<URTSOptimizer> M_OwningActorOptimizationComponent;

	inline bool IsWeaponLargeEnoughForCameraShake() const
	{
		return WeaponData.WeaponCalibre >= DeveloperSettings::Optimization::MinCalibreCameraShake;
	}

	TWeakObjectPtr<ASmallArmsProjectileManager> M_ProjectileManager;

	virtual void FireProjectile(const FVector& TargetDirection);

};

/**
 * @brief Fires pooled projectiles along the socket direction before redirecting them straight at an aimed point.
 */
UCLASS()
class UWeaponStateRailwayCannon : public UWeaponStateProjectile
{
	GENERATED_BODY()

public:
	/**
	 * @brief Keeps railway-cannon setup isolated to the turret path while reusing normal projectile combat data.
	 * @param NewWeaponIndex Index assigned by the owning TurretsMaster.
	 * @param NewWorld World used by weapon and projectile timers.
	 * @param RailwayCannonParameters Base projectile data and two-stage flight settings.
	 */
	void InitRailwayCannonWeapon(
		int32 NewWeaponIndex,
		UWorld* NewWorld,
		const FInitWeaponStateRailwayCannon& RailwayCannonParameters);

protected:
	virtual void FireWeaponSystem() override;

private:
	UPROPERTY()
	FRailwayCannonWeaponSettings M_RailwayCannonSettings;

	void FireRailwayCannonProjectile(const FVector& RawTargetLocation);
};

/**
 * @brief Projectile-derived weapon state used for railguns with custom reload audio and speed scaling.
 */
UCLASS()
class URailgunWeaponState : public UWeaponStateProjectile
{
	GENERATED_BODY()

public:
	void InitRailgunWeapon(
		const int32 NewWeaponIndex,
		UWorld* NewWorld,
		const FInitWeaponStateRailgun& RailgunParameters);
	/** @brief Guest: the coils start to charge on the host, or stop without a shot. */
	void NetCopy_Charge(bool bStarted);

protected:
	virtual void OnReloadFinished_PostReload() override;
	virtual bool GetCanArmorOverPenetrate() const override;
	virtual float GetPostPenArmorPenCarryOver() const override;
	virtual float GetFloorArmorPenPercentageNeededAllowOverpen() const override;

	// Charge-up: the launch effect starts the charge, the shot itself is fired when the charge completes.
	virtual void CreateLaunchVfx(const FVector& LaunchLocation, const FVector& ForwardVector,
	                             const bool bCreateShellCase = true) override;
	virtual void FireWeaponSystem() override;
	virtual bool GetShouldPlayWeaponAnimationBeforeFire() const override;
	virtual void OnStopFire() override;
	virtual void BeginDestroy() override;

private:
	bool GetUsesChargeUp() const;
	void StartChargeUp();
	void ShowChargeUp();
	void OnChargeUpComplete();
	void CancelChargeUp();

	UPROPERTY()
	TObjectPtr<USoundBase> M_ChargeUpSound = nullptr;

	float M_ChargeUpTime = 0.f;
	bool bM_IsChargingUp = false;
	FTimerHandle M_ChargeUpTimerHandle;

	UPROPERTY()
	TObjectPtr<USoundBase> M_ReloadSound = nullptr;

	UPROPERTY()
	TObjectPtr<USoundAttenuation> M_ReloadSoundAttenuation = nullptr;

	UPROPERTY()
	TObjectPtr<USoundConcurrency> M_ReloadSoundConcurrency = nullptr;

	UPROPERTY()
	float M_PostPenArmorPenCarryOver = 0.8f;

	UPROPERTY()
	float M_FloorArmorPenPercentageNeededAllowOverpen = 0.5f;
};

USTRUCT(Blueprintable, BlueprintType)
struct FInitWeaponStateArchProjectile : public FInitWeaponStateProjectile
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	FArchProjectileSettings ArchSettings;
};

USTRUCT(Blueprintable, BlueprintType)
struct FInitWeaponStateSplitterArchProjectile : public FInitWeaponStateProjectile
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	FSplitterArcWeaponSettings SplitterSettings;
};


/**
 * @brief Weapon state that fires arching projectiles.
 */
UCLASS()
class UWeaponStateArchProjectile : public UWeaponStateProjectile
{
	GENERATED_BODY()
	friend class AProjectile;

public:
	/**
	 * @brief Initializes an arch projectile weapon using pooled projectile data and arch settings.
	 * @param NewOwningPlayer Player index owning the weapon.
	 * @param NewWeaponIndex Weapon array index on the owner.
	 * @param NewWeaponName Identifier for this weapon.
	 * @param NewWeaponBurstMode Burst mode configuration.
	 * @param NewWeaponOwner Interface to the weapon owner.
	 * @param NewMeshComponent Mesh used to anchor the fire socket.
	 * @param NewFireSocketName Socket the projectile spawns from.
	 * @param NewWorld World context for spawning.
	 * @param ProjectileNiagaraSystem Niagara system used for the projectile VFX.
	 * @param NewWeaponVFX VFX configuration for the weapon.
	 * @param NewWeaponShellCase Shell casing configuration.
	 * @param NewBurstCooldown Cooldown between bursts.
	 * @param NewSingleBurstAmountMaxBurstAmount Burst count settings.
	 * @param NewMinBurstAmount Minimum burst shots.
	 * @param bNewCreateShellCasingOnEveryRandomBurst Should spawn shell casing each random burst.
	 * @param NewArchSettings Arch tuning settings for the projectile path.
	 */
	void InitArchProjectileWeapon(
		const int32 NewOwningPlayer,
		const int32 NewWeaponIndex,
		const EWeaponName NewWeaponName,
		const EWeaponFireMode NewWeaponBurstMode,
		TScriptInterface<IWeaponOwner> NewWeaponOwner,
		UMeshComponent* NewMeshComponent,
		const FName NewFireSocketName,
		UWorld* NewWorld,
		const EProjectileNiagaraSystem ProjectileNiagaraSystem,
		FWeaponVFX NewWeaponVFX,
		FWeaponShellCase NewWeaponShellCase,
		const float NewBurstCooldown = 0.0f,
		const int32 NewSingleBurstAmountMaxBurstAmount = 0,
		const int32 NewMinBurstAmount = 0,
		const bool bNewCreateShellCasingOnEveryRandomBurst = false,
		const FArchProjectileSettings& NewArchSettings = FArchProjectileSettings());

	/** Told right after a shell has left in its arc; also on the machine of a co-op guest, with the shell it draws. */
	DECLARE_DELEGATE_OneParam(FOnArchShellLaunched, const AProjectile& /*Shell*/);
	FOnArchShellLaunched OnShellLaunched;

protected:
	virtual void FireWeaponSystem() override;

private:
	UPROPERTY()
	FArchProjectileSettings M_ArchSettings;

	/** Fires at the target of now; one timer per projectile, so a burst keeps its rhythm. */
	void FireAfterDelay();

	// Now takes a target *location* instead of a direction.
	void FireProjectile(const FVector& TargetLocation);


	/**
	 * @brief Fires a projectile with the provided stats.
	 * @param ShellAdjustedData The data of the weapon adjusted for the shell type.
	 * @param Projectile The spawned projectile assumed to be valid.
	 * @param LaunchLocation Location the projectile starts from.
	 * @param LaunchRotation The Rotation the projectile should take.
	 * @param TargetLocation The adjusted target location.
	 */
	FORCEINLINE void FireProjectileWithShellAdjustedStats(const FWeaponData& ShellAdjustedData,
	                                                      AProjectile* Projectile,
	                                                      const FVector& LaunchLocation,
	                                                      const FRotator& LaunchRotation,
	                                                      const FVector& TargetLocation);
};

/**
 * @brief Weapon state that launches one arcing projectile and splits it into pooled child projectiles at apex.
 */
UCLASS()
class UWeaponStateSplitterArchProjectile : public UWeaponStateProjectile
{
	GENERATED_BODY()
	friend class AProjectile;

public:
	/**
	 * @brief Initializes a splitter arc weapon so split logic is fully data driven from one setup call.
	 * @param NewOwningPlayer Player index owning the weapon.
	 * @param NewWeaponIndex Weapon array index on the owner.
	 * @param NewWeaponName Identifier for this weapon.
	 * @param NewWeaponBurstMode Burst mode configuration.
	 * @param NewWeaponOwner Interface to the weapon owner.
	 * @param NewMeshComponent Mesh used to anchor the fire socket.
	 * @param NewFireSocketName Socket the projectile spawns from.
	 * @param NewWorld World context for spawning.
	 * @param ProjectileNiagaraSystem Niagara system used for base projectile VFX.
	 * @param NewWeaponVFX VFX configuration for the weapon.
	 * @param NewWeaponShellCase Shell casing configuration.
	 * @param NewBurstCooldown Cooldown between bursts.
	 * @param NewSingleBurstAmountMaxBurstAmount Burst count settings.
	 * @param NewMinBurstAmount Minimum burst shots.
	 * @param bNewCreateShellCasingOnEveryRandomBurst Should spawn shell casing each random burst.
	 * @param NewSplitterSettings Settings for arc and split child projectile behaviour.
	 */
	void InitSplitterArchProjectileWeapon(
		const int32 NewOwningPlayer,
		const int32 NewWeaponIndex,
		const EWeaponName NewWeaponName,
		const EWeaponFireMode NewWeaponBurstMode,
		TScriptInterface<IWeaponOwner> NewWeaponOwner,
		UMeshComponent* NewMeshComponent,
		const FName NewFireSocketName,
		UWorld* NewWorld,
		const EProjectileNiagaraSystem ProjectileNiagaraSystem,
		FWeaponVFX NewWeaponVFX,
		FWeaponShellCase NewWeaponShellCase,
		const float NewBurstCooldown = 0.0f,
		const int32 NewSingleBurstAmountMaxBurstAmount = 0,
		const int32 NewMinBurstAmount = 0,
		const bool bNewCreateShellCasingOnEveryRandomBurst = false,
		const FSplitterArcWeaponSettings& NewSplitterSettings = FSplitterArcWeaponSettings());

	/**
	 * @brief Stat package of one split child shell: the source data with the shell-type multipliers applied (the same
	 * rule as the main shell: AP, APHE, railgun and fire shells are not adjusted), then the split multipliers.
	 * The projectile speed is rolled between the split speed multipliers.
	 * @param SourceWeaponData Raw weapon data of the splitter weapon (before shell-type multipliers).
	 * @param SplitSettings Split multipliers to apply on top of the shell-adjusted data.
	 * @return Stats for one split child projectile.
	 */
	static FWeaponData BuildSplitProjectileDataFromSettings(const FWeaponData& SourceWeaponData,
	                                                        const FSplitterArcWeaponSplitSettings& SplitSettings);

protected:
	virtual void FireWeaponSystem() override;
	virtual void CreateWeaponImpact(const FVector& HitLocation, const ERTSSurfaceType HitSurface,
	                                const FRotator& ImpactRotation = FRotator::ZeroRotator) override;

private:
	UPROPERTY()
	FSplitterArcWeaponSettings M_SplitterSettings;

	// Dedicated impact pool so split child projectiles can each use their own impact emitter instance.
	UPROPERTY()
	FWeaponImpactPool M_SplitProjectileImpactPool;

	void FireProjectile(const FVector& TargetLocationRaw);

	void SpawnSplitProjectilesAtApex(const FVector SplitLocation,
	                                 const FVector OriginalTargetLocation,
	                                 AProjectile* MainProjectile);

	void SpawnSplitEffects(const FVector& SplitLocation) const;

	FWeaponData BuildSplitProjectileData(const FWeaponData& SourceWeaponData) const;

	FVector BuildSplitTargetLocation(const FVector& OriginalTargetLocation) const;

	float CalculateArcTimeToApex(const FVector& LaunchLocation, const FVector& TargetLocation) const;

	/**
	 * @brief Initializes and launches a child projectile using split-adjusted stats.
	 * @param SplitProjectileData Base stat package after split multipliers.
	 * @param SpawnedProjectile Dormant projectile taken from the shared pool.
	 * @param LaunchLocation Split location used as launch origin.
	 * @param TargetLocation Child target location generated by split spread settings.
	 */
	void LaunchSplitProjectile(const FWeaponData& SplitProjectileData,
	                           AProjectile* SpawnedProjectile,
	                           const FVector& LaunchLocation,
	                           const FVector& TargetLocation);
};

USTRUCT(Blueprintable, BlueprintType)
struct FRocketWeaponSettings
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	UStaticMesh* RocketMesh = nullptr;

	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	TArray<FName> FireSocketNames;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, meta=(ClampMin="0.0", UIMin="0.0"))
	float RandomSwingYawDeviationMin = 0.0f;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, meta=(ClampMin="0.0", UIMin="0.0"))
	float RandomSwingYawDeviationMax = 0.0f;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, meta=(ClampMin="0.1", UIMin="0.1"))
	float StraightSpeedMlt = 1.0f;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, meta=(ClampMin="0.1", UIMin="0.1"))
	float InCurveSpeedMlt = 1.0f;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, meta=(ClampMin="1.0", ClampMax="100.0", UIMin="1.0", UIMax="100.0"))
	float RandomSwingStrength = 50.0f;

	/**
	 * @brief Shows one RocketMesh instance on every launch socket and hides it when that socket fires; all come back
	 * on reload. The instances follow the bone of the first launch socket (pitching racks), so keep every launch
	 * socket on that one bone. The magazine becomes the number of instances.
	 */
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category="Attached Rockets")
	bool bSetupWithAttachedRocketsMesh = false;

	/**
	 * Only used when FireSocketNames is empty: every socket of the weapon mesh whose name contains this text becomes a
	 * launch socket, sorted by name with numeric suffixes in order (RKT_0, RKT_1 ... RKT_10). Prefer FireSocketNames:
	 * its order is the firing order.
	 */
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category="Attached Rockets",
		meta=(EditCondition="bSetupWithAttachedRocketsMesh"))
	FName AttachedRocketsSocketNameFilter = NAME_None;

	// Offset in each launch socket's local space at which its rocket instance is placed.
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category="Attached Rockets",
		meta=(EditCondition="bSetupWithAttachedRocketsMesh"))
	FVector LocalSocketAttachOffset = FVector::ZeroVector;

	// Scale of each rocket instance.
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category="Attached Rockets",
		meta=(EditCondition="bSetupWithAttachedRocketsMesh"))
	FVector RocketScale = FVector(1.0f);

	// Plain rockets on a turret only: aim ahead of a flying aircraft so the rocket and the aircraft meet. Needs
	// swing deviations of 0 (a straight flight) and the same speed multiplier in the curve and on the straight.
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category="Anti Air")
	bool bAimAheadOfAircraft = false;
};

USTRUCT(Blueprintable, BlueprintType)
struct FInitWeaponStateRocketProjectile : public FInitWeaponStateProjectile
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	FRocketWeaponSettings RocketSettings;
};

/**
 * Rail-launched rocket artillery (BM-13 Katyusha): each rocket runs straight along its launch socket's forward axis
 * for RailLength, then flies a ballistic arc that leaves in the rail's direction and lands on the target.
 * Defaults suit a 13.2 cm rocket off 5 m rails.
 */
USTRUCT(Blueprintable, BlueprintType)
struct FRailRocketWeaponSettings
{
	GENERATED_BODY()

	// Rocket mesh, launch sockets (firing order) and the attached hidable rockets; the swing settings are unused.
	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	FRocketWeaponSettings RocketSettings;

	/**
	 * Distance in cm the rocket travels straight along the launch socket's forward (X) axis, without gravity, before
	 * the free-flight arc starts. Measure it from the socket to the front end of the rail.
	 */
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category="Rail", meta=(ClampMin="0.0", UIMin="0.0", Units="cm"))
	float RailLength = 450.0f;

	/**
	 * Speed on the rail as a fraction of the shell-adjusted projectile speed. Lower reads as a heavy rocket sliding
	 * off the rail; the arc never flies slower than this (short shots fall faster instead).
	 */
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category="Rail", meta=(ClampMin="0.05", UIMin="0.05"))
	float RailExitSpeedMultiplier = 0.4f;

	/**
	 * Lowest elevation of the arc. If the rail is pitched flatter, the arc uses this elevation and the rocket visibly
	 * kinks up at the rail exit by the difference, so keep the rack pitched at or above this (20-35 degrees reads best).
	 */
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category="Arc",
		meta=(ClampMin="1.0", ClampMax="80.0", UIMin="1.0", UIMax="80.0", Units="Degrees"))
	float MinArcElevationDegrees = 15.0f;

	// Highest elevation of the arc; a steeper rail is flattened to this at the rail exit.
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category="Arc",
		meta=(ClampMin="1.0", ClampMax="85.0", UIMin="1.0", UIMax="85.0", Units="Degrees"))
	float MaxArcElevationDegrees = 60.0f;

	/**
	 * Gravity multiplier during the arc. Higher makes long shots land sooner (faster, flatter-looking flight); the
	 * arc is solved with it, so it does not change where the rocket lands.
	 */
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category="Arc", meta=(ClampMin="0.1", UIMin="0.1"))
	float ArcGravityScale = 1.25f;

	/**
	 * Cap on the solved arc speed as a multiple of the projectile speed. Above it (target almost on the line along the
	 * rail) the rocket falls back to the generic arced launch from the rail exit.
	 */
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category="Arc", meta=(ClampMin="0.1", UIMin="0.1"))
	float MaxArcSpeedMultiplier = 3.0f;

	/**
	 * Random +/- elevation per rocket. The arc is re-solved for it, so the rocket still lands on its target; it only
	 * varies apex height and flight time so a salvo does not fly in lockstep.
	 */
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category="Salvo",
		meta=(ClampMin="0.0", ClampMax="10.0", UIMin="0.0", UIMax="10.0", Units="Degrees"))
	float ElevationJitterDegrees = 1.5f;

	// Radius in cm of a random offset added to every rocket's (accuracy-deviated) target, so a ripple salvo spreads.
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category="Salvo", meta=(ClampMin="0.0", UIMin="0.0", Units="cm"))
	float TargetScatterRadius = 200.0f;

	/**
	 * Random +/- yaw and pitch kick when the rocket leaves the rail. Not aimed out, so the spread grows with range
	 * like real fin-stabilised rockets (about 1.5 m per degree at full range).
	 */
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category="Salvo",
		meta=(ClampMin="0.0", ClampMax="10.0", UIMin="0.0", UIMax="10.0", Units="Degrees"))
	float RailExitWobbleDegrees = 0.75f;

	/**
	 * Line salvo: sideways offset in cm of each launch socket's target, in FireSocketNames order, across the line from
	 * the launcher to the target (positive = right). {0, -450, 450} covers a strip. Empty = all aim at the target.
	 */
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category="Salvo")
	TArray<float> LateralTargetOffsets;
};

USTRUCT(Blueprintable, BlueprintType)
struct FInitWeaponStateRailRocket : public FInitWeaponStateProjectile
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	FRailRocketWeaponSettings RailRocketSettings;
};

UENUM(BlueprintType)
enum class EHomingMissileMotionType : uint8
{
	Spherical,
	Bezier,
	Wave
};

USTRUCT(BlueprintType)
struct FHomingMissileSphericalSettings
{
	GENERATED_BODY()

	/**
	 * Distance of the visible orbit away from the direct target line.
	 * Raise this when the missile should visibly spiral wider; lower it when the missile is missing because the orbit pulls too far away.
	 */
	UPROPERTY(BlueprintReadWrite, EditAnywhere, meta=(ClampMin="0.0", UIMin="0.0"))
	float OrbitRadius = 350.0f;

	/**
	 * How quickly the missile rotates around the direct target line, in degrees per second.
	 * Higher values create tighter-looking spinning motion; lower values make the orbit easier to read and less erratic.
	 */
	UPROPERTY(BlueprintReadWrite, EditAnywhere, meta=(ClampMin="0.0", UIMin="0.0"))
	float OrbitSpeedDegrees = 180.0f;

	/**
	 * Weight of the direct target direction compared to the orbit offset.
	 * Increase this when missiles need to correct harder toward enemies; decrease it when the spherical motion should be more dramatic.
	 */
	UPROPERTY(BlueprintReadWrite, EditAnywhere, meta=(ClampMin="0.0", UIMin="0.0"))
	float ForwardBlend = 0.7f;
};

USTRUCT(BlueprintType)
struct FHomingMissileBezierSettings
{
	GENERATED_BODY()

	/**
	 * How far in front of the launch direction the curve control point is placed.
	 * Higher values stretch the curve forward before it bends to the enemy; lower values make the missile turn toward the target sooner.
	 */
	UPROPERTY(BlueprintReadWrite, EditAnywhere, meta=(ClampMin="0.0", UIMin="0.0"))
	float ControlPointForwardDistance = 650.0f;

	/**
	 * Sideways distance of the curve control point from the direct launch-to-target line.
	 * Increase for a wider arcing shot; decrease when the missile overshoots because the side bend is too strong.
	 */
	UPROPERTY(BlueprintReadWrite, EditAnywhere, meta=(ClampMin="0.0", UIMin="0.0"))
	float ControlPointSideOffset = 450.0f;

	/**
	 * Vertical height added to the curve control point.
	 * Increase for a lofted missile silhouette; decrease when the missile climbs too much and cannot recover in time.
	 */
	UPROPERTY(BlueprintReadWrite, EditAnywhere, meta=(ClampMin="0.0", UIMin="0.0"))
	float ControlPointUpOffset = 250.0f;
};

USTRUCT(BlueprintType)
struct FHomingMissileWaveSettings
{
	GENERATED_BODY()

	/**
	 * Size of the side-to-side wave offset away from the direct target line.
	 * Raise this for a stronger swerving silhouette; lower it if the missile visually drifts too far from enemies.
	 */
	UPROPERTY(BlueprintReadWrite, EditAnywhere, meta=(ClampMin="0.0", UIMin="0.0"))
	float Amplitude = 260.0f;

	/**
	 * How often the missile completes wave oscillations while it is flying.
	 * Higher values make the path wiggle faster; lower values create slower and broader side-to-side motion.
	 */
	UPROPERTY(BlueprintReadWrite, EditAnywhere, meta=(ClampMin="0.0", UIMin="0.0"))
	float Frequency = 2.5f;

	/**
	 * Weight of the direct target direction compared to the wave offset.
	 * Increase this to keep wave missiles more reliable; decrease it when the wave motion should remain more pronounced.
	 */
	UPROPERTY(BlueprintReadWrite, EditAnywhere, meta=(ClampMin="0.0", UIMin="0.0"))
	float ForwardBlend = 0.85f;
};

USTRUCT(BlueprintType)
struct FHomingMissileWeaponSettings
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	FRocketWeaponSettings RocketSettings;

	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	FHomingMissileSphericalSettings SphericalSettings;

	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	FHomingMissileBezierSettings BezierSettings;

	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	FHomingMissileWaveSettings WaveSettings;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, meta=(ClampMin="1", UIMin="1"))
	int32 RetargetEveryTicks = 3;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, meta=(ClampMin="0.1", UIMin="0.1"))
	float HomingSpeedMultiplier = 1.0f;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, meta=(ClampMin="0.0", ClampMax="1.0", UIMin="0.0", UIMax="1.0"))
	float TurnResponsiveness = 0.28f;

	/**
	 * Randomized midpoint window where Bezier and spherical missiles may override into direct homing if too far off.
	 * A value of 10 samples once at launch between roughly 40% and 60% expected flight progress; wave missiles ignore it.
	 */
	UPROPERTY(BlueprintReadWrite, EditAnywhere, meta=(ClampMin="0.0", ClampMax="50.0", UIMin="0.0", UIMax="50.0", Units="Percent"))
	float DirectHomingSwitchMidpointWindowPercent = 10.0f;
};

USTRUCT(Blueprintable, BlueprintType)
struct FInitWeaponStateHomingMissile : public FInitWeaponStateProjectile
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	FHomingMissileWeaponSettings HomingMissileSettings;
};

USTRUCT(Blueprintable, BlueprintType)
struct FVerticalRocketWeaponSettings
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	UStaticMesh* RocketMesh = nullptr;

	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	TArray<FName> FireSocketNames;

	/**
	 * @brief When enabled launch sockets are discovered from RocketsToSpawnBaseMeshComponent sockets that contain SocketNameFilter.
	 */
	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	bool bSetupWithAttachedRocketsMesh = false;

	/** Base mesh component used to discover and spawn hideable rocket instances when bSetupWithAttachedRocketsMesh is true. */
	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	TWeakObjectPtr<UMeshComponent> RocketsToSpawnBaseMeshComponent = nullptr;

	/** Any socket containing this text on RocketsToSpawnBaseMeshComponent becomes a launch/instance socket. */
	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	FName AttachedRocketsSocketNameFilter = NAME_None;

	/**
	 * @brief Local offset from each launch socket used to place attached rocket instances for visual setup.
	 */
	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	FVector LocalSocketAttachOffset = FVector::ZeroVector;

	/**
	 * @brief Uniform/non-uniform scale applied to attached rocket instance component so designers can control rocket size.
	 */
	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	FVector RocketScale = FVector(1.0f);

	/**
	 * @brief Minimum vertical offset added to launch location to generate stage-1 apex.
	 */
	UPROPERTY(BlueprintReadWrite, EditAnywhere, meta=(ClampMin="1.0", UIMin="1.0"))
	float ApexZOffsetMin = 700.0f;

	/**
	 * @brief Maximum vertical offset added to launch location to generate stage-1 apex.
	 */
	UPROPERTY(BlueprintReadWrite, EditAnywhere, meta=(ClampMin="1.0", UIMin="1.0"))
	float ApexZOffsetMax = 1300.0f;

	/**
	 * @brief Minimum random cone angle used to offset apex horizontally while keeping chosen apex height.
	 */
	UPROPERTY(BlueprintReadWrite, EditAnywhere, meta=(ClampMin="0.0", UIMin="0.0", ClampMax="89.0", UIMax="89.0"))
	float RandomAngleOffsetMin = 0.0f;

	/**
	 * @brief Maximum random cone angle used to offset apex horizontally while keeping chosen apex height.
	 */
	UPROPERTY(BlueprintReadWrite, EditAnywhere, meta=(ClampMin="0.0", UIMin="0.0", ClampMax="89.0", UIMax="89.0"))
	float RandomAngleOffsetMax = 22.0f;

	/**
	 * @brief Curvature multiplier for stage-1 bezier. Values > 1 bend more, values < 1 flatten the curve.
	 */
	UPROPERTY(BlueprintReadWrite, EditAnywhere, meta=(ClampMin="0.1", UIMin="0.1"))
	float FirstStageBezierCurvature = 1.0f;

	/**
	 * @brief Distance in cm for stage-2 mini-arc before transitioning to final straight intercept.
	 */
	UPROPERTY(BlueprintReadWrite, EditAnywhere, meta=(ClampMin="50.0", UIMin="50.0"))
	float Stage2ArcDistance = 280.0f;

	/**
	 * @brief Upward offset in cm at the top of stage-2 mini-arc to soften direction changes.
	 */
	UPROPERTY(BlueprintReadWrite, EditAnywhere, meta=(ClampMin="0.0", UIMin="0.0"))
	float Stage2ArcHeight = 130.0f;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, meta=(ClampMin="0.1", UIMin="0.1"))
	float Stage1SpeedMultiplier = 1.0f;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, meta=(ClampMin="0.1", UIMin="0.1"))
	float Stage2ArcSpeedMultiplier = 1.0f;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, meta=(ClampMin="0.1", UIMin="0.1"))
	float Stage2StraightSpeedMultiplier = 1.2f;
};

USTRUCT(Blueprintable, BlueprintType)
struct FInitWeaponStateVerticalRocketProjectile : public FInitWeaponStateProjectile
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	FVerticalRocketWeaponSettings VerticalRocketSettings;
};

/**
 * @brief Weapon state that fires a rocket with a curved opening swing before straight flight.
 */
UCLASS()
class UWeaponStateRocketProjectile : public UWeaponStateProjectile
{
	GENERATED_BODY()
	friend class AProjectile;

public:
	/**
	 * @brief Initializes a rocket projectile weapon with swing/straight movement settings.
	 * @param NewOwningPlayer Player index owning the weapon.
	 * @param NewWeaponIndex Weapon array index on the owner.
	 * @param NewWeaponName Identifier for this weapon.
	 * @param NewWeaponBurstMode Burst mode configuration.
	 * @param NewWeaponOwner Interface to the weapon owner.
	 * @param NewMeshComponent Mesh used to anchor the fire socket.
	 * @param NewFireSocketName Socket the projectile spawns from.
	 * @param NewWorld World context for spawning.
	 * @param ProjectileNiagaraSystem Niagara system used for the projectile VFX.
	 * @param NewWeaponVFX VFX configuration for the weapon.
	 * @param NewWeaponShellCase Shell casing configuration.
	 * @param NewRocketSettings Swing/straight tuning for the rocket launch.
	 * @param NewBurstCooldown Cooldown between bursts.
	 * @param NewSingleBurstAmountMaxBurstAmount Burst count settings.
	 * @param NewMinBurstAmount Minimum burst shots.
	 * @param bNewCreateShellCasingOnEveryRandomBurst Should spawn shell casing each random burst.
	 */
	void InitRocketProjectileWeapon(
		const int32 NewOwningPlayer,
		const int32 NewWeaponIndex,
		const EWeaponName NewWeaponName,
		const EWeaponFireMode NewWeaponBurstMode,
		TScriptInterface<IWeaponOwner> NewWeaponOwner,
		UMeshComponent* NewMeshComponent,
		const FName NewFireSocketName,
		UWorld* NewWorld,
		const EProjectileNiagaraSystem ProjectileNiagaraSystem,
		FWeaponVFX NewWeaponVFX,
		FWeaponShellCase NewWeaponShellCase,
		const FRocketWeaponSettings& NewRocketSettings,
		const float NewBurstCooldown = 0.0f,
		const int32 NewSingleBurstAmountMaxBurstAmount = 0,
		const int32 NewMinBurstAmount = 0,
		const bool bNewCreateShellCasingOnEveryRandomBurst = false);

	/**
	 * @brief Orders filter-discovered launch sockets so the firing order follows the authored numbering
	 * (RKT_2 before RKT_10) instead of the mesh's socket array order.
	 * @param InOutSocketNames Socket names to sort in place.
	 */
	static void SortLaunchSocketNamesByNumericSuffix(TArray<FName>& InOutSocketNames);

	int32 GetAttachedRocketInstanceCount() const { return M_SocketToAttachedRocketIndex.Num(); }

	/** @return Whether the turret should lead aircraft with this weapon; rail and homing rockets never do. */
	bool GetAimsAheadOfAircraft() const;
	virtual float GetProjectileSpeedAgainstAircraft() const override;

protected:
	virtual void FireWeaponSystem() override;
	virtual void CreateLaunchVfx(
		const FVector& LaunchLocation,
		const FVector& ForwardVector,
		const bool bCreateShellCase = true) override;
	// Shows every attached rocket again; also runs on ForceInstantReload.
	virtual void OnReloadFinished_PostReload() override;

	struct FRocketLaunchSocketData
	{
		FName SocketName = NAME_None;
		FVector LaunchLocation = FVector::ZeroVector;
		FVector ForwardVector = FVector::ZeroVector;
	};

	UPROPERTY()
	FRocketWeaponSettings M_RocketSettings;

	int32 M_NextRocketSocketIndex = 0;

	virtual void FireProjectile(const FVector& TargetLocation);

	// Hides the attached rocket of the socket that just fired; no-op without attached rockets.
	void HideAttachedRocketInstanceForSocket(const FName SocketName) const;

	FRocketLaunchSocketData GetRocketLaunchSocketData(const bool bAdvanceSocketIndex);

	/**
	 * @brief Fires a rocket with the provided stats and swing configuration.
	 * @param ShellAdjustedData The data of the weapon adjusted for the shell type.
	 * @param Projectile The spawned projectile assumed to be valid.
	 * @param LaunchLocation Location the projectile starts from.
	 * @param LaunchRotation The Rotation the projectile should take.
	 * @param TargetLocation The adjusted target location.
	 */
	FORCEINLINE void FireProjectileWithShellAdjustedStats(const FWeaponData& ShellAdjustedData,
	                                                      AProjectile* Projectile,
	                                                      const FVector& LaunchLocation,
	                                                      const FRotator& LaunchRotation,
	                                                      const FVector& TargetLocation);

private:
	// One hidable rocket per launch socket, attached to the launch sockets' bone so a pitching rack carries them.
	UPROPERTY()
	TObjectPtr<URTSHidableInstancedStaticMeshComponent> M_AttachedRocketInstances;

	UPROPERTY()
	TMap<FName, int32> M_SocketToAttachedRocketIndex;

	void InitRocket_SetupAttachedRocketInstances();
	void CollectFilteredLaunchSocketNames();
	FName GetAttachedRocketsParentBoneName() const;
	bool CreateAttachedRocketInstanceComponent(const FName ParentBoneName);
	void AddAttachedRocketInstances(const FName ParentBoneName);
	void UnhideAllAttachedRocketInstances() const;
};

/**
 * @brief Weapon state that launches rocket projectiles which retarget an actor during flight.
 */
UCLASS()
class UWeaponStateHomingMissile : public UWeaponStateRocketProjectile
{
	GENERATED_BODY()
	friend class AProjectile;

public:
	/**
	 * @brief Keeps homing missile setup data-driven while reusing the rocket weapon launch pipeline.
	 * @param NewOwningPlayer Player index owning the weapon.
	 * @param NewWeaponIndex Weapon array index on the owner.
	 * @param NewWeaponName Identifier for this weapon.
	 * @param NewWeaponBurstMode Burst mode configuration.
	 * @param NewWeaponOwner Interface used to read current target data and dispatch weapon callbacks.
	 * @param NewMeshComponent Mesh used to anchor the fire socket.
	 * @param NewFireSocketName Fallback socket used when rocket settings do not provide socket overrides.
	 * @param NewWorld World context used by projectile pooling and VFX.
	 * @param ProjectileNiagaraSystem Niagara system used for the projectile VFX.
	 * @param NewWeaponVFX VFX configuration for impact, bounce, and launch feedback.
	 * @param NewWeaponShellCase Shell casing configuration shared with other projectile weapons.
	 * @param NewHomingMissileSettings Homing path and rocket mesh tuning for the launched projectile.
	 * @param NewBurstCooldown Cooldown between burst shots.
	 * @param NewSingleBurstAmountMaxBurstAmount Maximum burst count for burst fire modes.
	 * @param NewMinBurstAmount Minimum burst count for random burst fire.
	 * @param bNewCreateShellCasingOnEveryRandomBurst Should spawn shell casing each random burst shot.
	 */
	void InitHomingMissileWeapon(
		const int32 NewOwningPlayer,
		const int32 NewWeaponIndex,
		const EWeaponName NewWeaponName,
		const EWeaponFireMode NewWeaponBurstMode,
		TScriptInterface<IWeaponOwner> NewWeaponOwner,
		UMeshComponent* NewMeshComponent,
		const FName NewFireSocketName,
		UWorld* NewWorld,
		const EProjectileNiagaraSystem ProjectileNiagaraSystem,
		FWeaponVFX NewWeaponVFX,
		FWeaponShellCase NewWeaponShellCase,
		const FHomingMissileWeaponSettings& NewHomingMissileSettings,
		const float NewBurstCooldown = 0.0f,
		const int32 NewSingleBurstAmountMaxBurstAmount = 0,
		const int32 NewMinBurstAmount = 0,
		const bool bNewCreateShellCasingOnEveryRandomBurst = false);

private:
	UPROPERTY()
	FHomingMissileWeaponSettings M_HomingMissileSettings;

	virtual void FireProjectile(const FVector& TargetLocation) override;

	/**
	 * @brief Applies shell-adjusted combat data before handing homing movement setup to the projectile.
	 * @param ShellAdjustedData Damage, AOE, range, and VFX calibre data after shell conversion.
	 * @param Projectile Pooled projectile that will receive the launch and homing setup.
	 * @param LaunchLocation Location the missile starts from.
	 * @param LaunchRotation Initial facing direction used before homing takes over.
	 * @param TargetLocation Fallback target location for destroyed or missing actor targets.
	 * @param TargetActor Actor target used for in-flight retargeting when still valid.
	 */
	FORCEINLINE void FireProjectileWithShellAdjustedStats(const FWeaponData& ShellAdjustedData,
	                                                      AProjectile* Projectile,
	                                                      const FVector& LaunchLocation,
	                                                      const FRotator& LaunchRotation,
	                                                      const FVector& TargetLocation,
	                                                      AActor* TargetActor);
};

/**
 * @brief Rail-launched rocket artillery (BM-13): each shot leaves the next launch socket, runs along its rail and arcs
 * onto the target. Reuses the rocket state's socket cycling and attached hidable rockets (one per socket).
 * @note SetupRailRocketWeapon: call on the weapon owner (turret) in blueprint with FInitWeaponStateRailRocket.
 */
UCLASS()
class URailRocketWeaponState : public UWeaponStateRocketProjectile
{
	GENERATED_BODY()

public:
	/**
	 * @brief Keeps rail rocket setup data-driven while reusing the rocket launch-socket and attached-rocket pipeline.
	 * @param NewOwningPlayer Player index owning the weapon.
	 * @param NewWeaponIndex Weapon array index on the owner.
	 * @param NewWeaponName Identifier for this weapon.
	 * @param NewWeaponBurstMode Burst mode configuration; single fire with the weapon cooldown gives a ripple salvo.
	 * @param NewWeaponOwner Interface used to read target data and dispatch weapon callbacks.
	 * @param NewMeshComponent Mesh carrying the launch sockets.
	 * @param NewFireSocketName Fallback socket used when the rocket settings provide no launch sockets.
	 * @param NewWorld World context used by projectile pooling and VFX.
	 * @param ProjectileNiagaraSystem Niagara system used for the projectile VFX.
	 * @param NewWeaponVFX VFX configuration for impact, bounce, and launch feedback.
	 * @param NewWeaponShellCase Shell casing configuration shared with other projectile weapons.
	 * @param NewRailRocketSettings Rocket mesh, launch sockets and the rail and arc tuning.
	 * @param NewBurstCooldown Cooldown between burst shots.
	 * @param NewSingleBurstAmountMaxBurstAmount Maximum burst count for burst fire modes.
	 * @param NewMinBurstAmount Minimum burst count for random burst fire.
	 * @param bNewCreateShellCasingOnEveryRandomBurst Should spawn shell casing each random burst shot.
	 */
	void InitRailRocketWeapon(
		const int32 NewOwningPlayer,
		const int32 NewWeaponIndex,
		const EWeaponName NewWeaponName,
		const EWeaponFireMode NewWeaponBurstMode,
		TScriptInterface<IWeaponOwner> NewWeaponOwner,
		UMeshComponent* NewMeshComponent,
		const FName NewFireSocketName,
		UWorld* NewWorld,
		const EProjectileNiagaraSystem ProjectileNiagaraSystem,
		FWeaponVFX NewWeaponVFX,
		FWeaponShellCase NewWeaponShellCase,
		const FRailRocketWeaponSettings& NewRailRocketSettings,
		const float NewBurstCooldown = 0.0f,
		const int32 NewSingleBurstAmountMaxBurstAmount = 0,
		const int32 NewMinBurstAmount = 0,
		const bool bNewCreateShellCasingOnEveryRandomBurst = false);

protected:
	// Marks that the socket about to fire already got its launch effect from the fire mode.
	virtual void CreateLaunchVfx(
		const FVector& LaunchLocation,
		const FVector& ForwardVector,
		const bool bCreateShellCase = true) override;

private:
	UPROPERTY()
	FRailRocketWeaponSettings M_RailRocketSettings;

	// Single-burst fire only creates a launch effect for its first shot; the other rockets create their own.
	bool bM_HasLaunchVfxForNextRocket = false;

	virtual void FireProjectile(const FVector& TargetLocation) override;

	// Accuracy deviation plus the per-rocket salvo scatter.
	FVector GetScatteredTargetLocation(const FVector& RawTargetLocation) const;

	/** @return TargetLocation moved sideways by the line salvo offset of the socket that fires (LateralTargetOffsets). */
	FVector GetLineSalvoTargetLocation(const FVector& TargetLocation, const FRocketLaunchSocketData& LaunchData) const;

	// HE/HEAT/APCR/radixite get their shell multipliers; AP, APHE, railgun and fire shells are used as stored.
	FWeaponData GetShellAdjustedWeaponData() const;

	/**
	 * @brief Applies shell-adjusted combat data before handing the rail and arc flight to the projectile.
	 * @param ShellAdjustedData Damage, AOE, range and speed after shell conversion.
	 * @param Projectile Pooled projectile that receives the launch.
	 * @param LaunchData Socket the rocket leaves from; its forward axis is the rail.
	 * @param TargetLocation Scattered target the arc lands on.
	 */
	void FireRailRocketWithShellAdjustedStats(const FWeaponData& ShellAdjustedData,
	                                          AProjectile* Projectile,
	                                          const FRocketLaunchSocketData& LaunchData,
	                                          const FVector& TargetLocation);
};

/**
 * @brief Weapon state that fires rockets in a staged vertical profile with optional attached-rocket instance setup.
 */
UCLASS()
class UVerticalRocketWeaponState : public UWeaponStateProjectile
{
	GENERATED_BODY()
	friend class AProjectile;

public:
	void InitVerticalRocketWeapon(
		const int32 NewOwningPlayer,
		const int32 NewWeaponIndex,
		const EWeaponName NewWeaponName,
		const EWeaponFireMode NewWeaponBurstMode,
		TScriptInterface<IWeaponOwner> NewWeaponOwner,
		UMeshComponent* NewMeshComponent,
		const FName NewFireSocketName,
		UWorld* NewWorld,
		const EProjectileNiagaraSystem ProjectileNiagaraSystem,
		FWeaponVFX NewWeaponVFX,
		FWeaponShellCase NewWeaponShellCase,
		const FVerticalRocketWeaponSettings& NewVerticalRocketSettings,
		const float NewBurstCooldown = 0.0f,
		const int32 NewSingleBurstAmountMaxBurstAmount = 0,
		const int32 NewMinBurstAmount = 0,
		const bool bNewCreateShellCasingOnEveryRandomBurst = false);

protected:
	virtual void FireWeaponSystem() override;
	virtual void CreateLaunchVfx(
		const FVector& LaunchLocation,
		const FVector& ForwardVector,
		const bool bCreateShellCase = true) override;
	virtual void OnReloadFinished_PostReload() override;

private:
	struct FVerticalRocketLaunchSocketData
	{
		FName SocketName = NAME_None;
		FVector LaunchLocation = FVector::ZeroVector;
		FVector ForwardVector = FVector::ZeroVector;
		int32 HiddenInstanceIndex = INDEX_NONE;
	};

	UPROPERTY()
	FVerticalRocketWeaponSettings M_VerticalRocketSettings;

	UPROPERTY()
	TArray<FName> M_LaunchSocketNames;

	UPROPERTY()
	TObjectPtr<URTSHidableInstancedStaticMeshComponent> M_AttachedRocketInstances;

	UPROPERTY()
	TMap<FName, int32> M_SocketToInstanceIndex;

	int32 M_NextRocketSocketIndex = 0;

	bool SetupAttachedRocketInstances();
	void CollectLaunchSocketsFromAttachedRocketMesh();
	bool GetIsValidRocketsToSpawnBaseMeshComponent() const;
	FVerticalRocketLaunchSocketData GetVerticalRocketLaunchSocketData(const bool bAdvanceSocketIndex);
	virtual void FireProjectile(const FVector& TargetLocation) override;
	void UnhideAllAttachedRocketInstances() const;
	bool GetIsValidAttachedRocketInstances() const;

	FORCEINLINE void FireProjectileWithShellAdjustedStats(const FWeaponData& ShellAdjustedData,
	                                                      AProjectile* Projectile,
	                                                      const FVerticalRocketLaunchSocketData& LaunchData,
	                                                      const FVector& TargetLocation);
};


USTRUCT(Blueprintable, BlueprintType)
struct FInitWeaponStateLaser
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	int32 OwningPlayer = 0;

	// FName because EWeaponName is uint32 and so not Blueprint-exposable; resolve it with GetWeaponNameEnum().
	// Keep the default at T26_Mg: Blueprints that left the pin at its default rely on it.
	UPROPERTY(BlueprintReadWrite, EditAnywhere, meta = (GetOptions = "RTSBlueprintFunctionLibrary.GetWeaponNameOptions"))
	FName WeaponName = FName(TEXT("T26_Mg"));

	EWeaponName GetWeaponNameEnum() const { return Global_GetWeaponNameFromFName(WeaponName); }

	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	TScriptInterface<IWeaponOwner> WeaponOwner;

	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	UMeshComponent* MeshComponent = nullptr;

	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	FName FireSocketName = NAME_None;

	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	FLaserWeaponSettings LaserWeaponSettings;
};

USTRUCT(Blueprintable, BlueprintType)
struct FInitWeaponStateMultiHitLaser
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	int32 OwningPlayer = 0;

	// FName because EWeaponName is uint32 and so not Blueprint-exposable; resolve it with GetWeaponNameEnum().
	// Keep the default at T26_Mg: Blueprints that left the pin at its default rely on it.
	UPROPERTY(BlueprintReadWrite, EditAnywhere, meta = (GetOptions = "RTSBlueprintFunctionLibrary.GetWeaponNameOptions"))
	FName WeaponName = FName(TEXT("T26_Mg"));

	EWeaponName GetWeaponNameEnum() const { return Global_GetWeaponNameFromFName(WeaponName); }

	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	TScriptInterface<IWeaponOwner> WeaponOwner;

	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	UMeshComponent* MeshComponent = nullptr;

	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	FName FireSocketName = NAME_None;

	UPROPERTY(BlueprintReadWrite, EditAnywhere)
	FMultiHitLaserWeaponSettings LaserWeaponSettings;
};
