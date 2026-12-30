// Copyright (c) Bas Blokzijl. All rights reserved.
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathGrowthSubsystem.h"
#include "RTS_Survival/FactionSystem/TeamColor/FRTS_TeamColor.h"
#include "RTS_Survival/Game/Players/EconomyAndOwnership.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetLaunchTrace.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetFightPose.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeFight.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeEventLines.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventNotes.h"
#include "RTS_Survival/Weapons/Net/RackReplay.h"
#include "RTS_Survival/Weapons/Net/WeaponCues.h"
#include "RTS_Survival/Game/Net/Events/RTSNetCues.h"
#include "RTS_Survival/Audio/FarLaunch/FarLaunchAudioSubsystem.h"
#include "NiagaraComponent.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponSystems.h"
#include "RTS_Survival/Environment/ImpactDecals/LandscapeImpactDecalSubsystem.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Utils/CollisionSetup/RTSPlayerCollision.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Utils/RTSMapTests/DamageHooks/DamageMapTestHooks.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Weapons/CPPWeaponsMaster.h"
#include "RTS_Survival/Weapons/Projectile/Projectile.h"
#include "NiagaraFunctionLibrary.h"
#include "Components/AudioComponent.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"
#include "Sound/SoundCue.h"
#include "Kismet/GameplayStatics.h"
#include "RTS_Survival/Game/GameState/CPPGameState.h"
#include "RTS_Survival/Physics/FRTS_PhysicsHelper.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/ArmorCalculation.h"
#include "RTS_Survival/RTSComponents/ArmorComponent/Armor.h"
#include "RTS_Survival/RTSComponents/ShieldComponent/ShieldComponent.h"
#include "RTS_Survival/RTSComponents/ShieldComponent/ShieldOwner/ShieldOwner.h"
#include "RTS_Survival/Weapons/RTSWeaponVFXSettings/RTSWeaponVFXSettings.h"
#include "RTS_Survival/Weapons/ImpactVfxAuthoring/ImpactVfxSpriteScale.h"
#include "RTS_Survival/Weapons/SmallArmsProjectileManager/SmallArmsProjectileManager.h"
#include "RTS_Survival/Weapons/SmallArmsProjectileManager/MuzzleVfx/SmallArmsMuzzleVfxBatcher.h"
#include "RTS_Survival/Weapons/SmallArmsProjectileManager/TraceImpactVfx/TraceImpactVfxBatcher.h"
#include "RTS_Survival/Weapons/SmallArmsProjectileManager/TraceImpactVfx/TraceImpactVfxPerfCounters.h"
#include "Trace/Trace.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponOwner/WeaponOwner.h"
#include "RTS_Survival/Weapons/WeaponRangeData/WeaponRangeData.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshSocket.h"
#include "Components/SkinnedMeshComponent.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/AttachedRockets/HideableInstancedStaticMeshComponent/RTSHidableInstancedStaticMeshComponent.h"
#include "RTS_Survival/RTSComponents/RTSOptimizer/RTSOptimizer.h"
#include "RTS_Survival/Subsystems/CameraShakeSubsystem/RTSCameraShakeSubsystem.h"
#include "RTS_Survival/Weapons/SmallArmsProjectileManager/MuzzleVfx/SmallArmsMuzzleRoundAudit.h"
#include "RTS_Survival/Weapons/AircraftWeapon/AircraftStrafeGun/AircraftStrafeShotRecorder.h"
namespace WeaponStateOwnerResolution
{
	/**
	 * @brief A Blueprint that leaves the owner pin at 0 means the player of the unit the weapon sits on; only when that
	 * unit has no owner either does 0 fall back to the human player in solo. Matches reject the shot.
	 * @param NewOwningPlayer Owner the weapon setup or owner change was called with.
	 * @param WeaponMesh Mesh the weapon fires from; its actor is the unit or a child actor of it.
	 * @return The player the weapon state fires for; never the neutral owner.
	 */
	int32 ResolveWeaponStateOwner(const int32 NewOwningPlayer, const UMeshComponent* WeaponMesh)
	{
		const AActor* WeaponHolder = IsValid(WeaponMesh) ? WeaponMesh->GetOwner() : nullptr;
		const int32 ResolvedOwner = FRTSWeaponHelpers::ResolveWeaponOwningPlayer(NewOwningPlayer, WeaponHolder);
		if (FRTSPlayers::HasMatchRoles() && not FRTSPlayers::IsValidPlayer(ResolvedOwner))
		{
			return RTSEconomyAndOwnership::WeaponOwner(FRTS_TeamColor::ResolveOwner(WeaponHolder));
		}
		return RTSEconomyAndOwnership::WeaponOwner(ResolvedOwner);
	}
}
namespace WeaponDataSmallArmsMuzzleAudit
{
	// Map tests: counts the rounds of batched small arms, to compare with the flashes they hand to the batcher.
	void NoteBatchedRoundFired(
		const ESmallArmsMuzzleClass MuzzleClass,
		const EWeaponName WeaponName,
		const EWeaponFireMode FireMode)
	{
#if RTS_WITH_MAP_TESTS
		if (MuzzleClass != ESmallArmsMuzzleClass::None)
		{
			SmallArmsMuzzleRoundAudit::NoteRoundFired(WeaponName, FireMode);
		}
#endif
	}
}
// === Global shell-color cache ================================================
namespace BounceVfx
{
	// Used to scale the HE bounce VFX for larger calibres.
	FName ScaleMltName = "Scale";
	inline void ApplyScaleToHeHeatBounce(UNiagaraComponent* System, const float ScaleMlt)
	{
		System->SetFloatParameter(ScaleMltName, ScaleMlt);
	}
}
namespace WeaponImpactValidation
{
	// Guard against poisoning Niagara transforms with values that fail UE's DoubleFloat precision checks.
	constexpr double MaxSafeWorldCoordinateCm = 1000000000.0;
	bool GetIsFiniteVector(const FVector& Vector)
	{
		return FMath::IsFinite(Vector.X) && FMath::IsFinite(Vector.Y) && FMath::IsFinite(Vector.Z);
	}
	bool GetIsFiniteRotator(const FRotator& Rotator)
	{
		return FMath::IsFinite(Rotator.Roll) && FMath::IsFinite(Rotator.Pitch) && FMath::IsFinite(Rotator.Yaw);
	}
	bool GetIsSafeWorldLocation(const FVector& Location)
	{
		return GetIsFiniteVector(Location) && FMath::Abs(Location.X) <= MaxSafeWorldCoordinateCm
			&& FMath::Abs(Location.Y) <= MaxSafeWorldCoordinateCm
			&& FMath::Abs(Location.Z) <= MaxSafeWorldCoordinateCm;
	}
}
namespace LaunchVfx
{
	// Runtime cache shared by all weapons.
	TMap<EWeaponShellType, FLinearColor> G_ShellTypeColors;
	TMap<EWeaponShellType, FLinearColor> G_ShellTypeGroundSmokeColors;
	bool bG_ShellTypeColorsInitialized = false;
	float BaseLightIntensity = 2000;
	FName LifeTimeName = "LifetimeMlt";
	FName LightMltName = "LightMlt";
	FName WeaponCalibreName = "NormalizedWeaponCalibre";
	FName WeaponShellColorName = "MuzzleColor";
	FName UseMuzzleSmokeName = "UseMuzzleSmoke";
	FName UseGroundSmokeName = "UseGroundSmoke";
	FName GroundSmokeColor = "GroundSmokeColor";
	FName GroundZOffsetName = "GroundZOffset";
	FName DirectSizeMltName = "SizeMlt";
	inline void InitShellColorsFromSettings_IfNeeded()
	{
		if (bG_ShellTypeColorsInitialized)
		{
			return;
		}
		const URTSWeaponVFXSettings* const Settings = URTSWeaponVFXSettings::Get();
		if (Settings == nullptr)
		{
			RTSFunctionLibrary::ReportError(TEXT("GLOBAL shell color cache: URTSWeaponVFXSettings missing."));
			bG_ShellTypeColorsInitialized = true; // Prevent retry-spam; can be refreshed explicitly later.
			return;
		}
		G_ShellTypeColors = Settings->ShellTypeColors; // copy once
		G_ShellTypeGroundSmokeColors = Settings->ShellTypeGroundSmokeColors;
		bG_ShellTypeColorsInitialized = true;
	}
}
const TMap<EWeaponShellType, FLinearColor>& GLOBAL_GetShellColorMap()
{
	LaunchVfx::InitShellColorsFromSettings_IfNeeded();
	return LaunchVfx::G_ShellTypeColors;
}
const TMap<EWeaponShellType, FLinearColor>& GLOBAL_GetShellGroundSmokeColorMap()
{
	LaunchVfx::InitShellColorsFromSettings_IfNeeded();
	return LaunchVfx::G_ShellTypeGroundSmokeColors;
}
FLinearColor GLOBAL_GetShellColor(const EWeaponShellType ShellType)
{
	LaunchVfx::InitShellColorsFromSettings_IfNeeded();
	if (const FLinearColor* const Found = LaunchVfx::G_ShellTypeColors.Find(ShellType))
	{
		return *Found;
	}
	return FLinearColor::Red;
}
FLinearColor GLOBAL_GetShellGroundSmokeColor(const EWeaponShellType ShellType)
{
	if (const FLinearColor* const Found = LaunchVfx::G_ShellTypeGroundSmokeColors.Find(ShellType))
	{
		return *Found;
	}
	return FLinearColor::Red;
}
void GLOBAL_RefreshShellColorsFromSettings()
{
	LaunchVfx::bG_ShellTypeColorsInitialized = false;
	LaunchVfx::InitShellColorsFromSettings_IfNeeded();
}
void FWeaponData::CopyWeaponDataValues(const FWeaponData* const WeaponData)
{
	if (!WeaponData)
	{
		return;
	}
	DamageType = WeaponData->DamageType;
	WeaponCalibre = WeaponData->WeaponCalibre;
	ShellType = WeaponData->ShellType;
	ShellTypes = WeaponData->ShellTypes;
	WeaponName = WeaponData->WeaponName;
	TNTExplosiveGrams = WeaponData->TNTExplosiveGrams;
	BaseDamage = WeaponData->BaseDamage;
	DamageFlux = WeaponData->DamageFlux;
	Range = WeaponData->Range;
	ArmorPen = WeaponData->ArmorPen;
	ArmorPenMaxRange = WeaponData->ArmorPenMaxRange;
	MagCapacity = WeaponData->MagCapacity;
	ReloadSpeed = WeaponData->ReloadSpeed;
	BaseCooldown = WeaponData->BaseCooldown;
	CooldownFlux = WeaponData->CooldownFlux;
	Accuracy = WeaponData->Accuracy;
	ShrapnelRange = WeaponData->ShrapnelRange;
	ShrapnelDamage = WeaponData->ShrapnelDamage;
	ShrapnelParticles = WeaponData->ShrapnelParticles;
	ShrapnelPen = WeaponData->ShrapnelPen;
	ProjectileMovementSpeed = WeaponData->ProjectileMovementSpeed; // ← add
	BehaviourAttributes = WeaponData->BehaviourAttributes;
	GroundFire = WeaponData->GroundFire;
	RadixiteDotTotalDamage = WeaponData->RadixiteDotTotalDamage;
	RadixiteDotDurationSeconds = WeaponData->RadixiteDotDurationSeconds;
	MoltenMetal = WeaponData->MoltenMetal;
	Chill = WeaponData->Chill;
	BrittleTargetDamageMlt = WeaponData->BrittleTargetDamageMlt;
	bPlayLaunchSoundOncePerBurst = WeaponData->bPlayLaunchSoundOncePerBurst;
	bPlayFireAnimationPerBurstRound = WeaponData->bPlayFireAnimationPerBurstRound;
}
bool FLaunchEffectSettings::HasLaunchSettings() const
{
	return UseLaunchSettings != EWeaponLaunchSettingsType::None;
}
void FShellVfxOverwrites::HandleWeaponShellChange(const EWeaponShellType OldType, const EWeaponShellType NewType,
                                                  USoundCue*& OutBounceSound, UNiagaraSystem*& OutBounceVfx,
                                                  TMap<ERTSSurfaceType, FRTSSurfaceImpactData>& OutImpacts)
{
	if (OldType == NewType)
	{
		return;
	}
	const bool bIsOldAPType = UsesAPImpacts(OldType);
	const bool bIsNewAPType = UsesAPImpacts(NewType);
	if (bIsOldAPType && bIsNewAPType)
	{
		return;
	}
	if (not bIsApStored)
	{
		if (bIsOldAPType)
		{
			M_CachedAPImpacts = OutImpacts;
			M_CachedAPBounce.ImpactEffect = OutBounceVfx;
			M_CachedAPBounce.ImpactSound = OutBounceSound;
			bIsApStored = true;
		}
	}
	if (not bIsOldAPType)
	{
		if (not bIsApStored)
		{
			RTSFunctionLibrary::ReportError("A shell type was not set to AP but also the AP effects were never stored"
				"this is unexpected as we assume that weapons always start with AP and then switch to something else"
				"and that weapons that start with something else are not able to switch at all");
			return;
		}
		// Something before was not AP; restore the effects as if we are now changing from AP to something else to not
		// lose data.
		RestoreImpactsWithStoredAP(OutBounceSound, OutBounceVfx, OutImpacts);
	}
	// Before was AP or is restored to AP; everything is set to AP impacts.
	if (GetShellUsesHeImpacts(NewType) && HasAnyHeAndHeatOverwrites())
	{
		SetOutEffectsToUseHeAndHeat(OutImpacts);
		SetBounceToHeAndHeat(OutBounceSound, OutBounceVfx);
		return;
	}
}
bool FShellVfxOverwrites::UsesAPImpacts(const EWeaponShellType Type) const
{
	return Type == EWeaponShellType::Shell_AP
		|| Type == EWeaponShellType::Shell_APHE
		|| Type == EWeaponShellType::Shell_APHEBC
		|| Type == EWeaponShellType::Shell_Railgun;
}
bool FShellVfxOverwrites::GetShellUsesHeImpacts(const EWeaponShellType ShellType) const
{
	return ShellType == EWeaponShellType::Shell_HE
		|| ShellType == EWeaponShellType::Shell_HEAT;
}
bool FShellVfxOverwrites::HasAnyHeAndHeatOverwrites() const
{
	return !HeAndHeat_ImpactOverwriteData.IsEmpty();
}
void FShellVfxOverwrites::SetOutEffectsToUseHeAndHeat(
	TMap<ERTSSurfaceType, FRTSSurfaceImpactData>& OutImpacts) const
{
	if (!HasAnyHeAndHeatOverwrites())
	{
		return;
	}
	for (const TPair<ERTSSurfaceType, FRTSSurfaceImpactData>& Pair : HeAndHeat_ImpactOverwriteData)
	{
		const ERTSSurfaceType SurfaceType = Pair.Key;
		const FRTSSurfaceImpactData& OverwriteData = Pair.Value;
		OutImpacts.FindOrAdd(SurfaceType) = OverwriteData;
	}
}
void FShellVfxOverwrites::SetBounceToHeAndHeat(
	USoundCue*& BounceSound,
	UNiagaraSystem*& BounceSystem)
{
	if (!IsValid(HeAndHeat_BounceOverWriteData.ImpactEffect)
		&& !IsValid(HeAndHeat_BounceOverWriteData.ImpactSound))
	{
		return;
	}
	BounceSound = HeAndHeat_BounceOverWriteData.ImpactSound;
	BounceSystem = HeAndHeat_BounceOverWriteData.ImpactEffect;
	bIsUsingHeBounceOverwrite = true;
}
void FShellVfxOverwrites::RestoreImpactsWithStoredAP(
	USoundCue*& OutBounceSound,
	UNiagaraSystem*& OutBounceVfx,
	TMap<ERTSSurfaceType, FRTSSurfaceImpactData>& OutImpacts)
{
	OutBounceSound = M_CachedAPBounce.ImpactSound;
	OutBounceVfx = M_CachedAPBounce.ImpactEffect;
	OutImpacts = M_CachedAPImpacts;
	bIsUsingHeBounceOverwrite = false;
}
namespace WeaponDataShellSpeed
{
	// One source for the shell speed multipliers, used when firing and by anti-air lead aiming.
	float GetProjectileSpeedMltForShellType(const EWeaponShellType ShellType)
	{
		using namespace DeveloperSettings::GameBalance::Weapons::Projectiles;
		switch (ShellType)
		{
		case EWeaponShellType::Shell_HE:
			return HE_ProjectileSpeedMlt;
		case EWeaponShellType::Shell_HEAT:
			return HEAT_ProjectileSpeedMlt;
		case EWeaponShellType::Shell_APCR:
			return APCR_ProjectileSpeedMlt;
		default:
			return 1.f;
		}
	}
}
FWeaponData GLOBAL_GetWeaponDataForShellType(const FWeaponData& OldWeaponData)
{
	FWeaponData NewWeaponData = OldWeaponData;
	switch (OldWeaponData.ShellType)
	{
	case EWeaponShellType::Shell_AP:
	case EWeaponShellType::Shell_APHE:
	case EWeaponShellType::Shell_Railgun:
	case EWeaponShellType::Shell_Fire:
		// No change needed for AP, APHE, railgun and fire shells, return the original data.
		return NewWeaponData;
	case EWeaponShellType::Shell_APHEBC:
		// Adjust ArmorPenMaxRange to be closer to ArmorPen.
		NewWeaponData.ArmorPenMaxRange = FMath::Lerp(NewWeaponData.ArmorPen,
		                                             NewWeaponData.ArmorPenMaxRange,
		                                             DeveloperSettings::GameBalance::Weapons::Projectiles::APHEBC_ArmorPenLerpFactor);
		break;
	case EWeaponShellType::Shell_HE:
		// Adjust damage and armor penetration for HE shells.
		NewWeaponData.ArmorPen *= DeveloperSettings::GameBalance::Weapons::Projectiles::HE_ArmorPenMlt;
		NewWeaponData.ArmorPenMaxRange = NewWeaponData.ArmorPen;
		NewWeaponData.TNTExplosiveGrams *=
			DeveloperSettings::GameBalance::Weapons::Projectiles::HE_TNTExplosiveGramsMlt;
		NewWeaponData.BaseDamage *= DeveloperSettings::GameBalance::Weapons::Projectiles::HE_DamageMlt;
		NewWeaponData.ShrapnelDamage *= DeveloperSettings::GameBalance::Weapons::Projectiles::HE_ShrapnelDamageMlt;
		NewWeaponData.ShrapnelRange *= DeveloperSettings::GameBalance::Weapons::Projectiles::HE_ShrapnelRangeMlt;
		NewWeaponData.ShrapnelPen *= DeveloperSettings::GameBalance::Weapons::Projectiles::HE_ShrapnelPenMlt;
		NewWeaponData.ShrapnelParticles *=
			DeveloperSettings::GameBalance::Weapons::Projectiles::HE_ShrapnelParticlesMlt;
		NewWeaponData.ProjectileMovementSpeed *=
			WeaponDataShellSpeed::GetProjectileSpeedMltForShellType(OldWeaponData.ShellType);
		break;
	case EWeaponShellType::Shell_HEAT:
		// Adjust armor penetration for HEAT shells and equalize min and max range pen.
		NewWeaponData.ArmorPen *= DeveloperSettings::GameBalance::Weapons::Projectiles::HEAT_ArmorPenMlt;
		NewWeaponData.ArmorPenMaxRange = NewWeaponData.ArmorPen;
		NewWeaponData.ProjectileMovementSpeed *=
			WeaponDataShellSpeed::GetProjectileSpeedMltForShellType(OldWeaponData.ShellType);
		break;
	case EWeaponShellType::Shell_Radixite:
		// Adjust damage and armor penetration at max range for Radixite shells.
		NewWeaponData.BaseDamage *= DeveloperSettings::GameBalance::Weapons::Projectiles::Radixite_DamageMlt;
		NewWeaponData.ArmorPenMaxRange *=
			DeveloperSettings::GameBalance::Weapons::Projectiles::Radixite_ArmorPenMaxRangeMlt;
		NewWeaponData.Accuracy += DeveloperSettings::GameBalance::Weapons::Projectiles::Radixite_AccuracyDelta;
		break;
	case EWeaponShellType::Shell_APCR:
		// Adjust damage and armor penetration for APCR shells.
		NewWeaponData.ArmorPen *= DeveloperSettings::GameBalance::Weapons::Projectiles::APCR_ArmorPenMlt;
		NewWeaponData.ArmorPenMaxRange *= DeveloperSettings::GameBalance::Weapons::Projectiles::APCR_ArmorPenMlt;
		NewWeaponData.BaseDamage *= DeveloperSettings::GameBalance::Weapons::Projectiles::APCR_DamageMlt;
		NewWeaponData.ShrapnelParticles = 0;
		NewWeaponData.ProjectileMovementSpeed *=
			WeaponDataShellSpeed::GetProjectileSpeedMltForShellType(OldWeaponData.ShellType);
		break;
	default:
		RTSFunctionLibrary::ReportError(
			"The provided shell type has no alteration implemented for function GLOBAL_GetWeaponDataForShellType."
			"provided shell type: " + UEnum::GetValueAsString(OldWeaponData.ShellType));
		break;
	}
	return NewWeaponData;
}
// ===== FWeaponShellCase ======================================================
void FWeaponShellCase::InitShellCase(UMeshComponent* NewAttachMeshComponent, UWorld* WorldSpawnedIn)
{
	// Defer actual component creation until first use; just store context.
	if (ShellCaseVfx && NewAttachMeshComponent && WorldSpawnedIn)
	{
		AttachMeshComponent = NewAttachMeshComponent;
		World = WorldSpawnedIn;
		// Reset cached state in case of re-init.
		M_CachedShellCaseNiagara.Reset();
		bM_StaticParamsInitialized = false;
	}
}
void FWeaponShellCase::SpawnShellCase() const
{
	UNiagaraComponent* NiagaraComp = GetOrCreateShellCaseComp();
	if (!NiagaraComp)
	{
		return;
	}
	// Static params set exactly once for this component.
	InitializeStaticParamsIfNeeded(NiagaraComp);
	// Restart for this shot.
	RestartNiagara(NiagaraComp);
}
void FWeaponShellCase::SpawnShellCaseStartRandomBurst(const int BurstAmount) const
{
	UNiagaraComponent* NiagaraComp = GetOrCreateShellCaseComp();
	if (!NiagaraComp)
	{
		return;
	}
	// Static params set exactly once for this component.
	InitializeStaticParamsIfNeeded(NiagaraComp);
	// Per-burst value (must be updated every burst).
	NiagaraComp->SetVariableInt(FName("Spawn Count"), BurstAmount);
	// Restart for this burst.
	RestartNiagara(NiagaraComp);
}
// --- helpers ----------------------------------------------------------------
UNiagaraComponent* FWeaponShellCase::GetOrCreateShellCaseComp() const
{
	if (!ShellCaseVfx || !AttachMeshComponent)
	{
		return nullptr;
	}
	// Reuse cached if valid and still configured for this system and socket.
	if (M_CachedShellCaseNiagara.IsValid())
	{
		UNiagaraComponent* const Cached = M_CachedShellCaseNiagara.Get();
		return Cached;
	}
	// Spawn a persistent, inactive component attached at the configured socket.
	UNiagaraComponent* NiagaraComp = UNiagaraFunctionLibrary::SpawnSystemAttached(
		ShellCaseVfx,
		AttachMeshComponent,
		ShellCaseSocketName,
		FVector::ZeroVector,
		FRotator::ZeroRotator,
		FVector(1.f),
		EAttachLocation::SnapToTarget,
		/*bAutoDestroy*/ false,
		ENCPoolMethod::None,
		/*bPreCullCheck*/ true,
		/*bAutoActivate*/ false);
	if (!NiagaraComp)
	{
		return nullptr;
	}
	M_CachedShellCaseNiagara = NiagaraComp;
	bM_StaticParamsInitialized = false;
	return NiagaraComp;
}
void FWeaponShellCase::InitializeStaticParamsIfNeeded(UNiagaraComponent* NiagaraComp) const
{
	if (!NiagaraComp || !AdjustVfxParams)
	{
		return;
	}
	if (bM_StaticParamsInitialized)
	{
		return; // already initialized for this component
	}
	NiagaraComp->SetVariableFloat(FName("MeshSizeMlt"), MeshSizeMlt);
	NiagaraComp->SetVariableFloat(FName("LifetimeMlt"), LifetimeMlt);
	NiagaraComp->SetVariableFloat(FName("SpriteSizeMlt"), SpriteSizeMlt);
	NiagaraComp->SetVariableFloat(FName("Velocity Speed Mlt"), SpeedMlt);
	bM_StaticParamsInitialized = true;
}
void FWeaponShellCase::RestartNiagara(UNiagaraComponent* NiagaraComp)
{
	if (!NiagaraComp)
	{
		return;
	}
	NiagaraComp->ReinitializeSystem();
	NiagaraComp->Activate(true);
}
// --- Initialize -------------------------------------------------------------
void FWeaponImpactPool::Initialize(
	UWorld* InWorld,
	USoundAttenuation* InAttenuation,
	USoundConcurrency* InConcurrency,
	int32 InCapacity, float WeaponCalibre)
{
	World = InWorld;
	Attenuation = InAttenuation;
	Concurrency = InConcurrency;
	M_WeaponCalibre = WeaponCalibre;
	if (InCapacity < 1)
	{
		InCapacity = 1;
	}
	if (InCapacity != Capacity)
	{
		Capacity = InCapacity;
		Slots.SetNum(Capacity);
		NextIndex = 0;
	}
}
// --- Public API -------------------------------------------------------------
void FWeaponImpactPool::PlayImpact(
	const FVector& Location,
	const FRotator& Rotation,
	UNiagaraSystem* NiagaraSystem,
	const FVector& NiagaraScale,
	USoundBase* Sound)
{
	FSlot& Slot = NextSlot();
	Activate(Slot, Location, Rotation, NiagaraSystem, NiagaraScale, Sound, false, 1.f);
}
void FWeaponImpactPool::PlayBounce(
	const FVector& Location,
	const FRotator& Rotation,
	UNiagaraSystem* NiagaraSystem,
	const FVector& NiagaraScale,
	USoundBase* Sound, const bool bIsUsingHEBounceOverwrite)
{
	FSlot& Slot = NextSlot();
	Activate(Slot, Location, Rotation, NiagaraSystem, NiagaraScale, Sound, bIsUsingHEBounceOverwrite,
	         UFarLaunchAudioSubsystem::GetBounceVolumeMultiplier(M_WeaponCalibre));
}
void FWeaponImpactPool::Cleanup()
{
	// Explicitly destroy owned components and clear slots.
	for (FSlot& Slot : Slots)
	{
		if (Slot.Audio)
		{
			// Safe guard: stop and destroy
			Slot.Audio->Stop();
			if (UWorld* W = World.Get())
			{
				Slot.Audio->UnregisterComponent();
			}
			Slot.Audio->DestroyComponent();
			Slot.Audio = nullptr;
		}
		if (Slot.Niagara)
		{
			Slot.Niagara->DeactivateImmediate();
			if (UWorld* W = World.Get())
			{
				Slot.Niagara->UnregisterComponent();
			}
			Slot.Niagara->DestroyComponent();
			Slot.Niagara = nullptr;
		}
		Slot.LastSoundAsset = nullptr;
		Slot.LastNiagaraAsset = nullptr;
	}
	Slots.Reset();
	Capacity = 0;
	NextIndex = 0;
	// Keep weak World/Attenuation/Concurrency as-is; weapon likely still holds those.
}
int32 FWeaponImpactPool::RecommendCapacity(
	const FWeaponData& Data,
	EWeaponFireMode FireMode,
	const float BurstCooldown)
{
	float HowLongOneImpactLasts = 0.8f;
	if (Data.WeaponCalibre > 14)
	{
		HowLongOneImpactLasts = 1.2f;
	}
	if (Data.WeaponCalibre > 35)
	{
		HowLongOneImpactLasts = 1.5f;
	}
	if (Data.WeaponCalibre > 75)
	{
		HowLongOneImpactLasts = 2.0f;
	}
	HowLongOneImpactLasts = FMath::Clamp(HowLongOneImpactLasts, 0.2f, 4.0f);
	const float MinInterval = 0.05f;
	if (Data.MagCapacity == 1)
	{
		float Interval = FMath::Max(MinInterval, Data.ReloadSpeed);
		float ExpectedOverlap = HowLongOneImpactLasts / Interval;
		int32 Capacity = FMath::CeilToInt(ExpectedOverlap);
		if (Capacity < 1) { Capacity = 1; }
		if (Capacity > 4) { Capacity = 4; }
		return Capacity;
	}
	float Interval = 0.1f;
	if (FireMode == EWeaponFireMode::Single)
	{
		Interval = FMath::Max(MinInterval, Data.BaseCooldown);
	}
	if (FireMode != EWeaponFireMode::Single)
	{
		float UseInterval = (BurstCooldown > 0.f) ? BurstCooldown : Data.BaseCooldown;
		Interval = FMath::Max(MinInterval, UseInterval);
	}
	float ExpectedOverlap = HowLongOneImpactLasts / Interval;
	int32 Capacity = FMath::CeilToInt(ExpectedOverlap);
	if (Capacity < 2) { Capacity = 2; }
	if (Capacity > 12) { Capacity = 12; }
	return Capacity;
}
// --- Private helpers -------------------------------------------------------
FSlot& FWeaponImpactPool::NextSlot()
{
	if (Slots.Num() < Capacity)
	{
		Slots.SetNum(Capacity);
	}
	int32 Index = NextIndex;
	NextIndex = (NextIndex + 1) % Capacity;
	return Slots[Index];
}
UNiagaraComponent* FWeaponImpactPool::GetOrCreateNiagara(FSlot& Slot)
{
	if (Slot.Niagara)
	{
		return Slot.Niagara;
	}
	UWorld* WorldPtr = World.Get();
	if (!WorldPtr)
	{
		return nullptr;
	}
	AWorldSettings* WS = WorldPtr->GetWorldSettings();
	if (!WS)
	{
		return nullptr;
	}
	UNiagaraComponent* NiagaraComp = NewObject<UNiagaraComponent>(WS);
	if (!NiagaraComp)
	{
		return nullptr;
	}
	NiagaraComp->bAutoActivate = false;
	NiagaraComp->SetAutoDestroy(false);
	NiagaraComp->RegisterComponentWithWorld(WorldPtr);
	Slot.Niagara = NiagaraComp;
	Slot.LastNiagaraAsset = nullptr;
	return NiagaraComp;
}
UAudioComponent* FWeaponImpactPool::GetOrCreateAudio(FSlot& Slot)
{
	if (Slot.Audio)
	{
		return Slot.Audio;
	}
	UWorld* WorldPtr = World.Get();
	if (!WorldPtr)
	{
		return nullptr;
	}
	AWorldSettings* WS = WorldPtr->GetWorldSettings();
	if (!WS)
	{
		return nullptr;
	}
	UAudioComponent* AudioComp = NewObject<UAudioComponent>(WS);
	if (!AudioComp)
	{
		return nullptr;
	}
	AudioComp->bAutoActivate = false;
	AudioComp->bAutoDestroy = false;
	AudioComp->RegisterComponentWithWorld(WorldPtr);
	if (Attenuation)
	{
		AudioComp->AttenuationSettings = Attenuation;
	}
	if (Concurrency)
	{
		AudioComp->ConcurrencySet.Empty();
		AudioComp->ConcurrencySet.Add(Concurrency);
	}
	Slot.Audio = AudioComp;
	Slot.LastSoundAsset = nullptr;
	return AudioComp;
}
void FWeaponImpactPool::Activate(
	FSlot& Slot,
	const FVector& Location,
	const FRotator& Rotation,
	UNiagaraSystem* NiagaraSystem,
	const FVector& NiagaraScale,
	USoundBase* Sound, const bool bIsUsingHeBounceOverwrite, const float VolumeMultiplier)
{
	if (not WeaponImpactValidation::GetIsSafeWorldLocation(Location)
		|| not WeaponImpactValidation::GetIsFiniteRotator(Rotation)
		|| not WeaponImpactValidation::GetIsFiniteVector(NiagaraScale))
	{
		RTSFunctionLibrary::ReportError(
			TEXT("FWeaponImpactPool::Activate skipped due to unsafe Niagara transform input."));
		return;
	}
	// --- Niagara ---
	if (UNiagaraComponent* NiagaraComp = GetOrCreateNiagara(Slot))
	{
		const bool bAssetChanged = (Slot.LastNiagaraAsset != NiagaraSystem);
		if (bAssetChanged)
		{
			NiagaraComp->SetAsset(NiagaraSystem);
			Slot.LastNiagaraAsset = NiagaraSystem;
		}
		if (bIsUsingHeBounceOverwrite)
		{
			BounceVfx::ApplyScaleToHeHeatBounce(NiagaraComp, FMath::Max(0.25, FMath::Pow(2, M_WeaponCalibre / 76)));
		}
		NiagaraComp->SetWorldLocationAndRotation(Location, Rotation);
		ImpactVfxSpriteScale::ApplyImpactScale(*NiagaraComp, NiagaraScale);
		NiagaraComp->ReinitializeSystem();
		NiagaraComp->Activate(true);
	}

	// --- Audio ---
	PlaySlotAudio(Slot, Location, Rotation, Sound, VolumeMultiplier);
}

void FWeaponImpactPool::PlaySlotAudio(
	FSlot& Slot,
	const FVector& Location,
	const FRotator& Rotation,
	USoundBase* Sound,
	const float VolumeMultiplier)
{
	if (not Sound)
	{
		return;
	}
	UAudioComponent* AudioComp = GetOrCreateAudio(Slot);
	if (not AudioComp)
	{
		return;
	}
	const bool bSoundChanged = (Slot.LastSoundAsset != Sound);
	if (bSoundChanged)
	{
		AudioComp->SetSound(Sound);
		Slot.LastSoundAsset = Sound;
	}
	// Impacts with a far layer play it here and the close-up sound fades out with the class's near attenuation;
	// set on every play because a reused slot may hold the other attenuation.
	AudioComp->AttenuationSettings = UFarLaunchAudioSubsystem::PlayImpactFarLayerAtLocation(
		World.Get(), Sound, Location, Attenuation, VolumeMultiplier);
	AudioComp->VolumeMultiplier = VolumeMultiplier;
	AudioComp->SetWorldLocation(Location);
	AudioComp->SetWorldRotation(Rotation);
	AudioComp->Play(0.f);
}

void FWeaponImpactPool::PlaySound(const FVector& Location, USoundBase* Sound)
{
	// A pool that was never initialized has no slots to play on.
	if (not Sound || Capacity < 1 || not WeaponImpactValidation::GetIsSafeWorldLocation(Location))
	{
		return;
	}
	PlaySlotAudio(NextSlot(), Location, FRotator::ZeroRotator, Sound, 1.f);
}

void FWeaponImpactPool::PlayBounceSound(const FVector& Location, USoundBase* Sound)
{
	if (not Sound || Capacity < 1 || not WeaponImpactValidation::GetIsSafeWorldLocation(Location))
	{
		return;
	}
	PlaySlotAudio(NextSlot(), Location, FRotator::ZeroRotator, Sound,
	              UFarLaunchAudioSubsystem::GetBounceVolumeMultiplier(M_WeaponCalibre));
}

// ===== END FWeaponShellCase ======================================================

UWeaponState::UWeaponState() : WeaponIndex(0), WeaponHitType(), TraceChannel(),
                               FireModeFunc(nullptr),
                               World(nullptr),
                               OwningPlayer(0),
                               M_WeaponName(), M_WeaponFireMode()
{
}

UWeaponState::~UWeaponState()
{
}

float UWeaponState::GetTurretYawLimit() const
{
	if (not WeaponOwner || not IsValid(WeaponOwner.GetObject()))
	{
		return 0.f;
	}
	return WeaponOwner->GetTurretYawLimit();
}

void UWeaponState::UpgradeWeaponWithExtraShellType(const EWeaponShellType ExtraShellType)
{
	WeaponData.ShellTypes.Add(ExtraShellType);
}

void UWeaponState::UpgradeWeaponWithRangeMlt(const float RangeMlt)
{
	WeaponData.Range *= RangeMlt;
}

void UWeaponState::RegisterActorToIgnore(AActor* RTSValidActor, const bool bRegister)
{
	RegisterActorToIgnoreForReason(
		RTSValidActor,
		EWeaponIgnoredActorReason::External,
		bRegister);
}

void UWeaponState::RegisterActorToIgnoreForReason(
	AActor* RTSValidActor,
	const EWeaponIgnoredActorReason Reason,
	const bool bRegister)
{
	if (not IsValid(RTSValidActor))
	{
		return;
	}
	for (int32 EntryIndex = M_IgnoredActorEntries.Num() - 1; EntryIndex >= 0; --EntryIndex)
	{
		if (not M_IgnoredActorEntries[EntryIndex].Actor.IsValid())
		{
			M_IgnoredActorEntries.RemoveAtSwap(EntryIndex);
		}
	}

	const uint8 ReasonMask = static_cast<uint8>(Reason);
	for (int32 EntryIndex = 0; EntryIndex < M_IgnoredActorEntries.Num(); ++EntryIndex)
	{
		FWeaponIgnoredActorEntry& Entry = M_IgnoredActorEntries[EntryIndex];
		if (Entry.Actor.Get() != RTSValidActor)
		{
			continue;
		}
		Entry.ReasonMask = bRegister
			? Entry.ReasonMask | ReasonMask
			: Entry.ReasonMask & ~ReasonMask;
		if (Entry.ReasonMask == 0)
		{
			M_IgnoredActorEntries.RemoveAtSwap(EntryIndex);
		}
		return;
	}

	if (not bRegister)
	{
		return;
	}
	FWeaponIgnoredActorEntry& NewEntry = M_IgnoredActorEntries.AddDefaulted_GetRef();
	NewEntry.Actor = RTSValidActor;
	NewEntry.ReasonMask = ReasonMask;
}

void UWeaponState::AppendIgnoredActorsToQuery(FCollisionQueryParams& QueryParams) const
{
	// Every trace of this weapon passes here: without the mask a shot hits the units of its own player and allies.
	FRTSPlayerCollision::ApplyWeaponIgnoreMask(QueryParams, OwningPlayer);
	for (const FWeaponIgnoredActorEntry& Entry : M_IgnoredActorEntries)
	{
		AActor* IgnoredActor = Entry.Actor.Get();
		if (IsValid(IgnoredActor) && Entry.ReasonMask != 0)
		{
			QueryParams.AddIgnoredActor(IgnoredActor);
		}
	}
}

TArray<AActor*> UWeaponState::BuildValidIgnoredActorArray() const
{
	TArray<AActor*> ValidIgnoredActors;
	ValidIgnoredActors.Reserve(M_IgnoredActorEntries.Num());
	for (const FWeaponIgnoredActorEntry& Entry : M_IgnoredActorEntries)
	{
		AActor* IgnoredActor = Entry.Actor.Get();
		if (IsValid(IgnoredActor) && Entry.ReasonMask != 0)
		{
			ValidIgnoredActors.Add(IgnoredActor);
		}
	}
	return ValidIgnoredActors;
}

bool UWeaponState::GetIsActorIgnored(const AActor* Actor) const
{
	if (not IsValid(Actor))
	{
		return false;
	}
	for (const FWeaponIgnoredActorEntry& Entry : M_IgnoredActorEntries)
	{
		if (Entry.Actor.Get() == Actor && Entry.ReasonMask != 0)
		{
			return true;
		}
	}
	return false;
}

#include "WeaponData_Fire.inl"

bool UWeaponState::GetHasModuleRestriction(const TArray<TWeakObjectPtr<UObject>>& Sources)
{
	for (const TWeakObjectPtr<UObject>& Source : Sources)
	{
		if (Source.IsValid())
		{
			return true;
		}
	}
	return false;
}

void UWeaponState::SetModuleFireRestriction(UObject* Source, const bool bBlocked)
{
	if (not IsValid(Source))
	{
		return;
	}
	if (bBlocked)
	{
		M_ModuleFireRestrictionSources.AddUnique(TWeakObjectPtr<UObject>(Source));
		StopFire(false, true);
		return;
	}
	M_ModuleFireRestrictionSources.Remove(TWeakObjectPtr<UObject>(Source));
}

void UWeaponState::SetModuleReloadRestriction(UObject* Source, const bool bBlocked)
{
	if (not IsValid(Source))
	{
		return;
	}
	if (bBlocked)
	{
		M_ModuleReloadRestrictionSources.AddUnique(TWeakObjectPtr<UObject>(Source));
		return;
	}
	M_ModuleReloadRestrictionSources.Remove(TWeakObjectPtr<UObject>(Source));
}

void UWeaponState::StopFire(
	const bool bStopReload,
	const bool bStopCoolDown)
{
	if (not World)
	{
		return;
	}
	if (FRTSNetRole::GetIsNetworkedMatch(World))
	{
		if (not bM_NetClient && bStopCoolDown && bM_IsOnCooldown && not bM_IsReloading
			&& M_AmountLeftInBurst > 0 && not bM_NetLoop && World->GetTimerManager().IsTimerActive(M_WeaponTimerHandle))
		{
			NetNoteTrigger(0, 0.f);
		}
		bM_NetLoop = false;
		RTS_NET_WEAPON_WRITE(StopFire);
		World->GetTimerManager().ClearTimer(M_NetRounds);
	}
	OnStopFire();
	if (bM_IsReloading)
	{
		if (bStopReload)
		{
			// Stop reload.
			World->GetTimerManager().ClearTimer(M_WeaponTimerHandle);
			bM_IsReloading = false;
			RTS_NET_WEAPON_WRITE(ReloadStop);
			OnReloadTimerChanged.Broadcast();
		}
		return;
	}
	// On cooldown but not reloading?
	if (bM_IsOnCooldown)
	{
		if (bStopCoolDown)
		{
			// Stop cooldown.
			World->GetTimerManager().ClearTimer(M_WeaponTimerHandle);
			bM_IsOnCooldown = false;
			OnCooldownShutDown();
		}
	}
	else
	{
		// Stop weapon fire.
		World->GetTimerManager().ClearTimer(M_WeaponTimerHandle);
	}
}

void UWeaponState::DisableWeapon()
{
	StopFire(true, true);
	OnDisableWeapon();
}

float UWeaponState::GetRange() const
{
	return WeaponData.Range;
}

float UWeaponState::GetWeaponRangeBehaviourAdjusted() const
{
	return WeaponData.Range;
}

float UWeaponState::GetFlightRangeMltForCurrentTarget() const
{
	// Aircraft-mounted weapons already fly at their target's altitude; only ground weapons get anti-air reach.
	if (bIsAircraftWeapon || not WeaponOwner)
	{
		return 1.0f;
	}

	const AActor* TargetActor = WeaponOwner->GetTargetActor(WeaponIndex);
	return FWeaponRangeData::GetRangeMltForTarget(FWeaponRangeData::GetIsAntiAirRangeTarget(TargetActor));
}

float UWeaponState::GetProjectileSpeedMltForCurrentTarget() const
{
	// Aircraft-mounted weapons are not anti-air; only ground weapons shooting at an aircraft get faster shells.
	if (bIsAircraftWeapon || not WeaponOwner)
	{
		return 1.0f;
	}

	const AActor* TargetActor = WeaponOwner->GetTargetActor(WeaponIndex);
	if (not FWeaponRangeData::GetIsAntiAirRangeTarget(TargetActor))
	{
		return 1.0f;
	}
	return DeveloperSettings::GameBalance::Weapons::Projectiles::AntiAirProjectileSpeedMlt;
}

AActor* UWeaponState::GetCurrentTargetActor() const
{
	return WeaponOwner ? WeaponOwner->GetTargetActor(WeaponIndex) : nullptr;
}

void UWeaponState::ForceInstantReload()
{
	OnReloadFinished();
}

void UWeaponState::StartReloadWhenNotFull()
{
	if (not bM_IsReloading && not IsWeaponFullyLoaded())
	{
		Reload();
	}
}

bool UWeaponState::IsWeaponFullyLoaded() const
{
	return M_CurrentMagCapacity == WeaponData.MagCapacity;
}

const FWeaponData& UWeaponState::GetRawWeaponData() const
{
	return WeaponData;
}

float UWeaponState::GetShellAdjustedProjectileSpeed() const
{
	return WeaponData.ProjectileMovementSpeed
		* WeaponDataShellSpeed::GetProjectileSpeedMltForShellType(WeaponData.ShellType);
}

float UWeaponState::GetProjectileSpeedAgainstAircraft() const
{
	// AProjectile::SetupProjectileForNewLaunch speeds up shells fired at aircraft.
	return GetShellAdjustedProjectileSpeed()
		* DeveloperSettings::GameBalance::Weapons::Projectiles::AntiAirProjectileSpeedMlt;
}

FWeaponVFX* UWeaponState::GetWeaponVfx()
{
	return &M_WeaponVfx;
}

const FWeaponVFX* UWeaponState::GetWeaponVfx() const
{
	return &M_WeaponVfx;
}

FWeaponData* UWeaponState::GetWeaponDataToUpgrade()
{
	return &WeaponData;
}

void UWeaponState::Upgrade(const FBehaviourWeaponAttributes& BehaviourWeaponAttributes, const bool bAddUpgrade)
{
	FWeaponData* WeaponDataToUpgrade = GetWeaponDataToUpgrade();
	if (WeaponDataToUpgrade == nullptr)
	{
		return;
	}

	const bool bShouldNotifyRangeChange = not FMath::IsNearlyZero(BehaviourWeaponAttributes.Range);
	FBehaviourWeaponAttributes& CurrentBehaviourAttributes = WeaponDataToUpgrade->BehaviourAttributes;

	WeaponDataToUpgrade->BaseDamage -= CurrentBehaviourAttributes.Damage;
	WeaponDataToUpgrade->Range -= CurrentBehaviourAttributes.Range;
	WeaponDataToUpgrade->WeaponCalibre -= static_cast<float>(CurrentBehaviourAttributes.WeaponCalibre);
	WeaponDataToUpgrade->ArmorPen -= CurrentBehaviourAttributes.ArmorPenetration;
	WeaponDataToUpgrade->ArmorPenMaxRange -= CurrentBehaviourAttributes.ArmorPenetrationMaxRange;
	WeaponDataToUpgrade->ReloadSpeed -= CurrentBehaviourAttributes.ReloadSpeed;
	WeaponDataToUpgrade->Accuracy -= CurrentBehaviourAttributes.Accuracy;
	WeaponDataToUpgrade->MagCapacity -= CurrentBehaviourAttributes.MagSize;
	WeaponDataToUpgrade->BaseCooldown -= CurrentBehaviourAttributes.BaseCooldown;
	WeaponDataToUpgrade->TNTExplosiveGrams -= CurrentBehaviourAttributes.TnTGrams;
	WeaponDataToUpgrade->ShrapnelRange -= CurrentBehaviourAttributes.ShrapnelRange;
	WeaponDataToUpgrade->ShrapnelDamage -= CurrentBehaviourAttributes.ShrapnelDamage;
	WeaponDataToUpgrade->ShrapnelParticles -= CurrentBehaviourAttributes.ShrapnelParticles;
	WeaponDataToUpgrade->ShrapnelPen -= CurrentBehaviourAttributes.ShrapnelPen;

	if (bAddUpgrade)
	{
		CurrentBehaviourAttributes.Damage += BehaviourWeaponAttributes.Damage;
		CurrentBehaviourAttributes.Range += BehaviourWeaponAttributes.Range;
		CurrentBehaviourAttributes.WeaponCalibre += BehaviourWeaponAttributes.WeaponCalibre;
		CurrentBehaviourAttributes.ArmorPenetration += BehaviourWeaponAttributes.ArmorPenetration;
		CurrentBehaviourAttributes.ArmorPenetrationMaxRange += BehaviourWeaponAttributes.ArmorPenetrationMaxRange;
		CurrentBehaviourAttributes.ReloadSpeed += BehaviourWeaponAttributes.ReloadSpeed;
		CurrentBehaviourAttributes.Accuracy += BehaviourWeaponAttributes.Accuracy;
		CurrentBehaviourAttributes.MagSize += BehaviourWeaponAttributes.MagSize;
		CurrentBehaviourAttributes.BaseCooldown += BehaviourWeaponAttributes.BaseCooldown;
		CurrentBehaviourAttributes.TnTGrams += BehaviourWeaponAttributes.TnTGrams;
		CurrentBehaviourAttributes.ShrapnelRange += BehaviourWeaponAttributes.ShrapnelRange;
		CurrentBehaviourAttributes.ShrapnelDamage += BehaviourWeaponAttributes.ShrapnelDamage;
		CurrentBehaviourAttributes.ShrapnelParticles += BehaviourWeaponAttributes.ShrapnelParticles;
		CurrentBehaviourAttributes.ShrapnelPen += BehaviourWeaponAttributes.ShrapnelPen;
		CurrentBehaviourAttributes.FlameAngle += BehaviourWeaponAttributes.FlameAngle;
		CurrentBehaviourAttributes.DamageTicks += BehaviourWeaponAttributes.DamageTicks;
	}
	else
	{
		CurrentBehaviourAttributes.Damage -= BehaviourWeaponAttributes.Damage;
		CurrentBehaviourAttributes.Range -= BehaviourWeaponAttributes.Range;
		CurrentBehaviourAttributes.WeaponCalibre -= BehaviourWeaponAttributes.WeaponCalibre;
		CurrentBehaviourAttributes.ArmorPenetration -= BehaviourWeaponAttributes.ArmorPenetration;
		CurrentBehaviourAttributes.ArmorPenetrationMaxRange -= BehaviourWeaponAttributes.ArmorPenetrationMaxRange;
		CurrentBehaviourAttributes.ReloadSpeed -= BehaviourWeaponAttributes.ReloadSpeed;
		CurrentBehaviourAttributes.Accuracy -= BehaviourWeaponAttributes.Accuracy;
		CurrentBehaviourAttributes.MagSize -= BehaviourWeaponAttributes.MagSize;
		CurrentBehaviourAttributes.BaseCooldown -= BehaviourWeaponAttributes.BaseCooldown;
		CurrentBehaviourAttributes.TnTGrams -= BehaviourWeaponAttributes.TnTGrams;
		CurrentBehaviourAttributes.ShrapnelRange -= BehaviourWeaponAttributes.ShrapnelRange;
		CurrentBehaviourAttributes.ShrapnelDamage -= BehaviourWeaponAttributes.ShrapnelDamage;
		CurrentBehaviourAttributes.ShrapnelParticles -= BehaviourWeaponAttributes.ShrapnelParticles;
		CurrentBehaviourAttributes.ShrapnelPen -= BehaviourWeaponAttributes.ShrapnelPen;
		CurrentBehaviourAttributes.FlameAngle -= BehaviourWeaponAttributes.FlameAngle;
		CurrentBehaviourAttributes.DamageTicks -= BehaviourWeaponAttributes.DamageTicks;
	}

	WeaponDataToUpgrade->BaseDamage += CurrentBehaviourAttributes.Damage;
	WeaponDataToUpgrade->Range += CurrentBehaviourAttributes.Range;
	WeaponDataToUpgrade->WeaponCalibre += static_cast<float>(CurrentBehaviourAttributes.WeaponCalibre);
	WeaponDataToUpgrade->ArmorPen += CurrentBehaviourAttributes.ArmorPenetration;
	WeaponDataToUpgrade->ArmorPenMaxRange += CurrentBehaviourAttributes.ArmorPenetrationMaxRange;
	WeaponDataToUpgrade->ReloadSpeed += CurrentBehaviourAttributes.ReloadSpeed;
	WeaponDataToUpgrade->Accuracy += CurrentBehaviourAttributes.Accuracy;
	WeaponDataToUpgrade->MagCapacity += CurrentBehaviourAttributes.MagSize;
	WeaponDataToUpgrade->BaseCooldown += CurrentBehaviourAttributes.BaseCooldown;
	WeaponDataToUpgrade->TNTExplosiveGrams += CurrentBehaviourAttributes.TnTGrams;
	WeaponDataToUpgrade->ShrapnelRange += CurrentBehaviourAttributes.ShrapnelRange;
	WeaponDataToUpgrade->ShrapnelDamage += CurrentBehaviourAttributes.ShrapnelDamage;
	WeaponDataToUpgrade->ShrapnelParticles += CurrentBehaviourAttributes.ShrapnelParticles;
	WeaponDataToUpgrade->ShrapnelPen += CurrentBehaviourAttributes.ShrapnelPen;

	if (bShouldNotifyRangeChange && WeaponOwner.GetInterface())
	{
		WeaponOwner->OnWeaponBehaviourChangesRange(this, GetWeaponRangeBehaviourAdjusted());
	}
}

FWeaponData UWeaponState::GetWeaponDataAdjustedForShellType() const
{
	if (WeaponData.ShellType == EWeaponShellType::Shell_APHE || WeaponData.ShellType == EWeaponShellType::Shell_AP)
	{
		return WeaponData;
	}
	return GLOBAL_GetWeaponDataForShellType(WeaponData);
}

bool UWeaponState::ChangeWeaponShellType(const EWeaponShellType NewShellType)
{
	if (WeaponData.ShellTypes.Contains(NewShellType))
	{
		if (WeaponData.ShellType != NewShellType)
		{
			M_WeaponVfx.ShellSpecificVfxOverwrites.HandleWeaponShellChange(WeaponData.ShellType, NewShellType,
			                                                               M_WeaponVfx.BounceSound,
			                                                               M_WeaponVfx.BounceEffect,
			                                                               M_WeaponVfx.SurfaceImpactEffects);
			WeaponData.ShellType = NewShellType;

			OnWeaponShellTypeChanged.Broadcast(NewShellType);
			return true;
		}
		return false;
	}
	ReportErrorForWeapon(
		"Attempted to change weapon shell type to a type not supported by the weapon."
		"New shell type: " + UEnum::GetValueAsString(NewShellType));
	return false;
}

void UWeaponState::ChangeOwningPlayer(const int32 NewOwningPlayer)
{
	// Same rule as at init: a weapon never fires for the neutral owner, whose queries would ignore nobody.
	OwningPlayer = WeaponStateOwnerResolution::ResolveWeaponStateOwner(NewOwningPlayer, MeshComponent);
	if (FRTSPlayers::HasMatchRoles() && OwningPlayer == INDEX_NONE)
	{
		DisableWeapon();
		return;
	}
	TraceChannel = FRTSPlayerCollision::GetWeaponTraceChannel(OwningPlayer);
}

void UWeaponState::OverwriteCachedWeaponData(const FWeaponData& NewWeaponData)
{
	WeaponData = NewWeaponData;
	M_CurrentMagCapacity = WeaponData.MagCapacity;
	RefreshDamageTypeClass();
}

void UWeaponState::BeginDestroy()
{
	if (World)
	{
		World->GetTimerManager().ClearTimer(M_WeaponTimerHandle);
	}
	UObject::BeginDestroy();
}

void UWeaponState::OnStopFire()
{
	// Extra functionality that needs to stop once the weapon stops firing.
}

void UWeaponState::OnDisableWeapon()
{
	// Extra functionality for when the weapon is disabled.
}

void UWeaponState::OnReloadFinished_PostReload()
{
	// Extra functionality for weapon-specific post reload handling.
}

void UWeaponState::InitWeaponState(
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
	const float NewBurstCooldown,
	const int32 NewSingleBurstAmountMaxBurstAmount,
	const int32 NewMinBurstAmount,
	const bool bNewCreateShellCasingOnEveryRandomBurst, const bool bIsLaserOrFlame)
{
	OwningPlayer = WeaponStateOwnerResolution::ResolveWeaponStateOwner(NewOwningPlayer, NewMeshComponent);
	TraceChannel = FRTSPlayerCollision::GetWeaponTraceChannel(OwningPlayer);

	WeaponIndex = NewWeaponIndex;
	M_WeaponName = NewWeaponName;
	WeaponOwner = NewWeaponOwner;
	MeshComponent = NewMeshComponent;
	FireSocketName = NewFireSocketName;
	World = NewWorld;
	bM_NetClient = FRTSNetRole::GetIsConnectedClient(World);
#if RTS_WITH_MAP_TESTS
	if (bM_NetClient)
	{
		FRTSNetSmokeFight::RegisterCounter(World, TEXT("kills"));
		FRTSNetSmokeFight::RegisterCounter(World, TEXT("gameplay_rolls"));
	}
#endif
	bM_CreateShellCaseOnEachRandomBurst = bNewCreateShellCasingOnEveryRandomBurst;
	// Init weapon data; needs world to be set!!
	UpdateWeaponDataForOwningPlayer(NewWeaponName, OwningPlayer);
	// Refresh damage type class now that we have loaded the data.
	RefreshDamageTypeClass();
	M_WeaponVfx = NewWeaponVFX;
	InitSmallArmsMuzzle();
	WeaponShellCase = NewWeaponShellCase;
	// Setup references
	WeaponShellCase.InitShellCase(NewMeshComponent, NewWorld);
	M_CurrentMagCapacity = WeaponData.MagCapacity;
	// Setup burst related logic and binds the right fire mode to the FireModeFunc.
	InitWeaponMode(NewWeaponFireMode, NewSingleBurstAmountMaxBurstAmount, NewMinBurstAmount,
	               NewBurstCooldown);

	if (not bIsLaserOrFlame)
	{
		const int32 Capacity = FWeaponImpactPool::RecommendCapacity(WeaponData, M_WeaponFireMode, M_BurstCooldown);
		// todo remove.
		// const FString WeaponName = UEnum::GetValueAsString(M_WeaponName);
		// const FString MagCapacityAndReloadSpeed = "Mag cap: " + FString::FromInt(WeaponData.MagCapacity) + " rel: " +
		// 	FString::SanitizeFloat(WeaponData.ReloadSpeed);
		// const FString MaxBurstAndBurstCooldown = "Max Burst: " + FString::FromInt(NewSingleBurstAmountMaxBurstAmount) +
		// 	" burstcool: " +
		// 	FString::SanitizeFloat(NewBurstCooldown);
		//
		// const FString TotalDebug = "Recommended Capacity = " + FString::FromInt(Capacity) + "\nfor weapon " + WeaponName
		// 	+ "\n" +
		// 	MagCapacityAndReloadSpeed + "\n" + MaxBurstAndBurstCooldown;
		// RTSFunctionLibrary::DisplayNotification(TotalDebug);

		M_ImpactPool.Initialize(World, M_WeaponVfx.ImpactAttenuation, M_WeaponVfx.ImpactConcurrency, Capacity,
		                        WeaponData.WeaponCalibre);
	}

	if (IsValid(WeaponOwner.GetObject()))
	{
		WeaponOwner->OnWeaponAdded(WeaponIndex, this);
	}

	// Bind the cooldown delegate to the cooldown function.
	M_CoolDownDel = FTimerDelegate::CreateUObject(this, &UWeaponState::OnCoolDownFinished);
	// Bind the reload delegate to the reload function.
	M_ReloadDel = FTimerDelegate::CreateUObject(this, &UWeaponState::OnReloadFinished);
}

void UWeaponState::RefreshDamageTypeClass()
{
	DamageTypeClass = FRTSWeaponHelpers::GetDamageTypeClass(WeaponData.DamageType);
}

#include "RTS_Survival/Weapons/WeaponData/WeaponData_FireSingleShot.inl"
bool UWeaponState::ConsumeLaunchSoundForShot()
{
	if (not WeaponData.bPlayLaunchSoundOncePerBurst || M_WeaponFireMode != EWeaponFireMode::RandomBurst)
	{
		return true;
	}
	if (bM_BurstLaunchSoundPlayed)
	{
		return false;
	}
	bM_BurstLaunchSoundPlayed = true;
	return true;
}

void UWeaponState::FireWeaponSystem()
{
	// Implemented in childs.
}

bool UWeaponState::GetShouldPlayWeaponAnimationBeforeFire() const
{
	return true;
}

void UWeaponState::Reload()
{
	if (bM_NetClient)
	{
		return;
	}
	if (GetHasModuleRestriction(M_ModuleReloadRestrictionSources))
	{
		return;
	}
	if (IsValid(World) && IsValid(WeaponOwner.GetObject()) && !bM_IsReloading && WeaponOwner->
		AllowWeaponToReload(WeaponIndex))
	{
		bM_IsReloading = true;
		bM_NetLoop = false;
		RTS_NET_WEAPON_WRITE(Reload);
		World->GetTimerManager().ClearTimer(M_WeaponTimerHandle);

		const float ReloadSpeed = GetTimeWithFlux(WeaponData.ReloadSpeed, WeaponData.CooldownFlux);
		World->GetTimerManager().SetTimer(M_WeaponTimerHandle, M_ReloadDel, ReloadSpeed, false);
		OnReloadTimerChanged.Broadcast();

		// Report the flux adjusted time so reload animations end exactly when the reload timer fires.
		WeaponOwner->OnReloadStart(WeaponIndex, ReloadSpeed);
		if (FRTSNetRole::GetIsNetworkedMatch(World))
		{
			FRTSWeaponCues::NoteReload(*this, ReloadSpeed);
		}
	}
}

#include "RTS_Survival/Weapons/WeaponData/WeaponData_ReloadProgress.inl"

void UWeaponState::OnReloadFinished()
{
	if (IsValid(World) && IsValid(WeaponOwner.GetObject()))
	{
		bM_IsReloading = false;
		RTS_NET_WEAPON_WRITE(ReloadDone);
		// Single fire weapons with mag capacity of 1 will have entered cooldown but reload on the next fire tick
		// therefore we need to reset the cooldown.
		bM_IsOnCooldown = false;
		M_CurrentMagCapacity = WeaponData.MagCapacity;
		World->GetTimerManager().ClearTimer(M_WeaponTimerHandle);
		WeaponOwner->OnReloadFinished(WeaponIndex);
		OnReloadFinished_PostReload();
		// Broadcast mag consumption.
		OnMagConsumed.Broadcast(M_CurrentMagCapacity);
	}
}

void UWeaponState::CoolDown()
{
	if (IsValid(World) && !bM_IsOnCooldown)
	{
		bM_IsOnCooldown = true;
		World->GetTimerManager().ClearTimer(M_WeaponTimerHandle);
		const float CoolDownTime = GetTimeWithFlux(WeaponData.BaseCooldown, WeaponData.CooldownFlux);
		World->GetTimerManager().SetTimer(M_WeaponTimerHandle, M_CoolDownDel, CoolDownTime, false);
	}
}

void UWeaponState::OnCoolDownFinished()
{
	if (World)
	{
		World->GetTimerManager().ClearTimer(M_WeaponTimerHandle);
		bM_IsOnCooldown = false;
	}
}

bool UWeaponState::FluxDamageHitActor_DidActorDie(
	AActor* HitActor,
	const float BaseDamageToFlux)
{
	if (FRTSNetRole::GetIsConnectedClient(World))
	{
#if RTS_WITH_MAP_TESTS
		FRTSNetSmokeFight::Counter(TEXT("gameplay_rolls"), 1);
#endif
		return false;
	}
	const float Dmg = FRTSWeaponHelpers::GetDamageWithFlux(BaseDamageToFlux, WeaponData.DamageFlux);

	DamageEvent.DamageTypeClass = DamageTypeClass;

	RTS_MAPTEST_DAMAGE_ATTACKER_WEAPON_SCOPE(OwningPlayer, this);
	const float Result = HitActor->TakeDamage(Dmg, DamageEvent, /*Instigator=*/nullptr, /*Causer=*/nullptr);
	return Result == 0.f;
}

void UWeaponState::OnActorKilled(AActor* KilledActor) const
{
	if (FRTSNetRole::GetIsConnectedClient(World))
	{
#if RTS_WITH_MAP_TESTS
		FRTSNetSmokeFight::Counter(TEXT("kills"), 1);
#endif
		return;
	}
	QUICK_SCOPE_CYCLE_COUNTER(STAT_Weapon_OnActorKilled);
	if (IsValid(WeaponOwner.GetObject()))
	{
		WeaponOwner->OnWeaponKilledActor(WeaponIndex, KilledActor);
	}
}

void UWeaponState::CreateWeaponImpact(const FVector& HitLocation, const ERTSSurfaceType HitSurface,
                                      const FRotator& ImpactRotation)
{
	QUICK_SCOPE_CYCLE_COUNTER(STAT_Weapon_CreateWeaponImpact);
	if (not IsValid(World))
	{
		return;
	}

	if (const FRTSSurfaceImpactData* SurfaceData = M_WeaponVfx.SurfaceImpactEffects.Find(HitSurface))
	{
		USoundCue* ImpactSound = SurfaceData->ImpactSound;
		UNiagaraSystem* ImpactFx = SurfaceData->ImpactEffect;

		// Use pooled emitters; swap assets if needed; then restart.
		M_ImpactPool.PlayImpact(HitLocation, ImpactRotation, ImpactFx, M_WeaponVfx.ImpactScale, ImpactSound);
		return;
	}

	const FString SurfaceTypeString = FRTS_PhysicsHelper::GetSurfaceTypeString(HitSurface);
	ReportErrorForWeapon(
		"Could not find impact effect for surface type: " + SurfaceTypeString + " in weapon: " +
		UEnum::GetValueAsString(M_WeaponName));
}

void UWeaponState::CreateWeaponNonPenVfx(const FVector& HitLocation, const FRotator& BounceNormal,
                                         const bool bHandleSound)
{
	if (not IsValid(World))
	{
		return;
	}
	USoundBase* SoundAsset = bHandleSound ? M_WeaponVfx.BounceSound : nullptr;

	// Route through the same pool. For consistency we pass the provided normal/rotator.
	M_ImpactPool.PlayBounce(
		HitLocation,
		BounceNormal,
		M_WeaponVfx.BounceEffect,
		M_WeaponVfx.BounceScale,
		SoundAsset,
		// If we use the HE overwrite then we set a special param to scale the bounce depending on the calibre.
		M_WeaponVfx.ShellSpecificVfxOverwrites.GetIsUsingHeBounceOverwrite());
}

void UWeaponState::PlayPooledImpactSound(const FVector& HitLocation, USoundBase* Sound)
{
	M_ImpactPool.PlaySound(HitLocation, Sound);
}

void UWeaponState::PlayPooledBounceSound(const FVector& HitLocation, USoundBase* Sound)
{
	M_ImpactPool.PlayBounceSound(HitLocation, Sound);
}

void UWeaponState::ReportErrorForWeapon(const FString& ErrorMessage) const
{
	const FString MyName = UEnum::GetValueAsString(M_WeaponName);
	RTSFunctionLibrary::ReportError(ErrorMessage + "\n Weapon Name: " + MyName);
}

TPair<FVector, FVector> UWeaponState::GetLaunchAndForwardVector() const
{
	FVector LaunchLocation;
	FVector ForwardVector;
	if (MeshComponent)
	{
		LaunchLocation = MeshComponent->GetSocketLocation(FireSocketName);
		const FQuat SocketRotation = MeshComponent->GetSocketQuaternion(FireSocketName);
		ForwardVector = SocketRotation.GetForwardVector();

		// draw debug of socket forward vector 200 units.
		if constexpr (DeveloperSettings::Debugging::GTurret_Master_Compile_DebugSymbols)
		{
			if (World)
			{
				DrawDebugLine(World, LaunchLocation, LaunchLocation + ForwardVector * 200, FColor::Red, false, 0.1f, 0,
				              5.f);
			}
		}
	}
	return TPair<FVector, FVector>(LaunchLocation, ForwardVector);
}

float UWeaponState::GetTimeWithFlux(
	float BaseTime,
	int32 FluxPercentage) const
{
#if RTS_WITH_MAP_TESTS
	if (FRTSNetRole::GetIsConnectedClient(World))
	{
#if RTS_WITH_MAP_TESTS
		FRTSNetSmokeFight::Counter(TEXT("gameplay_rolls"), 1);
#endif
	}
#endif
	return FMath::RandRange(BaseTime * (1.0f - FluxPercentage / 100.0f),
	                        BaseTime * (1.0f + FluxPercentage / 100.0f));
}

void UWeaponState::UpdateWeaponDataForOwningPlayer(const EWeaponName WeaponNameObtainValues,
                                                   const int32 OwningPlayerOfWeapon)
{
	if (not World)
	{
		RTSFunctionLibrary::ReportError("World not valid for weapon + " + GetName());
		return;
	}
	ACPPGameState* GameState = Cast<ACPPGameState>(World->GetGameState());
	if (GameState)
	{
		const FWeaponData* NewData = GameState->GetWeaponDataOfPlayer(OwningPlayerOfWeapon, WeaponNameObtainValues);
		if (NewData)
		{
			WeaponData.CopyWeaponDataValues(NewData);
			return;
		}
		ReportErrorForWeapon(
			"Could not find weapon data in game state for player: " + FString::FromInt(OwningPlayerOfWeapon)
			+ "\n Weapon Name: " + UEnum::GetValueAsString(WeaponNameObtainValues)
			+ "\n Using default fallback weapon data.");
		NewData = GameState->GetDefaultFallBackWeapon();
		if (NewData)
		{
			WeaponData.CopyWeaponDataValues(NewData);
		}
	}
}

void UWeaponState::InitWeaponMode(
	const EWeaponFireMode FireMode,
	const uint32 MaxBurstAmount,
	const uint32 MinBurstAmount,
	const float BurstCooldown)
{
	M_WeaponFireMode = FireMode;
	switch (FireMode)
	{
	case EWeaponFireMode::Single:
		FireModeFunc = &UWeaponState::FireSingleShot;
		break;
	case EWeaponFireMode::SingleBurst:
		FireModeFunc = &UWeaponState::FireSingleBurst;
		M_WeaponFireMode = EWeaponFireMode::SingleBurst;
		M_BurstModeDel = FTimerDelegate::CreateUObject(this, &UWeaponState::OnSingleBurst);
		M_MaxBurstAmount = MaxBurstAmount;
		M_BurstCooldown = BurstCooldown;
		break;
	case EWeaponFireMode::RandomBurst:
		FireModeFunc = &UWeaponState::FireRandomBurst;
		M_MaxBurstAmount = MaxBurstAmount;
		M_MinBurstAmount = MinBurstAmount;
		M_BurstModeDel = FTimerDelegate::CreateUObject(this, &UWeaponState::OnRandomBurst);
		M_BurstCooldown = BurstCooldown;
		break;
	}
}

#include "RTS_Survival/Weapons/WeaponData/WeaponData_LaunchVfx.inl"

void UWeaponState::InitSmallArmsMuzzle()
{
	M_SmallArmsMuzzle = FWeaponStateSmallArmsMuzzle();
	const URTSWeaponVFXSettings* VfxSettings = URTSWeaponVFXSettings::Get();
	const ESmallArmsMuzzleClass MuzzleClass = SmallArmsMuzzleClass::GetMuzzleClassForWeapon(M_WeaponName);
	const bool bHasBatchedLaunchEffect = VfxSettings != nullptr
		&& VfxSettings->bUseBatchedSmallArmsMuzzleVfx
		&& VfxSettings->GetIsSmallArmsLaunchEffectToBatch(M_WeaponVfx.LaunchEffectSettings.LaunchEffect);
	M_SmallArmsMuzzle.MuzzleClass = bHasBatchedLaunchEffect ? MuzzleClass : ESmallArmsMuzzleClass::None;
	M_SmallArmsMuzzle.DecidedForLaunchEffect = M_WeaponVfx.LaunchEffectSettings.LaunchEffect;
#if !UE_BUILD_SHIPPING
	// Once per weapon, owner and effect: shows in a log which weapons the batcher draws.
	static TSet<FString> LoggedWeapons;
	const UObject* OwnerObject = WeaponOwner.GetObject();
	const UClass* OwnerNativeClass = OwnerObject != nullptr ? OwnerObject->GetClass() : nullptr;
	while (OwnerNativeClass != nullptr && not OwnerNativeClass->IsNative())
	{
		OwnerNativeClass = OwnerNativeClass->GetSuperClass();
	}
	const FString Key = FString::Printf(
		TEXT("weapon=%s owner=%s effect=%s class=%d batched=%d"),
		*Global_GetWeaponEnumAsString(M_WeaponName),
		*GetNameSafe(OwnerNativeClass),
		*GetNameSafe(M_WeaponVfx.LaunchEffectSettings.LaunchEffect),
		static_cast<int32>(MuzzleClass),
		M_SmallArmsMuzzle.MuzzleClass != ESmallArmsMuzzleClass::None ? 1 : 0);
	if (MuzzleClass != ESmallArmsMuzzleClass::None && not LoggedWeapons.Contains(Key))
	{
		LoggedWeapons.Add(Key);
		UE_LOG(LogTemp, Log, TEXT("RTS_MUZZLE_VFX configured %s"), *Key);
	}
#endif
}

bool UWeaponState::TryDrawBatchedSmallArmsMuzzle(const FVector& FireDirection, const FVector& LaunchLocation)
{
	if (M_SmallArmsMuzzle.DecidedForLaunchEffect.Get() != M_WeaponVfx.LaunchEffectSettings.LaunchEffect)
	{
		// A behaviour swapped the launch effect: a special effect is drawn by the weapon itself, the standard one
		// (restored when the behaviour ends) by the batcher again.
		const double LastSmokePuffSeconds = M_SmallArmsMuzzle.LastSmokePuffSeconds;
		const TWeakObjectPtr<USmallArmsMuzzleVfxBatcher> Batcher = M_SmallArmsMuzzle.Batcher;
		InitSmallArmsMuzzle();
		M_SmallArmsMuzzle.LastSmokePuffSeconds = LastSmokePuffSeconds;
		M_SmallArmsMuzzle.Batcher = Batcher;
	}
	if (M_SmallArmsMuzzle.MuzzleClass == ESmallArmsMuzzleClass::None)
	{
		return false;
	}
	if (GetIsWeaponHiddenInGame())
	{
		// The batched effect is not attached to the weapon, so it would show a hidden enemy firing.
		return true;
	}
	USmallArmsMuzzleVfxBatcher* Batcher = GetSmallArmsMuzzleBatcher();
	const URTSWeaponVFXSettings* VfxSettings = URTSWeaponVFXSettings::Get();
	if (Batcher == nullptr || VfxSettings == nullptr)
	{
		return false;
	}
	const FSmallArmsMuzzleProfile Profile = VfxSettings->GetSmallArmsMuzzleProfile(M_SmallArmsMuzzle.MuzzleClass);
	const double NowSeconds = World->GetTimeSeconds();
	const bool bPuffsSmoke = NowSeconds - M_SmallArmsMuzzle.LastSmokePuffSeconds >= Profile.MinSecondsBetweenSmokePuffs;
	if (bPuffsSmoke)
	{
		M_SmallArmsMuzzle.LastSmokePuffSeconds = NowSeconds;
	}
#if RTS_WITH_MAP_TESTS
	SmallArmsMuzzleRoundAudit::NoteFlashDrawn(M_WeaponName, M_WeaponFireMode);
#endif
	Batcher->AddShot(
		LaunchLocation,
		FireDirection,
		Profile.FlashScale,
		bPuffsSmoke ? Profile.SmokeScale : 0.0f,
		Profile.SmokeLifetimeMlt);
	return true;
}

void UWeaponState::DrawBatchedSmallArmsMuzzleForBurstRound()
{
	if (M_SmallArmsMuzzle.bIsBurstStartRoundPending)
	{
		M_SmallArmsMuzzle.bIsBurstStartRoundPending = false;
		return;
	}
	// Weapons with their own launch effect keep one effect per burst (it may be authored as a burst).
	// A behaviour's launch effect swap is picked up by the next burst start, which runs the full launch path.
	if (M_SmallArmsMuzzle.MuzzleClass == ESmallArmsMuzzleClass::None)
	{
		return;
	}
	const TPair<FVector, FVector> LaunchAndForward = GetLaunchAndForwardVector();
	TryDrawBatchedSmallArmsMuzzle(LaunchAndForward.Value, LaunchAndForward.Key);
}

USmallArmsMuzzleVfxBatcher* UWeaponState::GetSmallArmsMuzzleBatcher()
{
	if (USmallArmsMuzzleVfxBatcher* CachedBatcher = M_SmallArmsMuzzle.Batcher.Get())
	{
		return CachedBatcher->GetIsReadyToDraw() ? CachedBatcher : nullptr;
	}
	constexpr double SecondsBetweenBatcherSearches = 1.0;
	if (not IsValid(World))
	{
		return nullptr;
	}
	const double NowSeconds = World->GetTimeSeconds();
	const bool bHasSearchedRecently = M_SmallArmsMuzzle.LastBatcherSearchSeconds >= 0.0
		&& NowSeconds - M_SmallArmsMuzzle.LastBatcherSearchSeconds < SecondsBetweenBatcherSearches;
	if (bHasSearchedRecently)
	{
		return nullptr;
	}
	M_SmallArmsMuzzle.LastBatcherSearchSeconds = NowSeconds;
	USmallArmsMuzzleVfxBatcher* FoundBatcher = USmallArmsMuzzleVfxBatcher::FindReadyBatcher(World);
	M_SmallArmsMuzzle.Batcher = FoundBatcher;
	return FoundBatcher;
}

bool UWeaponState::GetIsWeaponHiddenInGame() const
{
	if (not IsValid(MeshComponent))
	{
		return false;
	}
	if (not MeshComponent->IsVisible())
	{
		return true;
	}
	for (const AActor* Actor = MeshComponent->GetOwner(); Actor != nullptr; Actor = Actor->GetAttachParentActor())
	{
		if (Actor->IsHidden())
		{
			return true;
		}
	}
	return false;
}

void UWeaponState::OnCooldownShutDown()
{
	if (M_WeaponFireMode == EWeaponFireMode::SingleBurst && M_CurrentMagCapacity < M_MaxBurstAmount)
	{
		// Not enough for a full burst; the weapon would start reloading at the next fire tick anyway so do that now.
		M_CurrentMagCapacity = 0;
		OnMagConsumed.Broadcast(M_CurrentMagCapacity);
		M_AmountLeftInBurst = 0;
		Reload();
	}
}

EWeaponFireMode UWeaponState::GetMyFireMode() const
{
	return M_WeaponFireMode;
}

UNiagaraComponent* UWeaponState::GetOrCreateLaunchNiagaraForSocket(
	const FName& SocketName,
	const FRotator& /*LaunchRotation*/,
	const FVector& /*LaunchLocation*/)
{
	if (not MeshComponent || SocketName.IsNone())
	{
		return nullptr;
	}

	// Return cached if still valid and still using the desired launch effect.
	if (TWeakObjectPtr<UNiagaraComponent>* Found = M_LaunchNiagaraBySocket.Find(SocketName))
	{
		if (not Found->IsValid())
		{
			// weak ptr expired -> remove and recreate
			M_LaunchNiagaraBySocket.Remove(SocketName);
			RTSFunctionLibrary::ReportError("niagara component (CACHED) got invalid! respawning one!");
		}
		else
		{
			UNiagaraComponent* const CachedNiagaraComponent = Found->Get();
			UNiagaraSystem* const DesiredLaunchEffect = M_WeaponVfx.LaunchEffectSettings.LaunchEffect;
			if (CachedNiagaraComponent->GetAsset() == DesiredLaunchEffect)
			{
				return CachedNiagaraComponent;
			}

			CachedNiagaraComponent->DestroyComponent();
			M_LaunchNiagaraBySocket.Remove(SocketName);
		}
	}

	// Create once and attach to the muzzle socket (keeps designer scale/attachment).
	UNiagaraComponent* NiagaraComp = UNiagaraFunctionLibrary::SpawnSystemAttached(
		M_WeaponVfx.LaunchEffectSettings.LaunchEffect,
		MeshComponent,
		SocketName,
		FVector::ZeroVector,
		FRotator::ZeroRotator,
		M_WeaponVfx.LaunchScale,
		EAttachLocation::SnapToTarget,
		/*bAutoDestroy*/ false,
		ENCPoolMethod::None,
		/*bPreCullCheck*/ true,
		/*bAutoActivate*/ false);

	if (not NiagaraComp)
	{
		return nullptr;
	}

	// One-time static parameters extracted to a dedicated helper.
	InitializeLaunchNiagaraStaticParams(NiagaraComp);

	// Cache and return.
	M_LaunchNiagaraBySocket.Add(SocketName, NiagaraComp);
	return NiagaraComp;
}

void UWeaponState::InitializeLaunchNiagaraStaticParams(UNiagaraComponent* const NiagaraComp) const
{
	if (not NiagaraComp)
	{
		return;
	}

	switch (M_WeaponVfx.LaunchEffectSettings.UseLaunchSettings)
	{
	case EWeaponLaunchSettingsType::None:
		return;
	case EWeaponLaunchSettingsType::ColorByShellType:
		SetColorByShellTypeInitParams(NiagaraComp);
		return;
	case EWeaponLaunchSettingsType::DirectSetColorOnTanklaunchSmoke:
		SetDirectSetColorOnTanklaunchSmokeInitParams(NiagaraComp);
		return;
	case EWeaponLaunchSettingsType::DirectLifeTimeSizeScale:
		SetDirectLifeTimeSizeScaleInitParams(NiagaraComp);
		return;
	}
}

void UWeaponState::SetColorByShellTypeInitParams(UNiagaraComponent* NiagaraComp) const
{
	using namespace LaunchVfx;

	// Lifetime scales with weapon cadence (multi-burst lives longer) and designer multiplier.
	float LifeTime = (WeaponData.MagCapacity > 1) ? WeaponData.BaseCooldown : 1.f;
	LifeTime *= M_WeaponVfx.LaunchEffectSettings.LifeTimeMlt;
	NiagaraComp->SetFloatParameter(LifeTimeName, LifeTime);

	NiagaraComp->SetFloatParameter(
		LightMltName,
		M_WeaponVfx.LaunchEffectSettings.LightIntensityMlt * BaseLightIntensity);

	const float WeaponCalibreNormalized = FMath::Min(
		DeveloperSettings::GamePlay::Projectile::ProjectilesVfx::MaxLaunchVfxMlt, WeaponData.WeaponCalibre / 76.f);
	NiagaraComp->SetFloatParameter(WeaponCalibreName, WeaponCalibreNormalized);

	NiagaraComp->SetBoolParameter(
		UseGroundSmokeName,
		M_WeaponVfx.LaunchEffectSettings.bUseGroundLaunchSmoke);

	NiagaraComp->SetBoolParameter(
		UseMuzzleSmokeName,
		M_WeaponVfx.LaunchEffectSettings.bUseMuzzleLaunchSmoke);

	if (M_WeaponVfx.LaunchEffectSettings.bUseGroundLaunchSmoke)
	{
		NiagaraComp->SetFloatParameter(
			GroundZOffsetName,
			M_WeaponVfx.LaunchEffectSettings.GroundZOffset);
	}
}

void UWeaponState::SetDirectLifeTimeSizeScaleInitParams(UNiagaraComponent* NiagaraComp) const
{
	const float LifeTime = M_WeaponVfx.LaunchEffectSettings.LifeTimeMlt;
	const float SizeMlt = M_WeaponVfx.LaunchEffectSettings.SizeMlt;
	NiagaraComp->SetFloatParameter(LaunchVfx::LifeTimeName, LifeTime);
	NiagaraComp->SetFloatParameter(LaunchVfx::DirectSizeMltName, SizeMlt);
}

void UWeaponState::SetDirectSetColorOnTanklaunchSmokeInitParams(UNiagaraComponent* NiagaraComp) const
{
	SetColorByShellTypeInitParams(NiagaraComp);

	const FLinearColor LaunchAndSmokeColor = M_WeaponVfx.LaunchEffectSettings.DirectSetColorOnTanklaunchSmoke;
	NiagaraComp->SetColorParameter(LaunchVfx::WeaponShellColorName, LaunchAndSmokeColor);
	NiagaraComp->SetColorParameter(LaunchVfx::GroundSmokeColor, LaunchAndSmokeColor);
}

void UWeaponState::UpdateAllCachedLaunchColorsIfShellChanged()
{
	const EWeaponShellType CurrentShell = WeaponData.ShellType;
	if (CurrentShell == M_LastShellTypeForLaunchVfx)
	{
		return; // no-op; nothing to update
	}

	using namespace LaunchVfx;

	const FLinearColor MuzzleColor = GLOBAL_GetShellColor(CurrentShell);
	const FLinearColor GroundSmokeCol = GLOBAL_GetShellGroundSmokeColor(CurrentShell);
	const bool bUseGroundSmoke = M_WeaponVfx.LaunchEffectSettings.bUseGroundLaunchSmoke;

	// Push new colors to every cached component (valid only).
	for (TPair<FName, TWeakObjectPtr<UNiagaraComponent>>& Pair : M_LaunchNiagaraBySocket)
	{
		if (not Pair.Value.IsValid())
		{
			continue;
		}
		UNiagaraComponent* const Comp = Pair.Value.Get();

		Comp->SetColorParameter(WeaponShellColorName, MuzzleColor);

		if (bUseGroundSmoke)
		{
			Comp->SetColorParameter(GroundSmokeColor, GroundSmokeCol);
		}
	}

	M_LastShellTypeForLaunchVfx = CurrentShell;
}

void UWeaponStateDirectHit::InitDirectHitWeapon(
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
	const float NewBurstCooldown,
	const int32 NewSingleBurstAmountMaxBurstAmount,
	const int32 NewMinBurstAmount,
	const bool bNewCreateShellCasingOnEveryRandomBurst)
{
	WeaponHitType = EWeaponSystemType::DirectHit;
	InitWeaponState(
		NewOwningPlayer,
		NewWeaponIndex,
		NewWeaponName,
		NewWeaponBurstMode,
		NewWeaponOwner,
		NewMeshComponent,
		NewFireSocketName,
		NewWorld,
		NewWeaponVFX,
		NewWeaponShellCase,
		NewBurstCooldown,
		NewSingleBurstAmountMaxBurstAmount,
		NewMinBurstAmount,
		bNewCreateShellCasingOnEveryRandomBurst);
}

void UWeaponStateDirectHit::FireWeaponSystem()
{
}

void UWeaponStateDirectHit::FireDirectHit(AActor* HitActor)
{
}

UWeaponStateTrace::UWeaponStateTrace()
{
}

void UWeaponStateTrace::InitTraceWeapon(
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
	const float NewBurstCooldown,
	const int32 NewSingleBurstAmountMaxBurstAmount,
	const int32 NewMinBurstAmount,
	const bool bNewCreateShellCasingOnEveryRandomBurst,
	const int32 TraceProjectileType)
{
	WeaponHitType = EWeaponSystemType::Trace;
	M_TraceProjectileType = TraceProjectileType;
	InitWeaponState(
		NewOwningPlayer,
		NewWeaponIndex,
		NewWeaponName,
		NewWeaponBurstMode,
		NewWeaponOwner,
		NewMeshComponent,
		NewFireSocketName,
		NewWorld,
		NewWeaponVFX,
		NewWeaponShellCase,
		NewBurstCooldown,
		NewSingleBurstAmountMaxBurstAmount,
		NewMinBurstAmount,
		bNewCreateShellCasingOnEveryRandomBurst);
}

void UWeaponStateTrace::SetupProjectileManager(ASmallArmsProjectileManager* ProjectileManager)
{
	if (not IsValid(ProjectileManager))
	{
		ReportErrorForWeapon("weapon is provided with an invalid projectile manager. ");
		return;
	}
	M_ProjectileManager = ProjectileManager;
}

void UWeaponStateTrace::FireWeaponSystem()
{
	if (not bM_ReplayingRound && FRTSNetRole::BlockClientFire(World))
	{
		return;
	}
	if (WeaponOwner.GetObject())
	{
		FireTrace(bM_NetClient ? (ExplicitAimPoint - GetLaunchAndForwardVector().Key).GetSafeNormal()
		                     : WeaponOwner->GetFireDirection(WeaponIndex));
	}
}

#include "RTS_Survival/Weapons/WeaponData/WeaponData_FireTrace.inl"
bool UWeaponStateTrace::ContinueTracePastShield(
	const FHitResult& ShieldHit,
	const float ProjectileLaunchTime,
	const FVector& LaunchLocation,
	const FVector& TraceEnd,
	TArray<TWeakObjectPtr<UPrimitiveComponent>> IgnoredShieldComponents)
{
	UWorld* TraceWorld = World;
	if (TraceWorld == nullptr)
	{
		return false;
	}

	UPrimitiveComponent* ShieldMesh = ShieldHit.GetComponent();
	if (IsValid(ShieldMesh))
	{
		IgnoredShieldComponents.AddUnique(ShieldMesh);
	}

	const FVector TraceDirection = (TraceEnd - ShieldHit.ImpactPoint).GetSafeNormal();
	constexpr float ShieldContinuationOffset = 1.0f;
	const FVector ContinuationStart = ShieldHit.ImpactPoint + TraceDirection * ShieldContinuationOffset;
	if (TraceDirection.IsNearlyZero() || ContinuationStart.Equals(TraceEnd))
	{
		return false;
	}

	FCollisionQueryParams TraceParams(FName(TEXT("ContinueTracePastShield")), true, nullptr);
	TraceParams.bTraceComplex = false;
	TraceParams.bReturnPhysicalMaterial = true;
	AppendIgnoredActorsToQuery(TraceParams);
	for (const TWeakObjectPtr<UPrimitiveComponent>& IgnoredShieldComponent : IgnoredShieldComponents)
	{
		UPrimitiveComponent* IgnoredComponent = IgnoredShieldComponent.Get();
		if (IsValid(IgnoredComponent))
		{
			TraceParams.AddIgnoredComponent(IgnoredComponent);
		}
	}

	const TWeakObjectPtr<UWeaponStateTrace> WeakThis(this);
	FTraceDelegate TraceDelegate;
	TraceDelegate.BindLambda(
		[WeakThis, ProjectileLaunchTime, LaunchLocation, TraceEnd, IgnoredShieldComponents](
			const FTraceHandle& TraceHandle, FTraceDatum& TraceDatum)
		{
			if (not WeakThis.IsValid())
			{
				return;
			}

			WeakThis->OnAsyncTraceComplete(
				TraceDatum,
				ProjectileLaunchTime,
				LaunchLocation,
				TraceEnd,
				IgnoredShieldComponents);
		});

	TraceWorld->AsyncLineTraceByChannel(
		EAsyncTraceType::Single,
		ContinuationStart,
		TraceEnd,
		TraceChannel,
		TraceParams,
		FCollisionResponseParams::DefaultResponseParam,
		&TraceDelegate);
	return true;
}

EShieldDamageResult UWeaponState::HandleTraceShieldHit(
	const FHitResult& TraceHit,
	const FVector& LaunchLocation) const
{
	AActor* HitActor = TraceHit.GetActor();
	IShieldOwner* ShieldOwner = Cast<IShieldOwner>(HitActor);
	if (ShieldOwner == nullptr)
	{
		return EShieldDamageResult::NotHandled;
	}

	UShieldComponent* ShieldComponent = ShieldOwner->GetShield();
	if (not IsValid(ShieldComponent) || TraceHit.GetComponent() != ShieldComponent->GetShieldMeshComponent())
	{
		return EShieldDamageResult::NotHandled;
	}

	FShieldDamageRequest DamageRequest;
	DamageRequest.BaseDamage = WeaponData.BaseDamage;
	DamageRequest.RangeAdjustedArmorPenetration = CalculateTraceArmorPenAtImpact(
		LaunchLocation,
		TraceHit.ImpactPoint);
	DamageRequest.ShellType = WeaponData.ShellType;
	DamageRequest.DamageSource = EShieldDamageSource::Hitscan;
	DamageRequest.ImpactLocation = TraceHit.ImpactPoint;
	return ShieldComponent->ApplyShieldDamage(DamageRequest);
}

float UWeaponState::CalculateTraceArmorPenAtImpact(
	const FVector& LaunchLocation,
	const FVector& ImpactLocation) const
{
	if (WeaponData.Range <= KINDA_SMALL_NUMBER)
	{
		return WeaponData.ArmorPen;
	}

	const float DistanceTravelled = FVector::Dist(LaunchLocation, ImpactLocation);
	const float InterpolationFactor = FMath::Clamp(DistanceTravelled / WeaponData.Range, 0.0f, 1.0f);
	return FMath::Lerp(WeaponData.ArmorPen, WeaponData.ArmorPenMaxRange, InterpolationFactor);
}

bool UWeaponState::DidTracePen(const FHitResult& TraceHit, AActor*& OutHitActor) const
{
	TRACE_CPUPROFILER_EVENT_SCOPE(TRACEWEAPON::SearchArmorCalc);
	UArmorCalculation* ArmorCalculationComp = FRTSWeaponHelpers::GetArmorAndActorOrParentFromHit(
		TraceHit, OutHitActor);
	if (IsValid(ArmorCalculationComp))
	{
		return DidTracePenArmorCalcComponent(ArmorCalculationComp, TraceHit);
	}
	return true;
}

bool UWeaponState::DidTracePenArmorCalcComponent(UArmorCalculation* ArmorCalculation,
                                                      const FHitResult& HitResult) const
{
	float RawArmorValue = 0.0f;

	EArmorPlate PlateHit = EArmorPlate::Plate_Front;
	const bool bFlakvierling = M_WeaponName == EWeaponName::Flakvierling38_20MM
		|| M_WeaponName == EWeaponName::Flakvierling38_20MM_Emplaced;
	float AdjustedArmorPen = bFlakvierling
		? CalculateTraceArmorPenAtImpact(HitResult.TraceStart, HitResult.ImpactPoint)
		: WeaponData.ArmorPen;
	const FVector ImpactDirection = HitResult.TraceEnd - HitResult.TraceStart;
	const float EffectiveArmor = ArmorCalculation->GetEffectiveArmorOnHit(
		HitResult.Component, HitResult.Location, ImpactDirection, HitResult.ImpactNormal, RawArmorValue,
		AdjustedArmorPen, PlateHit);
	return EffectiveArmor < AdjustedArmorPen;
}

void UWeaponStateTrace::OnActorPenArmor(const FHitResult& HitResult, AActor* HitActor)
{
	QUICK_SCOPE_CYCLE_COUNTER(STAT_TraceWeapon_DamageHitActor);
	if (bM_NetClient)
	{
		// The host decides about damage. The guest only draws the hit.
		return;
	}
	if (FluxDamageHitActor_DidActorDie(HitActor, WeaponData.BaseDamage))
	{
		OnActorKilled(HitActor);
	}
}

void UWeaponStateTrace::OnAsyncTraceHitValidActor(const FHitResult& TraceHit, FVector& OutEndLocation,
                                                  const FRotator& ImpactRotation, const ERTSSurfaceType SurfaceTypeHit)
{
	AActor* HitActor;
	if (DidTracePen(TraceHit, HitActor))
	{
		if constexpr (DeveloperSettings::Debugging::GArmorCalculation_Compile_DebugSymbols)
		{
			if (World)
			{
				DrawDebugString(World, TraceHit.ImpactPoint, "tracePen", nullptr, FColor::Red, 2.f);
			}
		}
		OnActorPenArmor(TraceHit, HitActor);
		OutEndLocation = TraceHit.ImpactPoint;
		CreateTraceImpact(TraceHit.ImpactPoint, SurfaceTypeHit, TraceHit.ImpactNormal, ImpactRotation);
		UPurpleDeathGrowthSubsystem::NoteExplosion(World, TraceHit.ImpactPoint, WeaponData.WeaponCalibre);
		// Trace weapons above 15 mm (autocannons) leave a crater too, but only on a landscape.
		ULandscapeImpactDecalSubsystem::RequestImpactDecal(World, WeaponData.WeaponCalibre, TraceHit.ImpactPoint,
		                                                   TraceHit.ImpactNormal, TraceHit.GetActor());
		return;
	}
	// Trace bounce.
	OutEndLocation = TraceHit.ImpactPoint;
	CreateTraceBounce(TraceHit.ImpactPoint, TraceHit.ImpactNormal, ImpactRotation);
}

void UWeaponStateTrace::OnAsyncTraceNoHit(const FVector& TraceEnd)
{
	// If no hits, still create impact at the TraceEnd location
	CreateTraceImpact(TraceEnd, ERTSSurfaceType::Air, FVector::UpVector, FRotator::ZeroRotator);
}

UTraceImpactVfxBatcher* UWeaponStateTrace::GetReadyTraceImpactVfxBatcher() const
{
	const ASmallArmsProjectileManager* ProjectileManager = M_ProjectileManager.Get();
	if (ProjectileManager == nullptr)
	{
		return nullptr;
	}
	UTraceImpactVfxBatcher* ImpactVfxBatcher = ProjectileManager->GetTraceImpactVfxBatcher();
	if (ImpactVfxBatcher == nullptr || not ImpactVfxBatcher->GetIsReadyToDraw())
	{
		return nullptr;
	}
	return ImpactVfxBatcher;
}

void UWeaponStateTrace::CreateTraceImpact(
	const FVector& HitLocation,
	const ERTSSurfaceType HitSurface,
	const FVector& ImpactNormal,
	const FRotator& ImpactRotation)
{
#if RTS_WITH_MAP_TESTS
	const FTraceImpactVfxScopedDispatchTimer DispatchTimer(true);
	FTraceImpactVfxPerfCounters::RecordWeaponOwner(WeaponOwner.GetObject());
#endif
	const FRTSSurfaceImpactData* SurfaceData = M_WeaponVfx.SurfaceImpactEffects.Find(HitSurface);
#if RTS_WITH_MAP_TESTS
	FTraceImpactVfxPerfCounters::RecordConfiguredSystem(
		*FRTS_PhysicsHelper::GetSurfaceTypeString(HitSurface),
		SurfaceData != nullptr ? SurfaceData->ImpactEffect : nullptr,
		M_WeaponVfx.ImpactScale);
#endif
	UTraceImpactVfxBatcher* ImpactVfxBatcher = GetReadyTraceImpactVfxBatcher();
	if (ImpactVfxBatcher == nullptr)
	{
		CreateWeaponImpact(HitLocation, HitSurface, ImpactRotation);
		return;
	}
	ImpactVfxBatcher->AddImpact(
		UTraceImpactVfxBatcher::GetImpactTypeForSurface(HitSurface),
		HitLocation,
		ImpactNormal,
		static_cast<float>(M_WeaponVfx.ImpactScale.GetMax()));
	PlayPooledImpactSound(HitLocation, SurfaceData != nullptr ? SurfaceData->ImpactSound : nullptr);
}

void UWeaponStateTrace::CreateTraceBounce(
	const FVector& HitLocation,
	const FVector& ImpactNormal,
	const FRotator& ImpactRotation)
{
#if RTS_WITH_MAP_TESTS
	const FTraceImpactVfxScopedDispatchTimer DispatchTimer(true);
	FTraceImpactVfxPerfCounters::RecordWeaponOwner(WeaponOwner.GetObject());
	FTraceImpactVfxPerfCounters::RecordConfiguredSystem(
		TEXT("Bounce"), M_WeaponVfx.BounceEffect, M_WeaponVfx.BounceScale);
#endif
	UTraceImpactVfxBatcher* ImpactVfxBatcher = GetReadyTraceImpactVfxBatcher();
	if (ImpactVfxBatcher == nullptr)
	{
		CreateWeaponNonPenVfx(HitLocation, ImpactRotation, true);
		return;
	}
	ImpactVfxBatcher->AddImpact(
		ETraceImpactVfxType::Bounce,
		HitLocation,
		ImpactNormal,
		static_cast<float>(M_WeaponVfx.BounceScale.GetMax()));
	PlayPooledBounceSound(HitLocation, M_WeaponVfx.BounceSound);
}

void UWeaponStateTrace::OnAsyncTraceComplete(
	FTraceDatum& TraceDatum,
	const float ProjectileLaunchTime,
	const FVector& LaunchLocation,
	const FVector& TraceEnd,
	TArray<TWeakObjectPtr<UPrimitiveComponent>> IgnoredShieldComponents)
{
	QUICK_SCOPE_CYCLE_COUNTER(STAT_TraceWeapon_OnAsyncTraceComplete);
	// Use Trace end on no-hit.
	FVector EndLocation = TraceEnd;
	// Get the weapon state
	if (TraceDatum.OutHits.Num() > 0)
	{
		const FHitResult TraceHit = TraceDatum.OutHits[0];
		const ERTSSurfaceType SurfaceTypeHit = FRTS_PhysicsHelper::GetRTSSurfaceType(TraceHit.PhysMaterial);
		// Create a rotation that aligns the Z-axis with the ImpactNormal
		const FRotator ImpactRotation = FRotationMatrix::MakeFromZ(TraceHit.ImpactNormal).Rotator();
		if constexpr (DeveloperSettings::Debugging::GPhysicalMaterialSurfaces_Compile_DebugSymbols)
		{
			FRTS_PhysicsHelper::DrawTextSurfaceType(SurfaceTypeHit, TraceHit.ImpactPoint, World,
			                                        2.f);
		}
		if (IsValid(TraceHit.GetActor()))
		{
			// Shields lose their strength on the host.
			const EShieldDamageResult ShieldDamageResult = bM_NetClient ? EShieldDamageResult::NotHandled
				: HandleTraceShieldHit(TraceHit, LaunchLocation);
			if (ShieldDamageResult == EShieldDamageResult::PassThrough)
			{
				if (ContinueTracePastShield(
					TraceHit,
					ProjectileLaunchTime,
					LaunchLocation,
					TraceEnd,
					MoveTemp(IgnoredShieldComponents)))
				{
					return;
				}
			}
			else if (ShieldDamageResult == EShieldDamageResult::Absorbed)
			{
				EndLocation = TraceHit.ImpactPoint;
				CreateTraceImpact(
					TraceHit.ImpactPoint, ERTSSurfaceType::Air, TraceHit.ImpactNormal, ImpactRotation);
			}
			else
			{
				OnAsyncTraceHitValidActor(TraceHit, EndLocation, ImpactRotation, SurfaceTypeHit);
			}
		}
		else
		{
			CreateTraceImpact(TraceHit.ImpactPoint, SurfaceTypeHit, TraceHit.ImpactNormal, ImpactRotation);
			EndLocation = TraceHit.ImpactPoint;
		}
	}
	else
	{
		// If no hits, still create impact at the TraceEnd location
		OnAsyncTraceNoHit(TraceEnd);
	}
	ASmallArmsProjectileManager* const FlashManager = GetTraceProjectileManager();
	if (TraceDatum.OutHits.Num() > 0 && FlashManager != nullptr
		&& ASmallArmsProjectileManager::GetHasStreamImpactFlash(WeaponData.WeaponName) && not GetIsWeaponHiddenInGame())
	{
		FlashManager->DrawStreamImpactFlash(LaunchLocation, EndLocation);
	}
#if RTS_WITH_MAP_TESTS
	if (bIsAircraftWeapon && GetFiresTracerOnTraceComplete())
	{
		// Regular aircraft MG: the impact shows the moment the trace resolves, the tracer still has to fly there.
		const AActor* AircraftActor = IsValid(MeshComponent) ? MeshComponent->GetOwner() : nullptr;
		FAircraftStrafeShotRecorder::RecordImpact(
			this, TraceDatum.OutHits.Num() > 0, LaunchLocation, EndLocation,
			WeaponOwner.GetObject() ? WeaponOwner->GetTargetLocation(WeaponIndex) : EndLocation,
			IsValid(AircraftActor) ? AircraftActor->GetActorForwardVector() : FVector::ForwardVector,
			ProjectileLaunchTime, World->GetTimeSeconds());
	}
#endif
	if (GetFiresTracerOnTraceComplete())
	{
		FireTracerProjectile(LaunchLocation, EndLocation, ProjectileLaunchTime);
	}
}

void UWeaponStateTrace::FireTracerProjectile(
	const FVector& LaunchLocation,
	const FVector& EndLocation,
	const float ProjectileLaunchTime) const
{
	if (not M_ProjectileManager.IsValid())
	{
		return;
	}
	QUICK_SCOPE_CYCLE_COUNTER(STAT_TraceWeapon_FireTracerProjectile);
	M_ProjectileManager->FireProjectile(
		LaunchLocation,
		EndLocation,
		M_TraceProjectileType,
		ProjectileLaunchTime);
}

void UWeaponStateProjectile::InitProjectileWeapon(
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
	const float NewBurstCooldown,
	const int32 NewSingleBurstAmountMaxBurstAmount,
	const int32 NewMinBurstAmount,
	const bool bNewCreateShellCasingOnEveryRandomBurst)
{
	M_ProjectileNiagaraSystem = ProjectileNiagaraSystem;
	WeaponHitType = EWeaponSystemType::Projectile;
	InitWeaponState(
		NewOwningPlayer,
		NewWeaponIndex,
		NewWeaponName,
		NewWeaponBurstMode,
		NewWeaponOwner,
		NewMeshComponent,
		NewFireSocketName,
		NewWorld,
		NewWeaponVFX,
		NewWeaponShellCase,
		NewBurstCooldown,
		NewSingleBurstAmountMaxBurstAmount,
		NewMinBurstAmount,
		bNewCreateShellCasingOnEveryRandomBurst);
}

void UWeaponStateProjectile::OnProjectileKilledActor(AActor* KilledActor) const
{
	if (WeaponOwner)
	{
		OnActorKilled(KilledActor);
	}
}

void UWeaponStateProjectile::OnProjectileHit(const bool bBounced) const
{
	if (not WeaponOwner)
	{
		return;
	}
	WeaponOwner->OnProjectileHit(bBounced);
}

void UWeaponStateProjectile::SetupProjectileManager(ASmallArmsProjectileManager* ProjectileManager)
{
	M_ProjectileManager = ProjectileManager;
	if (M_ProjectileManager.IsValid() && M_ProjectileManager->GetWorld())
	{
		URTSCameraShakeSubsystem* CameraShakeSubsystem = M_ProjectileManager->GetWorld()->GetSubsystem<
			URTSCameraShakeSubsystem>();
		M_CameraShakeSubsystem = CameraShakeSubsystem;
		if (not IsValid(CameraShakeSubsystem))
		{
			RTSFunctionLibrary::ReportError(
				"Projectile weapon failed to get camera shake subsystem from world. " + GetName());
		}
	}

	M_OwningActorOptimizationComponent = nullptr;
	if (not IsValid(MeshComponent))
	{
		return;
	}

	AActor* OwningActor = MeshComponent->GetOwner();
	if (not IsValid(OwningActor))
	{
		return;
	}

	M_OwningActorOptimizationComponent = Cast<URTSOptimizer>(
		OwningActor->GetComponentByClass(URTSOptimizer::StaticClass()));
}

void UWeaponStateProjectile::CopyStateFrom(const UWeaponStateProjectile* Other)
{
}

void UWeaponStateProjectile::FireWeaponSystem()
{
	if (FRTSNetRole::BlockClientFire(World))
	{
		return;
	}
	if (not WeaponOwner)
	{
		return;
	}

	PlayFireShake();
	FireProjectile(WeaponOwner->GetFireDirection(WeaponIndex));
}

void UWeaponStateProjectile::PlayFireShake()
{
	if (IsWeaponLargeEnoughForCameraShake() && GetIsValidCameraShakeSubsystem())
	{
		FRTSCameraShakeRequest ShakeRequest;
		ShakeRequest.M_EventType = ERTSCameraShakeEventType::WeaponFire;
		ShakeRequest.M_CalibreMm = FMath::RoundToInt(WeaponData.WeaponCalibre);
		ShakeRequest.M_WorldLocation = GetLaunchAndForwardVector().Key;
		const bool bValidOptimizationComp = GetIsValidOwningActorOptimizationComponent();
		ShakeRequest.bM_HasOptimizationDistanceHint = bValidOptimizationComp;
		if (bValidOptimizationComp)
		{
			ShakeRequest.M_OptimizationDistanceHint = M_OwningActorOptimizationComponent->
				GetCurrentOptimizationDistance();
		}
		M_CameraShakeSubsystem->RequestWeaponFireShake(ShakeRequest);
	}

}

bool UWeaponStateProjectile::GetIsValidProjectileManager() const
{
	if (M_ProjectileManager.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportError(
		"PROJECTILE Weapon is provided with an invalid projectile manager. " + GetName());
	return false;
}

bool UWeaponStateProjectile::GetIsValidCameraShakeSubsystem() const
{
	if (M_CameraShakeSubsystem.IsValid())
	{
		return true;
	}
	// No error as not all weapon states will be setup to use this.
	return false;
}

bool UWeaponStateProjectile::GetIsValidOwningActorOptimizationComponent() const
{
	if (M_OwningActorOptimizationComponent.IsValid())
	{
		return true;
	}

	// No error; not all turrets are part of units that use this optimization component.
	return false;
}


ASmallArmsProjectileManager* UWeaponStateProjectile::GetProjectileManager() const
{
	if (not GetIsValidProjectileManager())
	{
		return nullptr;
	}
	return M_ProjectileManager.Get();
}

EProjectileNiagaraSystem UWeaponStateProjectile::GetProjectileNiagaraSystem() const
{
	return M_ProjectileNiagaraSystem;
}

bool UWeaponStateProjectile::GetCanArmorOverPenetrate() const
{
	return false;
}

float UWeaponStateProjectile::GetPostPenArmorPenCarryOver() const
{
	return 0.0f;
}

float UWeaponStateProjectile::GetFloorArmorPenPercentageNeededAllowOverpen() const
{
	return 0.0f;
}

void UWeaponStateProjectile::FireProjectile(const FVector& TargetDirection)
{
	if (FRTSNetRole::BlockClientFire(World))
	{
		return;
	}
	TRACE_CPUPROFILER_EVENT_SCOPE(PrjWp_FireProjectile);
	ASmallArmsProjectileManager* ProjectileManager = GetProjectileManager();
	if (not ProjectileManager)
	{
		return;
	}

	const TPair<FVector, FVector> LaunchAndForward = GetLaunchAndForwardVector();
	const FVector LaunchLocation = LaunchAndForward.Key;

	// Create a rotation from the target direction.
	FRotator LaunchRotation = TargetDirection.Rotation();

	// Apply accuracy deviation to the launch rotation.
	LaunchRotation = FRTSWeaponHelpers::ApplyAccuracyDeviationForProjectile(LaunchRotation, WeaponData.Accuracy);

	AProjectile* SpawnedProjectile = ProjectileManager->GetDormantTankProjectile();

	if (not IsValid(SpawnedProjectile))
	{
		ReportErrorForWeapon("PROJECTILE weapon failed to get dormant projectile from pool manager.");
		return;
	}

	// Apply shell type-specific data if necessary.
	const bool bIsAPShell = WeaponData.ShellType == EWeaponShellType::Shell_AP || WeaponData.ShellType ==
		EWeaponShellType::Shell_APHE || WeaponData.ShellType == EWeaponShellType::Shell_Railgun;
	const bool bIsFireShell = WeaponData.ShellType == EWeaponShellType::Shell_Fire;
	if (not bIsAPShell && not bIsFireShell)
	{
		const FWeaponData ShellAdjustedData = GLOBAL_GetWeaponDataForShellType(WeaponData);
		FireProjectileWithShellAdjustedStats(ShellAdjustedData, SpawnedProjectile, LaunchLocation, LaunchRotation);
	}
	else
	{
		FireProjectileWithShellAdjustedStats(WeaponData, SpawnedProjectile, LaunchLocation, LaunchRotation);
	}
	if (FRTSNetRole::GetIsNetworkedMatch(World))
	{
		SpawnedProjectile->NetNoteLaunch(ERTSNetShellKind::Straight);
	}
}

void UWeaponStateProjectile::FireProjectileWithShellAdjustedStats(const FWeaponData& ShellAdjustedData,
                                                                  AProjectile* Projectile,
                                                                  const FVector& LaunchLocation,
                                                                  const FRotator& LaunchRotation)
{
	if (FRTSNetRole::BlockClientFire(World))
	{
		return;
	}
	constexpr float PenFluxFactorHigh = 1 + DeveloperSettings::GameBalance::Weapons::ArmorPenFluxPercentage / 100;
	constexpr float PenFluxFactorLow = 1 - DeveloperSettings::GameBalance::Weapons::ArmorPenFluxPercentage / 100;
#if RTS_WITH_MAP_TESTS
	if (FRTSNetRole::GetIsConnectedClient(World))
	{
#if RTS_WITH_MAP_TESTS
		FRTSNetSmokeFight::Counter(TEXT("gameplay_rolls"), 1);
#endif
	}
#endif
	const float PenAdjustedWithGameFlux = FMath::RandRange(ShellAdjustedData.ArmorPen * PenFluxFactorLow,
	                                                       ShellAdjustedData.ArmorPen * PenFluxFactorHigh);
	const float PenMaxRangeAdjustedWithGameFlux = FMath::RandRange(
		ShellAdjustedData.ArmorPenMaxRange * PenFluxFactorLow,
		ShellAdjustedData.ArmorPenMaxRange * PenFluxFactorHigh);

	FProjectileVfxSettings ProjectileVfxSettings;
	ProjectileVfxSettings.ShellType = ShellAdjustedData.ShellType;
	ProjectileVfxSettings.WeaponCaliber = ShellAdjustedData.WeaponCalibre;
	ProjectileVfxSettings.ProjectileNiagaraSystem = M_ProjectileNiagaraSystem;
	const bool bCanArmorOverPenetrate = GetCanArmorOverPenetrate();
	const float PostPenArmorPenCarryOver = GetPostPenArmorPenCarryOver();
	const float FloorArmorPenPercentageNeededAllowOverpen = GetFloorArmorPenPercentageNeededAllowOverpen();

	Projectile->SetupProjectileForNewLaunch(this, WeaponData.DamageType, ShellAdjustedData.Range,
	                                        ShellAdjustedData.BaseDamage,
	                                        PenAdjustedWithGameFlux,
	                                        PenMaxRangeAdjustedWithGameFlux,
	                                        ShellAdjustedData.ShrapnelParticles, ShellAdjustedData.ShrapnelRange,
	                                        ShellAdjustedData.ShrapnelDamage,
	                                        ShellAdjustedData.ShrapnelPen, OwningPlayer,
	                                        M_WeaponVfx.SurfaceImpactEffects, M_WeaponVfx.BounceEffect,
	                                        M_WeaponVfx.BounceSound,
	                                        M_WeaponVfx.ImpactScale,
	                                        M_WeaponVfx.BounceScale,
	                                        ShellAdjustedData.ProjectileMovementSpeed,
	                                        LaunchLocation, LaunchRotation,
	                                        M_WeaponVfx.ImpactAttenuation,
	                                        M_WeaponVfx.ImpactConcurrency, ProjectileVfxSettings, WeaponData.ShellType,
	                                        BuildValidIgnoredActorArray(),
	                                        ShellAdjustedData.WeaponCalibre,
	                                        bCanArmorOverPenetrate,
	                                        PostPenArmorPenCarryOver,
	                                        FloorArmorPenPercentageNeededAllowOverpen);
}

void UWeaponStateRailwayCannon::InitRailwayCannonWeapon(
	const int32 NewWeaponIndex,
	UWorld* NewWorld,
	const FInitWeaponStateRailwayCannon& RailwayCannonParameters)
{
	M_RailwayCannonSettings = RailwayCannonParameters.RailwayCannonSettings;
	InitProjectileWeapon(
		RailwayCannonParameters.OwningPlayer,
		NewWeaponIndex,
		RailwayCannonParameters.GetWeaponNameEnum(),
		RailwayCannonParameters.WeaponBurstMode,
		RailwayCannonParameters.WeaponOwner,
		RailwayCannonParameters.MeshComponent,
		RailwayCannonParameters.FireSocketName,
		NewWorld,
		RailwayCannonParameters.ProjectileSystem,
		RailwayCannonParameters.WeaponVFX,
		RailwayCannonParameters.WeaponShellCase,
		RailwayCannonParameters.BurstCooldown,
		RailwayCannonParameters.SingleBurstAmountMaxBurstAmount,
		RailwayCannonParameters.MinBurstAmount,
		RailwayCannonParameters.CreateShellCasingOnEveryRandomBurst);
}

void UWeaponStateRailwayCannon::FireWeaponSystem()
{
	if (FRTSNetRole::BlockClientFire(World))
	{
		return;
	}
	if (not WeaponOwner)
	{
		return;
	}

	FireRailwayCannonProjectile(ExplicitAimPoint);
}

void UWeaponStateRailwayCannon::FireRailwayCannonProjectile(const FVector& RawTargetLocation)
{
	if (FRTSNetRole::BlockClientFire(World))
	{
		return;
	}
	ASmallArmsProjectileManager* ProjectileManager = GetProjectileManager();
	if (not ProjectileManager)
	{
		return;
	}

	const TPair<FVector, FVector> LaunchAndForward = GetLaunchAndForwardVector();
	const FVector LaunchLocation = LaunchAndForward.Key;
	const FVector LaunchDirection = LaunchAndForward.Value.GetSafeNormal();
	if (LaunchDirection.IsNearlyZero())
	{
		ReportErrorForWeapon("RAILWAY CANNON weapon has an invalid fire socket direction.");
		return;
	}
	if (LaunchDirection.Z <= KINDA_SMALL_NUMBER)
	{
		ReportErrorForWeapon("RAILWAY CANNON fire socket must point upward for its launch stage.");
		return;
	}

	const FVector TargetLocation = FRTSWeaponHelpers::ApplyAccuracyDeviationForArchWeapon(
		RawTargetLocation,
		WeaponData.Accuracy);
	AProjectile* Projectile = ProjectileManager->GetDormantTankProjectile();
	if (not IsValid(Projectile))
	{
		ReportErrorForWeapon("RAILWAY CANNON weapon failed to get dormant projectile from pool manager.");
		return;
	}

	const bool bUsesUnadjustedShellData = WeaponData.ShellType == EWeaponShellType::Shell_AP
		|| WeaponData.ShellType == EWeaponShellType::Shell_APHE
		|| WeaponData.ShellType == EWeaponShellType::Shell_Railgun
		|| WeaponData.ShellType == EWeaponShellType::Shell_Fire;
	const FWeaponData ShellAdjustedData = bUsesUnadjustedShellData
		? WeaponData
		: GLOBAL_GetWeaponDataForShellType(WeaponData);

	FireProjectileWithShellAdjustedStats(
		ShellAdjustedData,
		Projectile,
		LaunchLocation,
		LaunchDirection.Rotation());
	Projectile->SetupRailwayCannonLaunch(
		LaunchLocation,
		LaunchDirection,
		TargetLocation,
		ShellAdjustedData.ProjectileMovementSpeed,
		M_RailwayCannonSettings);
	if (FRTSNetRole::GetIsNetworkedMatch(World))
	{
		Projectile->NetNoteLaunch(ERTSNetShellKind::Railway);
	}
}

void URailgunWeaponState::InitRailgunWeapon(
	const int32 NewWeaponIndex,
	UWorld* NewWorld,
	const FInitWeaponStateRailgun& RailgunParameters)
{
	const FInitWeaponStateProjectile& ProjectileParameters = RailgunParameters.ProjectileWeaponParameters;
	InitProjectileWeapon(
		ProjectileParameters.OwningPlayer,
		NewWeaponIndex,
		ProjectileParameters.GetWeaponNameEnum(),
		ProjectileParameters.WeaponBurstMode,
		ProjectileParameters.WeaponOwner,
		ProjectileParameters.MeshComponent,
		ProjectileParameters.FireSocketName,
		NewWorld,
		ProjectileParameters.ProjectileSystem,
		ProjectileParameters.WeaponVFX,
		ProjectileParameters.WeaponShellCase,
		ProjectileParameters.BurstCooldown,
		ProjectileParameters.SingleBurstAmountMaxBurstAmount,
		ProjectileParameters.MinBurstAmount,
		ProjectileParameters.CreateShellCasingOnEveryRandomBurst);

	M_ReloadSound = RailgunParameters.ReloadSound;
	M_ReloadSoundAttenuation = RailgunParameters.ReloadSoundAttenuation;
	M_ReloadSoundConcurrency = RailgunParameters.ReloadSoundConcurrency;
	M_PostPenArmorPenCarryOver = RailgunParameters.PostPenArmorPenCarryOver;
	M_FloorArmorPenPercentageNeededAllowOverpen = RailgunParameters.FloorArmorPenPercentageNeededAllowOverpen;
	WeaponData.ProjectileMovementSpeed *= RailgunParameters.ProjectileSpeedMultiplier;

	M_ChargeUpTime = FMath::Max(0.f, RailgunParameters.ChargeUpTime);
	M_ChargeUpSound = RailgunParameters.ChargeUpSound;
	if (M_ChargeUpTime > 0.f && GetMyFireMode() != EWeaponFireMode::Single)
	{
		ReportErrorForWeapon("Railgun charge-up only supports single fire mode; the charge-up is ignored.");
		M_ChargeUpTime = 0.f;
	}
	// The next shot can only start charging once the previous one has been fired.
	WeaponData.BaseCooldown += M_ChargeUpTime;
}

bool URailgunWeaponState::GetUsesChargeUp() const
{
	return M_ChargeUpTime > 0.f;
}

void URailgunWeaponState::CreateLaunchVfx(const FVector& LaunchLocation, const FVector& ForwardVector,
                                          const bool bCreateShellCase)
{
	if (bM_NetClient || not GetUsesChargeUp())
	{
		Super::CreateLaunchVfx(LaunchLocation, ForwardVector, bCreateShellCase);
		return;
	}
	if (bM_IsChargingUp)
	{
		return;
	}
	StartChargeUp();
}

void URailgunWeaponState::FireWeaponSystem()
{
	if (FRTSNetRole::BlockClientFire(World))
	{
		return;
	}
	if (GetUsesChargeUp())
	{
		// Fired by OnChargeUpComplete once the coils are charged.
		return;
	}
	Super::FireWeaponSystem();
}

bool URailgunWeaponState::GetShouldPlayWeaponAnimationBeforeFire() const
{
	if (GetUsesChargeUp())
	{
		// The fire animation plays when the charged shot leaves the barrel.
		return false;
	}
	return Super::GetShouldPlayWeaponAnimationBeforeFire();
}

void URailgunWeaponState::StartChargeUp()
{
	if (not World)
	{
		ReportErrorForWeapon("Railgun has no valid world to schedule its charge-up.");
		return;
	}
	bM_IsChargingUp = true;
	ShowChargeUp();
	if (FRTSNetRole::GetIsNetworkedMatch(World))
	{
		constexpr float MillisecondsPerSecond = 1000.f;
		FRTSWeaponCues::Note(*this, ERTSNetCue::WeaponCharge, FMath::CeilToInt(M_ChargeUpTime * MillisecondsPerSecond));
	}

	TWeakObjectPtr<URailgunWeaponState> WeakThis(this);
	const FTimerDelegate Del = FTimerDelegate::CreateLambda([WeakThis]()
	{
		if (not WeakThis.IsValid())
		{
			return;
		}
		WeakThis->OnChargeUpComplete();
	});
	World->GetTimerManager().SetTimer(M_ChargeUpTimerHandle, Del, M_ChargeUpTime, false);
}

void URailgunWeaponState::ShowChargeUp()
{
	if (IsValid(WeaponOwner.GetObject()))
	{
		WeaponOwner->OnWeaponChargeUpStarted(WeaponIndex, M_ChargeUpTime);
	}
	if (M_ChargeUpSound && IsValid(MeshComponent))
	{
		UGameplayStatics::PlaySoundAtLocation(
			World,
			M_ChargeUpSound,
			MeshComponent->GetComponentLocation(),
			MeshComponent->GetComponentRotation(),
			1.0f,
			1.0f,
			0.0f,
			M_ReloadSoundAttenuation,
			M_ReloadSoundConcurrency);
	}
}

void URailgunWeaponState::NetCopy_Charge(const bool bStarted)
{
	if (bStarted)
	{
		ShowChargeUp();
		return;
	}
	if (IsValid(WeaponOwner.GetObject()))
	{
		WeaponOwner->OnWeaponChargeUpCancelled(WeaponIndex);
	}
}

void URailgunWeaponState::OnChargeUpComplete()
{
	if (FRTSNetRole::BlockClientFire(World))
	{
		return;
	}
	bM_IsChargingUp = false;
	if (not World || not IsValid(MeshComponent))
	{
		return;
	}
	if (IsValid(WeaponOwner.GetObject()))
	{
		WeaponOwner->PlayWeaponAnimation(WeaponIndex, GetMyFireMode(), WeaponData.WeaponCalibre);
	}
	const TPair<FVector, FVector> LaunchAndForward = GetLaunchAndForwardVector();
	Super::CreateLaunchVfx(LaunchAndForward.Key, LaunchAndForward.Value, true);
	Super::FireWeaponSystem();
}

void URailgunWeaponState::CancelChargeUp()
{
	if (World)
	{
		World->GetTimerManager().ClearTimer(M_ChargeUpTimerHandle);
	}
	if (not bM_IsChargingUp)
	{
		return;
	}
	bM_IsChargingUp = false;
	if (FRTSNetRole::GetIsNetworkedMatch(World))
	{
		constexpr int32 Cancelled = 0;
		FRTSWeaponCues::Note(*this, ERTSNetCue::WeaponCharge, Cancelled);
	}
	if (IsValid(WeaponOwner.GetObject()))
	{
		WeaponOwner->OnWeaponChargeUpCancelled(WeaponIndex);
	}
}

void URailgunWeaponState::OnStopFire()
{
	CancelChargeUp();
	Super::OnStopFire();
}

void URailgunWeaponState::BeginDestroy()
{
	if (World)
	{
		World->GetTimerManager().ClearTimer(M_ChargeUpTimerHandle);
	}
	bM_IsChargingUp = false;
	Super::BeginDestroy();
}

bool URailgunWeaponState::GetCanArmorOverPenetrate() const
{
	return true;
}

float URailgunWeaponState::GetPostPenArmorPenCarryOver() const
{
	return M_PostPenArmorPenCarryOver;
}

float URailgunWeaponState::GetFloorArmorPenPercentageNeededAllowOverpen() const
{
	return M_FloorArmorPenPercentageNeededAllowOverpen;
}

void URailgunWeaponState::OnReloadFinished_PostReload()
{
	if (not IsValid(World) || not IsValid(MeshComponent) || not M_ReloadSound)
	{
		return;
	}

	UGameplayStatics::PlaySoundAtLocation(
		World,
		M_ReloadSound,
		MeshComponent->GetComponentLocation(),
		MeshComponent->GetComponentRotation(),
		1.0f,
		1.0f,
		0.0f,
		M_ReloadSoundAttenuation,
		M_ReloadSoundConcurrency);
}

void UWeaponStateArchProjectile::InitArchProjectileWeapon(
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
	const float NewBurstCooldown,
	const int32 NewSingleBurstAmountMaxBurstAmount,
	const int32 NewMinBurstAmount,
	const bool bNewCreateShellCasingOnEveryRandomBurst,
	const FArchProjectileSettings& NewArchSettings)
{
	M_ArchSettings = NewArchSettings;
	InitProjectileWeapon(
		NewOwningPlayer,
		NewWeaponIndex,
		NewWeaponName,
		NewWeaponBurstMode,
		NewWeaponOwner,
		NewMeshComponent,
		NewFireSocketName,
		NewWorld,
		ProjectileNiagaraSystem,
		NewWeaponVFX,
		NewWeaponShellCase,
		NewBurstCooldown,
		NewSingleBurstAmountMaxBurstAmount,
		NewMinBurstAmount,
		bNewCreateShellCasingOnEveryRandomBurst);
}

void UWeaponStateArchProjectile::FireWeaponSystem()
{
	if (FRTSNetRole::BlockClientFire(World))
	{
		return;
	}
	if (M_ArchSettings.LaunchDelaySeconds > 0.f && IsValid(World))
	{
		FireAfterDelay();
		return;
	}
	if (WeaponOwner)
	{
		// Fire the projectile towards the target direction
		FireProjectile(WeaponOwner->GetTargetLocation(WeaponIndex));
	}
}

void UWeaponStateArchProjectile::FireAfterDelay()
{
	if (not WeaponOwner)
	{
		return;
	}
	// The target can be gone when the projectile leaves.
	const FVector TargetLocation = WeaponOwner->GetTargetLocation(WeaponIndex);
	const TWeakObjectPtr<UWeaponStateArchProjectile> WeakThis(this);
	FTimerHandle Handle;
	World->GetTimerManager().SetTimer(Handle, FTimerDelegate::CreateLambda([WeakThis, TargetLocation]()
	{
		if (WeakThis.IsValid() && IsValid(WeakThis->WeaponOwner.GetObject()) && IsValid(WeakThis->MeshComponent))
		{
			WeakThis->FireProjectile(TargetLocation);
		}
	}), M_ArchSettings.LaunchDelaySeconds, false);
}

void UWeaponStateArchProjectile::FireProjectile(const FVector& TargetLocationRaw)
{
	if (FRTSNetRole::BlockClientFire(World))
	{
		return;
	}
	ASmallArmsProjectileManager* ProjectileManager = GetProjectileManager();
	if (not ProjectileManager)
	{
		return;
	}

	const TPair<FVector, FVector> LaunchAndForward = GetLaunchAndForwardVector();
	const FVector LaunchLocation = LaunchAndForward.Key;

	// Apply accuracy deviation to the *location* (unchanged logic).
	FVector TargetLocation = FRTSWeaponHelpers::ApplyAccuracyDeviationForArchWeapon(
		TargetLocationRaw, WeaponData.Accuracy);

	FVector LaunchDirection = (TargetLocation - LaunchLocation).GetSafeNormal();
	if (LaunchDirection.IsNearlyZero())
	{
		LaunchDirection = LaunchAndForward.Value.GetSafeNormal();
	}
	const FRotator LaunchRotation = LaunchDirection.Rotation();

	AProjectile* SpawnedProjectile = ProjectileManager->GetDormantTankProjectile();

	if (not IsValid(SpawnedProjectile))
	{
		ReportErrorForWeapon("ARCH PROJECTILE weapon failed to get dormant projectile from pool manager.");
		return;
	}

	// Apply shell type-specific data if necessary.
	const bool bIsAPShell = (WeaponData.ShellType == EWeaponShellType::Shell_AP) || (WeaponData.ShellType ==
		EWeaponShellType::Shell_APHE) || (WeaponData.ShellType == EWeaponShellType::Shell_Railgun);
	const bool bIsFireShell = (WeaponData.ShellType == EWeaponShellType::Shell_Fire);
	if (not bIsAPShell && not bIsFireShell)
	{
		FWeaponData ShellAdjustedData = GLOBAL_GetWeaponDataForShellType(WeaponData);
		FireProjectileWithShellAdjustedStats(
			ShellAdjustedData,
			SpawnedProjectile,
			LaunchLocation,
			LaunchRotation,
			TargetLocation);
	}
	else
	{
		// no data alteration needed.
		FireProjectileWithShellAdjustedStats(WeaponData, SpawnedProjectile, LaunchLocation, LaunchRotation,
		                                     TargetLocation);
	}
}


void UWeaponStateArchProjectile::FireProjectileWithShellAdjustedStats(const FWeaponData& ShellAdjustedData,
                                                                      AProjectile* Projectile,
                                                                      const FVector& LaunchLocation,
                                                                      const FRotator& LaunchRotation,
                                                                      const FVector& TargetLocation)
{
	if (FRTSNetRole::BlockClientFire(World))
	{
		return;
	}
	constexpr float PenFluxFactorHigh = 1 + DeveloperSettings::GameBalance::Weapons::ArmorPenFluxPercentage / 100;
	constexpr float PenFluxFactorLow = 1 - DeveloperSettings::GameBalance::Weapons::ArmorPenFluxPercentage / 100;
#if RTS_WITH_MAP_TESTS
	if (FRTSNetRole::GetIsConnectedClient(World))
	{
#if RTS_WITH_MAP_TESTS
		FRTSNetSmokeFight::Counter(TEXT("gameplay_rolls"), 1);
#endif
	}
#endif
	const float PenAdjustedWithGameFlux = FMath::RandRange(ShellAdjustedData.ArmorPen * PenFluxFactorLow,
	                                                       ShellAdjustedData.ArmorPen * PenFluxFactorHigh);
	const float PenMaxRangeAdjustedWithGameFlux = FMath::RandRange(
		ShellAdjustedData.ArmorPenMaxRange * PenFluxFactorLow,
		ShellAdjustedData.ArmorPenMaxRange * PenFluxFactorHigh);

	FProjectileVfxSettings ProjectileVfxSettings;
	ProjectileVfxSettings.ShellType = ShellAdjustedData.ShellType;
	ProjectileVfxSettings.WeaponCaliber = ShellAdjustedData.WeaponCalibre;
	ProjectileVfxSettings.ProjectileNiagaraSystem = GetProjectileNiagaraSystem();

	Projectile->SetupProjectileForNewLaunch(this, WeaponData.DamageType, ShellAdjustedData.Range,
	                                        ShellAdjustedData.BaseDamage, PenAdjustedWithGameFlux,
	                                        PenMaxRangeAdjustedWithGameFlux,
	                                        ShellAdjustedData.ShrapnelParticles, ShellAdjustedData.ShrapnelRange,
	                                        ShellAdjustedData.ShrapnelDamage,
	                                        ShellAdjustedData.ShrapnelPen, OwningPlayer,
	                                        M_WeaponVfx.SurfaceImpactEffects, M_WeaponVfx.BounceEffect,
	                                        M_WeaponVfx.BounceSound,
	                                        M_WeaponVfx.ImpactScale,
	                                        M_WeaponVfx.BounceScale,
	                                        ShellAdjustedData.ProjectileMovementSpeed,
	                                        LaunchLocation, LaunchRotation,
	                                        M_WeaponVfx.ImpactAttenuation,
	                                        M_WeaponVfx.ImpactConcurrency, ProjectileVfxSettings, WeaponData.ShellType,
	                                        BuildValidIgnoredActorArray(),
	                                        ShellAdjustedData.WeaponCalibre);

	Projectile->SetupArcedLaunch(LaunchLocation, TargetLocation, ShellAdjustedData.ProjectileMovementSpeed,
	                             ShellAdjustedData.Range, M_ArchSettings, M_WeaponVfx.LaunchAttenuation,
	                             M_WeaponVfx.LaunchConcurrency);
	if (FRTSNetRole::GetIsNetworkedMatch(World))
	{
		Projectile->NetNoteLaunch(ERTSNetShellKind::Arced);
	}
	if (IsValid(M_ArchSettings.ProjectileMesh))
	{
		Projectile->SetupAttachedRocketMesh(M_ArchSettings.ProjectileMesh);
	}
	OnShellLaunched.ExecuteIfBound(*Projectile);
}


void UWeaponStateSplitterArchProjectile::InitSplitterArchProjectileWeapon(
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
	const float NewBurstCooldown,
	const int32 NewSingleBurstAmountMaxBurstAmount,
	const int32 NewMinBurstAmount,
	const bool bNewCreateShellCasingOnEveryRandomBurst,
	const FSplitterArcWeaponSettings& NewSplitterSettings)
{
	M_SplitterSettings = NewSplitterSettings;
	InitProjectileWeapon(
		NewOwningPlayer,
		NewWeaponIndex,
		NewWeaponName,
		NewWeaponBurstMode,
		NewWeaponOwner,
		NewMeshComponent,
		NewFireSocketName,
		NewWorld,
		ProjectileNiagaraSystem,
		NewWeaponVFX,
		NewWeaponShellCase,
		NewBurstCooldown,
		NewSingleBurstAmountMaxBurstAmount,
		NewMinBurstAmount,
		bNewCreateShellCasingOnEveryRandomBurst);

	const int32 SplitProjectileCount = FMath::Max(
		M_SplitterSettings.SplitSettings.SplitProjectileCount,
		1);
	const int32 OverlappingVolleyCapacity = FWeaponImpactPool::RecommendCapacity(
		WeaponData,
		NewWeaponBurstMode,
		NewBurstCooldown);
	const int32 ImpactPoolCapacity = SplitProjectileCount * OverlappingVolleyCapacity;
	M_SplitProjectileImpactPool.Initialize(
		World,
		M_WeaponVfx.ImpactAttenuation,
		M_WeaponVfx.ImpactConcurrency,
		ImpactPoolCapacity,
		WeaponData.WeaponCalibre);
}


void UWeaponStateSplitterArchProjectile::FireWeaponSystem()
{
	if (FRTSNetRole::BlockClientFire(World))
	{
		return;
	}
	if (not WeaponOwner)
	{
		return;
	}

	FireProjectile(WeaponOwner->GetTargetLocation(WeaponIndex));
}

void UWeaponStateSplitterArchProjectile::FireProjectile(const FVector& TargetLocationRaw)
{
	if (FRTSNetRole::BlockClientFire(World))
	{
		return;
	}
	ASmallArmsProjectileManager* ProjectileManager = GetProjectileManager();
	if (not ProjectileManager)
	{
		return;
	}

	const TPair<FVector, FVector> LaunchAndForward = GetLaunchAndForwardVector();
	const FVector LaunchLocation = LaunchAndForward.Key;
	FVector TargetLocation = FRTSWeaponHelpers::ApplyAccuracyDeviationForArchWeapon(
		TargetLocationRaw, WeaponData.Accuracy);

	FVector LaunchDirection = (TargetLocation - LaunchLocation).GetSafeNormal();
	if (LaunchDirection.IsNearlyZero())
	{
		LaunchDirection = LaunchAndForward.Value.GetSafeNormal();
	}
	const FRotator LaunchRotation = LaunchDirection.Rotation();

	AProjectile* SpawnedProjectile = ProjectileManager->GetDormantTankProjectile();
	if (not IsValid(SpawnedProjectile))
	{
		ReportErrorForWeapon("SPLITTER ARC weapon failed to get dormant projectile from pool manager.");
		return;
	}

	const bool bIsAPShell = (WeaponData.ShellType == EWeaponShellType::Shell_AP) ||
		(WeaponData.ShellType == EWeaponShellType::Shell_APHE) ||
		(WeaponData.ShellType == EWeaponShellType::Shell_Railgun);
	const bool bIsFireShell = (WeaponData.ShellType == EWeaponShellType::Shell_Fire);
	const FWeaponData ShellAdjustedData = (not bIsAPShell && not bIsFireShell)
		                                      ? GLOBAL_GetWeaponDataForShellType(WeaponData)
		                                      : WeaponData;

	constexpr float PenFluxFactorHigh = 1 + DeveloperSettings::GameBalance::Weapons::ArmorPenFluxPercentage / 100;
	constexpr float PenFluxFactorLow = 1 - DeveloperSettings::GameBalance::Weapons::ArmorPenFluxPercentage / 100;
#if RTS_WITH_MAP_TESTS
	if (FRTSNetRole::GetIsConnectedClient(World))
	{
#if RTS_WITH_MAP_TESTS
		FRTSNetSmokeFight::Counter(TEXT("gameplay_rolls"), 1);
#endif
	}
#endif
	const float PenAdjustedWithGameFlux = FMath::RandRange(
		ShellAdjustedData.ArmorPen * PenFluxFactorLow,
		ShellAdjustedData.ArmorPen * PenFluxFactorHigh);
	const float PenMaxRangeAdjustedWithGameFlux = FMath::RandRange(
		ShellAdjustedData.ArmorPenMaxRange * PenFluxFactorLow,
		ShellAdjustedData.ArmorPenMaxRange * PenFluxFactorHigh);

	FProjectileVfxSettings ProjectileVfxSettings;
	ProjectileVfxSettings.ShellType = ShellAdjustedData.ShellType;
	ProjectileVfxSettings.WeaponCaliber = ShellAdjustedData.WeaponCalibre;
	ProjectileVfxSettings.ProjectileNiagaraSystem = GetProjectileNiagaraSystem();

	SpawnedProjectile->SetupProjectileForNewLaunch(this,
	                                               WeaponData.DamageType,
	                                               ShellAdjustedData.Range,
	                                               ShellAdjustedData.BaseDamage,
	                                               PenAdjustedWithGameFlux,
	                                               PenMaxRangeAdjustedWithGameFlux,
	                                               ShellAdjustedData.ShrapnelParticles,
	                                               ShellAdjustedData.ShrapnelRange,
	                                               ShellAdjustedData.ShrapnelDamage,
	                                               ShellAdjustedData.ShrapnelPen,
	                                               OwningPlayer,
	                                               M_WeaponVfx.SurfaceImpactEffects,
	                                               M_WeaponVfx.BounceEffect,
	                                               M_WeaponVfx.BounceSound,
	                                               M_WeaponVfx.ImpactScale,
	                                               M_WeaponVfx.BounceScale,
	                                               ShellAdjustedData.ProjectileMovementSpeed,
	                                               LaunchLocation,
	                                               LaunchRotation,
	                                               M_WeaponVfx.ImpactAttenuation,
	                                               M_WeaponVfx.ImpactConcurrency,
	                                               ProjectileVfxSettings,
	                                               WeaponData.ShellType,
	                                               BuildValidIgnoredActorArray(),
	                                               ShellAdjustedData.WeaponCalibre);

	SpawnedProjectile->SetupArcedLaunch(
		LaunchLocation,
		TargetLocation,
		ShellAdjustedData.ProjectileMovementSpeed,
		ShellAdjustedData.Range,
		M_SplitterSettings.ArchSettings,
		M_WeaponVfx.LaunchAttenuation,
		M_WeaponVfx.LaunchConcurrency);
	if (FRTSNetRole::GetIsNetworkedMatch(World))
	{
		SpawnedProjectile->NetNoteLaunch(ERTSNetShellKind::Arced);
	}

	const float TimeToApex = CalculateArcTimeToApex(LaunchLocation, TargetLocation);
	if (TimeToApex <= KINDA_SMALL_NUMBER)
	{
		return;
	}

	if (UWorld* CurrentWorld = World)
	{
		TWeakObjectPtr<UWeaponStateSplitterArchProjectile> WeakThis(this);
		FTimerHandle SplitTimerHandle;
		CurrentWorld->GetTimerManager().SetTimer(
			SplitTimerHandle,
			[WeakThis, WeakProjectile = TWeakObjectPtr<AProjectile>(SpawnedProjectile), TargetLocation]()
			{
				if (not WeakThis.IsValid() || not WeakProjectile.IsValid())
				{
					return;
				}

				WeakThis->SpawnSplitProjectilesAtApex(
					WeakProjectile->GetActorLocation(),
					TargetLocation,
					WeakProjectile.Get());
			},
			TimeToApex,
			false);
	}
}

void UWeaponStateSplitterArchProjectile::SpawnSplitProjectilesAtApex(const FVector SplitLocation,
                                                                     const FVector OriginalTargetLocation,
                                                                     AProjectile* MainProjectile)
{
	ASmallArmsProjectileManager* ProjectileManager = GetProjectileManager();
	if (not ProjectileManager)
	{
		return;
	}

	if (IsValid(MainProjectile))
	{
		MainProjectile->SetProjectileDormant();
	}

	SpawnSplitEffects(SplitLocation);

	const FWeaponData SplitProjectileData = BuildSplitProjectileData(WeaponData);
	const int32 SplitProjectileCount = FMath::Max(M_SplitterSettings.SplitSettings.SplitProjectileCount, 1);
	for (int32 SplitProjectileIndex = 0; SplitProjectileIndex < SplitProjectileCount; ++SplitProjectileIndex)
	{
		AProjectile* SpawnedProjectile = ProjectileManager->GetDormantTankProjectile();
		if (not IsValid(SpawnedProjectile))
		{
			ReportErrorForWeapon("SPLITTER ARC failed to get a split projectile from the pool manager.");
			continue;
		}

		const FVector SplitTargetLocation = BuildSplitTargetLocation(OriginalTargetLocation);
		LaunchSplitProjectile(SplitProjectileData, SpawnedProjectile, SplitLocation, SplitTargetLocation);
	}
}

void UWeaponStateSplitterArchProjectile::CreateWeaponImpact(const FVector& HitLocation,
                                                            const ERTSSurfaceType HitSurface,
                                                            const FRotator& ImpactRotation)
{
	if (not IsValid(World))
	{
		return;
	}

	const FRTSSurfaceImpactData* const SurfaceData = M_WeaponVfx.SurfaceImpactEffects.Find(HitSurface);
	if (SurfaceData == nullptr)
	{
		const FString SurfaceTypeString = FRTS_PhysicsHelper::GetSurfaceTypeString(HitSurface);
		ReportErrorForWeapon(
			"Could not find impact effect for surface type: " + SurfaceTypeString);
		return;
	}

	UNiagaraSystem* const ConfiguredSplitImpact =
		M_SplitterSettings.SplitSettings.SplitProjectileImpactNiagaraSystem;
	UNiagaraSystem* const ImpactNiagaraSystem = IsValid(ConfiguredSplitImpact)
		? ConfiguredSplitImpact
		: SurfaceData->ImpactEffect;

	M_SplitProjectileImpactPool.PlayImpact(
		HitLocation,
		ImpactRotation,
		ImpactNiagaraSystem,
		M_WeaponVfx.ImpactScale,
		SurfaceData->ImpactSound);
}

void UWeaponStateSplitterArchProjectile::SpawnSplitEffects(const FVector& SplitLocation) const
{
	if (M_SplitterSettings.SplitSettings.SplitNiagaraSystem != nullptr)
	{
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(
			World,
			M_SplitterSettings.SplitSettings.SplitNiagaraSystem,
			SplitLocation,
			FRotator::ZeroRotator,
			FVector::OneVector,
			true,
			true,
			ENCPoolMethod::AutoRelease,
			true);
	}

	if (M_SplitterSettings.SplitSettings.SplitSound == nullptr)
	{
		return;
	}

	UGameplayStatics::PlaySoundAtLocation(
		World,
		M_SplitterSettings.SplitSettings.SplitSound,
		SplitLocation,
		FRotator::ZeroRotator,
		1.0f,
		1.0f,
		0.0f,
		M_SplitterSettings.SplitSettings.SplitSoundAttenuation,
		M_SplitterSettings.SplitSettings.SplitSoundConcurrency);
}

FWeaponData UWeaponStateSplitterArchProjectile::BuildSplitProjectileData(const FWeaponData& SourceWeaponData) const
{
	return BuildSplitProjectileDataFromSettings(SourceWeaponData, M_SplitterSettings.SplitSettings);
}

FWeaponData UWeaponStateSplitterArchProjectile::BuildSplitProjectileDataFromSettings(
	const FWeaponData& SourceWeaponData,
	const FSplitterArcWeaponSplitSettings& SplitSettings)
{
	// Same rule as the main shell in FireProjectile: the split shells are the same shell type, so they get the same
	// shell multipliers (an HE-only gun stores its pen divided by HE_ArmorPenMlt; without this each split fired that
	// neutralised x10 pen). Fire shells have no shell adjustment.
	const bool bIsAPShell = (SourceWeaponData.ShellType == EWeaponShellType::Shell_AP) ||
		(SourceWeaponData.ShellType == EWeaponShellType::Shell_APHE) ||
		(SourceWeaponData.ShellType == EWeaponShellType::Shell_Railgun);
	const bool bIsFireShell = (SourceWeaponData.ShellType == EWeaponShellType::Shell_Fire);
	FWeaponData SplitData = (not bIsAPShell && not bIsFireShell)
		                        ? GLOBAL_GetWeaponDataForShellType(SourceWeaponData)
		                        : SourceWeaponData;

	SplitData.WeaponCalibre = FMath::CeilToInt(SplitData.WeaponCalibre * SplitSettings.SplitCalibreMultiplier);
	SplitData.BaseDamage *= SplitSettings.SplitDamageMultiplier;
	SplitData.ArmorPen *= SplitSettings.SplitArmorPenMultiplier;
	SplitData.ArmorPenMaxRange *= SplitSettings.SplitArmorPenMultiplier;
	SplitData.ShrapnelRange *= SplitSettings.SplitAoeMultiplier;
	SplitData.ShrapnelDamage *= SplitSettings.SplitAoeMultiplier;
	SplitData.ShrapnelPen *= SplitSettings.SplitAoeMultiplier;

	const float MinSpeedMultiplier = SplitSettings.SplitProjectileSpeedMultiplierMin;
	const float MaxSpeedMultiplier = SplitSettings.SplitProjectileSpeedMultiplierMax;
	const float SpeedMultiplierLow = FMath::Min(MinSpeedMultiplier, MaxSpeedMultiplier);
	const float SpeedMultiplierHigh = FMath::Max(MinSpeedMultiplier, MaxSpeedMultiplier);
	const float ProjectileSpeedMultiplier = FMath::FRandRange(SpeedMultiplierLow, SpeedMultiplierHigh);
	SplitData.ProjectileMovementSpeed *= ProjectileSpeedMultiplier;

	return SplitData;
}

FVector UWeaponStateSplitterArchProjectile::BuildSplitTargetLocation(const FVector& OriginalTargetLocation) const
{
	const float SpreadRadius = M_SplitterSettings.SplitSettings.SplitSpreadRadius;
	const FVector RandomOffset(
		FMath::FRandRange(-SpreadRadius, SpreadRadius),
		FMath::FRandRange(-SpreadRadius, SpreadRadius),
		0.0f);
	return OriginalTargetLocation + RandomOffset;
}

float UWeaponStateSplitterArchProjectile::CalculateArcTimeToApex(const FVector& LaunchLocation,
                                                                 const FVector& TargetLocation) const
{
	if (World == nullptr)
	{
		return 0.0f;
	}

	const FVector LaunchToTarget = TargetLocation - LaunchLocation;
	const FVector FlatDelta(LaunchToTarget.X, LaunchToTarget.Y, 0.0f);
	const float HorizontalDistance = FlatDelta.Size();
	const float GravityZ = World->GetGravityZ();
	if (HorizontalDistance <= KINDA_SMALL_NUMBER || FMath::IsNearlyZero(GravityZ))
	{
		return 0.0f;
	}

	const float HighestPoint = FMath::Max(LaunchLocation.Z, TargetLocation.Z);
	const float BaseApexHeight = HighestPoint + (HorizontalDistance * M_SplitterSettings.ArchSettings.
			ApexHeightMultiplier)
		+ M_SplitterSettings.ArchSettings.ApexHeightOffset;
	const float MinimumHeight = HighestPoint + M_SplitterSettings.ArchSettings.MinApexOffset;
	const float DesiredApexHeight = FMath::Max(BaseApexHeight, MinimumHeight);
	if (DesiredApexHeight <= LaunchLocation.Z)
	{
		return 0.0f;
	}

	const float Gravity = FMath::Abs(GravityZ);
	const float BaseVerticalVelocity = FMath::Sqrt(2.0f * Gravity * (DesiredApexHeight - LaunchLocation.Z));
	constexpr float MinCurvatureVerticalVelocityMultiplier = 0.25f;
	constexpr float MaxCurvatureVerticalVelocityMultiplier = 4.0f;
	const float CurvatureMultiplier = FMath::Clamp(
		M_SplitterSettings.ArchSettings.CurvatureVerticalVelocityMultiplier,
		MinCurvatureVerticalVelocityMultiplier,
		MaxCurvatureVerticalVelocityMultiplier);
	const float InitialVerticalVelocity = BaseVerticalVelocity * CurvatureMultiplier;
	return InitialVerticalVelocity / Gravity;
}

void UWeaponStateSplitterArchProjectile::LaunchSplitProjectile(const FWeaponData& SplitProjectileData,
                                                               AProjectile* SpawnedProjectile,
                                                               const FVector& LaunchLocation,
                                                               const FVector& TargetLocation)
{
	if (FRTSNetRole::BlockClientFire(World))
	{
		return;
	}
	const FVector LaunchDirection = (TargetLocation - LaunchLocation).GetSafeNormal();
	if (LaunchDirection.IsNearlyZero())
	{
		return;
	}

	const FRotator LaunchRotation = LaunchDirection.Rotation();
	FProjectileVfxSettings ProjectileVfxSettings;
	ProjectileVfxSettings.ShellType = SplitProjectileData.ShellType;
	ProjectileVfxSettings.WeaponCaliber = SplitProjectileData.WeaponCalibre;
	ProjectileVfxSettings.ProjectileNiagaraSystem = GetProjectileNiagaraSystem();

	constexpr float PenFluxFactorHigh = 1 + DeveloperSettings::GameBalance::Weapons::ArmorPenFluxPercentage / 100;
	constexpr float PenFluxFactorLow = 1 - DeveloperSettings::GameBalance::Weapons::ArmorPenFluxPercentage / 100;
#if RTS_WITH_MAP_TESTS
	if (FRTSNetRole::GetIsConnectedClient(World))
	{
#if RTS_WITH_MAP_TESTS
		FRTSNetSmokeFight::Counter(TEXT("gameplay_rolls"), 1);
#endif
	}
#endif
	const float PenAdjustedWithGameFlux = FMath::RandRange(
		SplitProjectileData.ArmorPen * PenFluxFactorLow,
		SplitProjectileData.ArmorPen * PenFluxFactorHigh);
	const float PenMaxRangeAdjustedWithGameFlux = FMath::RandRange(
		SplitProjectileData.ArmorPenMaxRange * PenFluxFactorLow,
		SplitProjectileData.ArmorPenMaxRange * PenFluxFactorHigh);

	SpawnedProjectile->SetupProjectileForNewLaunch(
		this,
		WeaponData.DamageType,
		SplitProjectileData.Range,
		SplitProjectileData.BaseDamage,
		PenAdjustedWithGameFlux,
		PenMaxRangeAdjustedWithGameFlux,
		SplitProjectileData.ShrapnelParticles,
		SplitProjectileData.ShrapnelRange,
		SplitProjectileData.ShrapnelDamage,
		SplitProjectileData.ShrapnelPen,
		OwningPlayer,
		M_WeaponVfx.SurfaceImpactEffects,
		M_WeaponVfx.BounceEffect,
		M_WeaponVfx.BounceSound,
		M_WeaponVfx.ImpactScale,
		M_WeaponVfx.BounceScale,
		SplitProjectileData.ProjectileMovementSpeed,
		LaunchLocation,
		LaunchRotation,
		M_WeaponVfx.ImpactAttenuation,
		M_WeaponVfx.ImpactConcurrency,
		ProjectileVfxSettings,
		WeaponData.ShellType,
		BuildValidIgnoredActorArray(),
		SplitProjectileData.WeaponCalibre);
	if (FRTSNetRole::GetIsNetworkedMatch(World))
	{
		SpawnedProjectile->NetNoteLaunch(ERTSNetShellKind::Splitter);
	}
}

void UWeaponStateRocketProjectile::InitRocketProjectileWeapon(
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
	const float NewBurstCooldown,
	const int32 NewSingleBurstAmountMaxBurstAmount,
	const int32 NewMinBurstAmount,
	const bool bNewCreateShellCasingOnEveryRandomBurst)
{
	constexpr int32 InitialRocketSocketIndex = 0;

	M_RocketSettings = NewRocketSettings;
	M_NextRocketSocketIndex = InitialRocketSocketIndex;
	InitProjectileWeapon(
		NewOwningPlayer,
		NewWeaponIndex,
		NewWeaponName,
		NewWeaponBurstMode,
		NewWeaponOwner,
		NewMeshComponent,
		NewFireSocketName,
		NewWorld,
		ProjectileNiagaraSystem,
		NewWeaponVFX,
		NewWeaponShellCase,
		NewBurstCooldown,
		NewSingleBurstAmountMaxBurstAmount,
		NewMinBurstAmount,
		bNewCreateShellCasingOnEveryRandomBurst);

	if (M_RocketSettings.bSetupWithAttachedRocketsMesh)
	{
		InitRocket_SetupAttachedRocketInstances();
	}
}

void UWeaponStateRocketProjectile::SortLaunchSocketNamesByNumericSuffix(TArray<FName>& InOutSocketNames)
{
	struct FSocketNameSortKey
	{
		FString Prefix;
		int32 NumericSuffix = INDEX_NONE;
	};

	auto MakeSortKey = [](const FName& SocketName) -> FSocketNameSortKey
	{
		const FString SocketString = SocketName.ToString();
		int32 DigitStartIndex = SocketString.Len();
		while (DigitStartIndex > 0 && FChar::IsDigit(SocketString[DigitStartIndex - 1]))
		{
			--DigitStartIndex;
		}
		FSocketNameSortKey SortKey;
		SortKey.Prefix = SocketString.Left(DigitStartIndex);
		const FString DigitString = SocketString.Mid(DigitStartIndex);
		SortKey.NumericSuffix = DigitString.IsEmpty() ? INDEX_NONE : FCString::Atoi(*DigitString);
		return SortKey;
	};

	InOutSocketNames.StableSort([&MakeSortKey](const FName& LeftName, const FName& RightName)
	{
		const FSocketNameSortKey LeftKey = MakeSortKey(LeftName);
		const FSocketNameSortKey RightKey = MakeSortKey(RightName);
		const int32 PrefixComparison = LeftKey.Prefix.Compare(RightKey.Prefix, ESearchCase::IgnoreCase);
		if (PrefixComparison != 0)
		{
			return PrefixComparison < 0;
		}
		return LeftKey.NumericSuffix < RightKey.NumericSuffix;
	});
}

void UWeaponStateRocketProjectile::InitRocket_SetupAttachedRocketInstances()
{
	if (M_RocketSettings.FireSocketNames.IsEmpty())
	{
		CollectFilteredLaunchSocketNames();
	}
	if (not IsValid(MeshComponent) || not IsValid(MeshComponent->GetOwner()))
	{
		ReportErrorForWeapon("ROCKET PROJECTILE weapon needs a mesh component with an owner for attached rockets.");
		return;
	}
	if (not M_RocketSettings.RocketMesh)
	{
		ReportErrorForWeapon("ROCKET PROJECTILE weapon needs RocketSettings.RocketMesh for attached rockets.");
		return;
	}
	if (M_RocketSettings.FireSocketNames.IsEmpty())
	{
		ReportErrorForWeapon("ROCKET PROJECTILE weapon has no launch sockets for attached rockets: set "
			"RocketSettings.FireSocketNames or AttachedRocketsSocketNameFilter.");
		return;
	}

	const FName ParentBoneName = GetAttachedRocketsParentBoneName();
	if (not CreateAttachedRocketInstanceComponent(ParentBoneName))
	{
		return;
	}
	AddAttachedRocketInstances(ParentBoneName);
	RTSRackReplay::WeaponReady(*this);
	if (M_SocketToAttachedRocketIndex.IsEmpty())
	{
		ReportErrorForWeapon("ROCKET PROJECTILE weapon found none of its launch sockets on the mesh for attached rockets.");
		return;
	}

	// One rocket per socket; a full magazine shows every rocket.
	WeaponData.MagCapacity = M_SocketToAttachedRocketIndex.Num();
	ForceInstantReload();
}

void UWeaponStateRocketProjectile::CollectFilteredLaunchSocketNames()
{
	if (M_RocketSettings.AttachedRocketsSocketNameFilter.IsNone() || not IsValid(MeshComponent))
	{
		return;
	}

	const FString SocketNameFilter = M_RocketSettings.AttachedRocketsSocketNameFilter.ToString();
	TArray<FName> FilteredSocketNames;
	for (const FName& SocketName : MeshComponent->GetAllSocketNames())
	{
		if (SocketName.ToString().Contains(SocketNameFilter))
		{
			FilteredSocketNames.Add(SocketName);
		}
	}
	SortLaunchSocketNamesByNumericSuffix(FilteredSocketNames);
	M_RocketSettings.FireSocketNames = FilteredSocketNames;
}

FName UWeaponStateRocketProjectile::GetAttachedRocketsParentBoneName() const
{
	const USkinnedMeshComponent* SkinnedMeshComponent = Cast<USkinnedMeshComponent>(MeshComponent);
	if (not IsValid(SkinnedMeshComponent) || M_RocketSettings.FireSocketNames.IsEmpty())
	{
		// Static meshes have no bones: the rockets follow the mesh component itself.
		return NAME_None;
	}
	return SkinnedMeshComponent->GetSocketBoneName(M_RocketSettings.FireSocketNames[0]);
}

bool UWeaponStateRocketProjectile::CreateAttachedRocketInstanceComponent(const FName ParentBoneName)
{
	AActor* MeshOwner = MeshComponent->GetOwner();
	const FName ComponentName = MakeUniqueObjectName(MeshOwner, URTSHidableInstancedStaticMeshComponent::StaticClass(),
	                                                 TEXT("RocketWeaponAttachedInstances"));
	M_AttachedRocketInstances = NewObject<URTSHidableInstancedStaticMeshComponent>(MeshOwner, ComponentName);
	if (not IsValid(M_AttachedRocketInstances))
	{
		ReportErrorForWeapon("ROCKET PROJECTILE weapon failed to create the attached rocket instance component.");
		return false;
	}

	// Attached to the launch sockets' bone so the rockets pitch with the rack.
	M_AttachedRocketInstances->AttachToComponent(MeshComponent, FAttachmentTransformRules::KeepRelativeTransform,
	                                             ParentBoneName);
	M_AttachedRocketInstances->SetRelativeTransform(FTransform::Identity);
	M_AttachedRocketInstances->RegisterComponent();
	M_AttachedRocketInstances->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	M_AttachedRocketInstances->SetGenerateOverlapEvents(false);
	M_AttachedRocketInstances->SetCanEverAffectNavigation(false);
	M_AttachedRocketInstances->SetStaticMesh(M_RocketSettings.RocketMesh);
	if (FRTSNetRole::GetIsNetworkedMatch(World) && not M_RocketSettings.FireSocketNames.IsEmpty())
	{
		M_AttachedRocketInstances->ComponentTags.Add(M_RocketSettings.FireSocketNames[0]);
	}
	return true;
}

void UWeaponStateRocketProjectile::AddAttachedRocketInstances(const FName ParentBoneName)
{
	M_SocketToAttachedRocketIndex.Reset();
	// NAME_None resolves to the component transform.
	const FTransform ParentWorldTransform = MeshComponent->GetSocketTransform(ParentBoneName, RTS_World);
	// The instances inherit the parent bone's scale (a scaled root bone scales every bone), so cancel it to keep
	// RocketScale relative to the mesh component like the vertical rocket weapon.
	const FVector ParentBoneComponentScale = MeshComponent->GetSocketTransform(ParentBoneName, RTS_Component).
	                                                       GetScale3D();
	const FVector InstanceScale = ParentBoneComponentScale.IsNearlyZero()
		                              ? M_RocketSettings.RocketScale
		                              : M_RocketSettings.RocketScale / ParentBoneComponentScale;
	for (const FName& SocketName : M_RocketSettings.FireSocketNames)
	{
		if (not MeshComponent->DoesSocketExist(SocketName) || M_SocketToAttachedRocketIndex.Contains(SocketName))
		{
			continue;
		}

		const FTransform SocketWorldTransform = MeshComponent->GetSocketTransform(SocketName, RTS_World);
		FTransform InstanceTransform = SocketWorldTransform.GetRelativeTransform(ParentWorldTransform);
		InstanceTransform.SetLocation(InstanceTransform.TransformPosition(M_RocketSettings.LocalSocketAttachOffset));
		InstanceTransform.SetScale3D(InstanceScale);

		const int32 InstanceIndex = M_AttachedRocketInstances->AddInstance(InstanceTransform, false);
		if (InstanceIndex != INDEX_NONE)
		{
			M_SocketToAttachedRocketIndex.Add(SocketName, InstanceIndex);
		}
	}
}

void UWeaponStateRocketProjectile::HideAttachedRocketInstanceForSocket(const FName SocketName) const
{
	if (not IsValid(M_AttachedRocketInstances))
	{
		return;
	}
	if (const int32* InstanceIndex = M_SocketToAttachedRocketIndex.Find(SocketName))
	{
		M_AttachedRocketInstances->SetInstanceHidden(*InstanceIndex, true);
		RTSRackReplay::WeaponChanged(*this);
	}
}

void UWeaponStateRocketProjectile::UnhideAllAttachedRocketInstances() const
{
	if (bM_NetClient)
	{
		return;
	}
	if (not IsValid(M_AttachedRocketInstances))
	{
		return;
	}
	for (const TPair<FName, int32>& EachSocketToInstance : M_SocketToAttachedRocketIndex)
	{
		// Rockets not fired yet are still shown.
		if (M_AttachedRocketInstances->GetIsInstanceHidden(EachSocketToInstance.Value))
		{
			M_AttachedRocketInstances->SetInstanceHidden(EachSocketToInstance.Value, false);
		}
	}
	RTSRackReplay::WeaponChanged(*this);
}

void UWeaponStateRocketProjectile::OnReloadFinished_PostReload()
{
	Super::OnReloadFinished_PostReload();
	if (M_SocketToAttachedRocketIndex.IsEmpty())
	{
		return;
	}
	UnhideAllAttachedRocketInstances();
	// A full rack fires in socket order again.
	M_NextRocketSocketIndex = 0;
}

void UWeaponStateRocketProjectile::FireWeaponSystem()
{
	if (FRTSNetRole::BlockClientFire(World))
	{
		return;
	}
	if (WeaponOwner)
	{
		// The turret passes its lead point as the aim point; without lead the rocket flies at the target itself.
		const bool bUseLeadAimPoint = GetAimsAheadOfAircraft() && not ExplicitAimPoint.IsZero();
		FireProjectile(bUseLeadAimPoint ? ExplicitAimPoint : WeaponOwner->GetTargetLocation(WeaponIndex));
	}
}

bool UWeaponStateRocketProjectile::GetAimsAheadOfAircraft() const
{
	const float LargestSwing = FMath::Max(M_RocketSettings.RandomSwingYawDeviationMin,
	                                      M_RocketSettings.RandomSwingYawDeviationMax);
	return M_RocketSettings.bAimAheadOfAircraft && LargestSwing <= KINDA_SMALL_NUMBER
		&& GetClass() == UWeaponStateRocketProjectile::StaticClass();
}

float UWeaponStateRocketProjectile::GetProjectileSpeedAgainstAircraft() const
{
	// The rocket flight sets its own speed at launch, which has no extra speed against aircraft.
	return GetShellAdjustedProjectileSpeed() * M_RocketSettings.StraightSpeedMlt;
}

void UWeaponStateRocketProjectile::CreateLaunchVfx(
	const FVector& /*LaunchLocation*/,
	const FVector& /*ForwardVector*/,
	const bool bCreateShellCase)
{
	if (not IsValid(MeshComponent))
	{
		return;
	}

	if (not World)
	{
		return;
	}

	const FRocketLaunchSocketData LaunchData = GetRocketLaunchSocketData(bM_NetClient);

	RTS_TRACE_MUZZLE(this);
	if (M_WeaponVfx.LaunchSound && ConsumeLaunchSoundForShot())
	{
		UFarLaunchAudioSubsystem::PlayLaunchSoundAtLocation(World, M_WeaponVfx.LaunchSound, LaunchData.LaunchLocation,
		                                                     M_WeaponVfx.LaunchAttenuation, M_WeaponVfx.LaunchConcurrency,
		                                                     WeaponData.WeaponCalibre);
	}

	CreateLaunchAndSmokeVfx(LaunchData.SocketName, LaunchData.ForwardVector.Rotation(), LaunchData.LaunchLocation);

	if (bCreateShellCase)
	{
		WeaponShellCase.SpawnShellCase();
	}
}

UWeaponStateRocketProjectile::FRocketLaunchSocketData
UWeaponStateRocketProjectile::GetRocketLaunchSocketData(const bool bAdvanceSocketIndex)
{
	if (not IsValid(MeshComponent))
	{
		return FRocketLaunchSocketData();
	}

	constexpr int32 FirstSocketIndex = 0;
	constexpr int32 SocketIndexIncrement = 1;
	const int32 SocketCount = M_RocketSettings.FireSocketNames.Num();
	const bool bHasSocketOverrides = SocketCount > FirstSocketIndex;
	const int32 MaxSocketIndex = SocketCount - SocketIndexIncrement;
	const int32 SelectedSocketIndex = bHasSocketOverrides
		                                  ? FMath::Clamp(M_NextRocketSocketIndex, FirstSocketIndex, MaxSocketIndex)
		                                  : FirstSocketIndex;
	const FName SelectedSocketName = bHasSocketOverrides
		                                 ? M_RocketSettings.FireSocketNames[SelectedSocketIndex]
		                                 : FireSocketName;

	if (bHasSocketOverrides && bAdvanceSocketIndex)
	{
		M_NextRocketSocketIndex = (SelectedSocketIndex + SocketIndexIncrement) % SocketCount;
	}

	const FName SocketNameToUse = SelectedSocketName.IsNone() ? FireSocketName : SelectedSocketName;
	const FQuat SocketRotation = MeshComponent->GetSocketQuaternion(SocketNameToUse);

	FRocketLaunchSocketData LaunchData;
	LaunchData.SocketName = SocketNameToUse;
	LaunchData.LaunchLocation = MeshComponent->GetSocketLocation(SocketNameToUse);
	LaunchData.ForwardVector = SocketRotation.GetForwardVector();

	// draw debug of socket forward vector 200 units.
	if constexpr (DeveloperSettings::Debugging::GTurret_Master_Compile_DebugSymbols)
	{
		if (World)
		{
			constexpr float DebugLineLength = 200.0f;
			constexpr float DebugLineLifetime = 0.1f;
			constexpr int32 DebugLineDepthPriority = 0;
			constexpr float DebugLineThickness = 5.0f;

			DrawDebugLine(World,
			              LaunchData.LaunchLocation,
			              LaunchData.LaunchLocation + LaunchData.ForwardVector * DebugLineLength,
			              FColor::Red,
			              false,
			              DebugLineLifetime,
			              DebugLineDepthPriority,
			              DebugLineThickness);
		}
	}

	return LaunchData;
}

void UWeaponStateRocketProjectile::FireProjectile(const FVector& TargetLocationRaw)
{
	if (FRTSNetRole::BlockClientFire(World))
	{
		return;
	}
	ASmallArmsProjectileManager* ProjectileManager = GetProjectileManager();
	if (not ProjectileManager)
	{
		return;
	}

	const FRocketLaunchSocketData LaunchData = GetRocketLaunchSocketData(true);
	const FVector LaunchLocation = LaunchData.LaunchLocation;

	FVector TargetLocation = FRTSWeaponHelpers::ApplyAccuracyDeviationForArchWeapon(
		TargetLocationRaw, WeaponData.Accuracy);

	FVector LaunchDirection = (TargetLocation - LaunchLocation).GetSafeNormal();
	if (LaunchDirection.IsNearlyZero())
	{
		LaunchDirection = LaunchData.ForwardVector.GetSafeNormal();
	}
	const FRotator LaunchRotation = LaunchDirection.Rotation();

	AProjectile* SpawnedProjectile = ProjectileManager->GetDormantTankProjectile();

	if (not IsValid(SpawnedProjectile))
	{
		ReportErrorForWeapon("ROCKET PROJECTILE weapon failed to get dormant projectile from pool manager.");
		return;
	}
	HideAttachedRocketInstanceForSocket(LaunchData.SocketName);

	const bool bIsAPShell = (WeaponData.ShellType == EWeaponShellType::Shell_AP) || (WeaponData.ShellType ==
		EWeaponShellType::Shell_APHE) || (WeaponData.ShellType == EWeaponShellType::Shell_Railgun);
	const bool bIsFireShell = (WeaponData.ShellType == EWeaponShellType::Shell_Fire);
	if (not bIsAPShell && not bIsFireShell)
	{
		FWeaponData ShellAdjustedData = GLOBAL_GetWeaponDataForShellType(WeaponData);
		FireProjectileWithShellAdjustedStats(
			ShellAdjustedData,
			SpawnedProjectile,
			LaunchLocation,
			LaunchRotation,
			TargetLocation);
	}
	else
	{
		FireProjectileWithShellAdjustedStats(
			WeaponData,
			SpawnedProjectile,
			LaunchLocation,
			LaunchRotation,
			TargetLocation);
	}
}

void UWeaponStateRocketProjectile::FireProjectileWithShellAdjustedStats(const FWeaponData& ShellAdjustedData,
                                                                        AProjectile* Projectile,
                                                                        const FVector& LaunchLocation,
                                                                        const FRotator& LaunchRotation,
                                                                        const FVector& TargetLocation)
{
	if (FRTSNetRole::BlockClientFire(World))
	{
		return;
	}
	constexpr float PenFluxFactorHigh = 1 + DeveloperSettings::GameBalance::Weapons::ArmorPenFluxPercentage / 100;
	constexpr float PenFluxFactorLow = 1 - DeveloperSettings::GameBalance::Weapons::ArmorPenFluxPercentage / 100;
#if RTS_WITH_MAP_TESTS
	if (FRTSNetRole::GetIsConnectedClient(World))
	{
#if RTS_WITH_MAP_TESTS
		FRTSNetSmokeFight::Counter(TEXT("gameplay_rolls"), 1);
#endif
	}
#endif
	const float PenAdjustedWithGameFlux = FMath::RandRange(ShellAdjustedData.ArmorPen * PenFluxFactorLow,
	                                                       ShellAdjustedData.ArmorPen * PenFluxFactorHigh);
	const float PenMaxRangeAdjustedWithGameFlux = FMath::RandRange(
		ShellAdjustedData.ArmorPenMaxRange * PenFluxFactorLow,
		ShellAdjustedData.ArmorPenMaxRange * PenFluxFactorHigh);

	FProjectileVfxSettings ProjectileVfxSettings;
	ProjectileVfxSettings.ShellType = ShellAdjustedData.ShellType;
	ProjectileVfxSettings.WeaponCaliber = ShellAdjustedData.WeaponCalibre;
	ProjectileVfxSettings.ProjectileNiagaraSystem = GetProjectileNiagaraSystem();

	Projectile->SetupProjectileForNewLaunch(this, WeaponData.DamageType, ShellAdjustedData.Range,
	                                        ShellAdjustedData.BaseDamage, PenAdjustedWithGameFlux,
	                                        PenMaxRangeAdjustedWithGameFlux,
	                                        ShellAdjustedData.ShrapnelParticles, ShellAdjustedData.ShrapnelRange,
	                                        ShellAdjustedData.ShrapnelDamage,
	                                        ShellAdjustedData.ShrapnelPen, OwningPlayer,
	                                        M_WeaponVfx.SurfaceImpactEffects, M_WeaponVfx.BounceEffect,
	                                        M_WeaponVfx.BounceSound,
	                                        M_WeaponVfx.ImpactScale,
	                                        M_WeaponVfx.BounceScale,
	                                        ShellAdjustedData.ProjectileMovementSpeed,
	                                        LaunchLocation, LaunchRotation,
	                                        M_WeaponVfx.ImpactAttenuation,
	                                        M_WeaponVfx.ImpactConcurrency, ProjectileVfxSettings, WeaponData.ShellType,
	                                        BuildValidIgnoredActorArray(),
	                                        ShellAdjustedData.WeaponCalibre);

	Projectile->SetupRocketSwingLaunch(LaunchLocation, TargetLocation, ShellAdjustedData.ProjectileMovementSpeed,
	                                   M_RocketSettings);
	if (FRTSNetRole::GetIsNetworkedMatch(World))
	{
		Projectile->NetNoteLaunch(ERTSNetShellKind::RocketSwing);
	}

	if (M_RocketSettings.RocketMesh)
	{
		Projectile->SetupAttachedRocketMesh(M_RocketSettings.RocketMesh);
	}
}

void UWeaponStateHomingMissile::InitHomingMissileWeapon(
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
	const float NewBurstCooldown,
	const int32 NewSingleBurstAmountMaxBurstAmount,
	const int32 NewMinBurstAmount,
	const bool bNewCreateShellCasingOnEveryRandomBurst)
{
	M_HomingMissileSettings = NewHomingMissileSettings;
	InitRocketProjectileWeapon(
		NewOwningPlayer,
		NewWeaponIndex,
		NewWeaponName,
		NewWeaponBurstMode,
		NewWeaponOwner,
		NewMeshComponent,
		NewFireSocketName,
		NewWorld,
		ProjectileNiagaraSystem,
		NewWeaponVFX,
		NewWeaponShellCase,
		NewHomingMissileSettings.RocketSettings,
		NewBurstCooldown,
		NewSingleBurstAmountMaxBurstAmount,
		NewMinBurstAmount,
		bNewCreateShellCasingOnEveryRandomBurst);
}

void UWeaponStateHomingMissile::FireProjectile(const FVector& TargetLocationRaw)
{
	if (FRTSNetRole::BlockClientFire(World))
	{
		return;
	}
	ASmallArmsProjectileManager* ProjectileManager = GetProjectileManager();
	if (not ProjectileManager)
	{
		return;
	}

	const FRocketLaunchSocketData LaunchData = GetRocketLaunchSocketData(true);
	const FVector LaunchLocation = LaunchData.LaunchLocation;
	FVector TargetLocation = FRTSWeaponHelpers::ApplyAccuracyDeviationForArchWeapon(
		TargetLocationRaw,
		WeaponData.Accuracy);
	FVector LaunchDirection = (TargetLocation - LaunchLocation).GetSafeNormal();
	if (LaunchDirection.IsNearlyZero())
	{
		LaunchDirection = LaunchData.ForwardVector.GetSafeNormal();
	}

	AProjectile* SpawnedProjectile = ProjectileManager->GetDormantTankProjectile();
	if (not IsValid(SpawnedProjectile))
	{
		ReportErrorForWeapon("HOMING MISSILE weapon failed to get dormant projectile from pool manager.");
		return;
	}
	HideAttachedRocketInstanceForSocket(LaunchData.SocketName);

	AActor* TargetActor = WeaponOwner ? WeaponOwner->GetTargetActor(WeaponIndex) : nullptr;
	const bool bIsAPShell = (WeaponData.ShellType == EWeaponShellType::Shell_AP)
		|| (WeaponData.ShellType == EWeaponShellType::Shell_APHE)
		|| (WeaponData.ShellType == EWeaponShellType::Shell_Railgun);
	const bool bIsFireShell = WeaponData.ShellType == EWeaponShellType::Shell_Fire;
	const FWeaponData ShellAdjustedData = (not bIsAPShell && not bIsFireShell)
		                                      ? GLOBAL_GetWeaponDataForShellType(WeaponData)
		                                      : WeaponData;
	FireProjectileWithShellAdjustedStats(
		ShellAdjustedData,
		SpawnedProjectile,
		LaunchLocation,
		LaunchDirection.Rotation(),
		TargetLocation,
		TargetActor);
}

void UWeaponStateHomingMissile::FireProjectileWithShellAdjustedStats(const FWeaponData& ShellAdjustedData,
                                                                     AProjectile* Projectile,
                                                                     const FVector& LaunchLocation,
                                                                     const FRotator& LaunchRotation,
                                                                     const FVector& TargetLocation,
                                                                     AActor* TargetActor)
{
	if (FRTSNetRole::BlockClientFire(World))
	{
		return;
	}
	constexpr float PenFluxFactorHigh = 1 + DeveloperSettings::GameBalance::Weapons::ArmorPenFluxPercentage / 100;
	constexpr float PenFluxFactorLow = 1 - DeveloperSettings::GameBalance::Weapons::ArmorPenFluxPercentage / 100;
#if RTS_WITH_MAP_TESTS
	if (FRTSNetRole::GetIsConnectedClient(World))
	{
#if RTS_WITH_MAP_TESTS
		FRTSNetSmokeFight::Counter(TEXT("gameplay_rolls"), 1);
#endif
	}
#endif
	const float PenAdjustedWithGameFlux = FMath::RandRange(ShellAdjustedData.ArmorPen * PenFluxFactorLow,
	                                                       ShellAdjustedData.ArmorPen * PenFluxFactorHigh);
	const float PenMaxRangeAdjustedWithGameFlux = FMath::RandRange(
		ShellAdjustedData.ArmorPenMaxRange * PenFluxFactorLow,
		ShellAdjustedData.ArmorPenMaxRange * PenFluxFactorHigh);

	FProjectileVfxSettings ProjectileVfxSettings;
	ProjectileVfxSettings.ShellType = ShellAdjustedData.ShellType;
	ProjectileVfxSettings.WeaponCaliber = ShellAdjustedData.WeaponCalibre;
	ProjectileVfxSettings.ProjectileNiagaraSystem = GetProjectileNiagaraSystem();

	Projectile->SetupProjectileForNewLaunch(this, WeaponData.DamageType, ShellAdjustedData.Range,
	                                        ShellAdjustedData.BaseDamage, PenAdjustedWithGameFlux,
	                                        PenMaxRangeAdjustedWithGameFlux,
	                                        ShellAdjustedData.ShrapnelParticles, ShellAdjustedData.ShrapnelRange,
	                                        ShellAdjustedData.ShrapnelDamage, ShellAdjustedData.ShrapnelPen,
	                                        OwningPlayer, M_WeaponVfx.SurfaceImpactEffects, M_WeaponVfx.BounceEffect,
	                                        M_WeaponVfx.BounceSound, M_WeaponVfx.ImpactScale, M_WeaponVfx.BounceScale,
	                                        ShellAdjustedData.ProjectileMovementSpeed, LaunchLocation, LaunchRotation,
	                                        M_WeaponVfx.ImpactAttenuation, M_WeaponVfx.ImpactConcurrency,
	                                        ProjectileVfxSettings, WeaponData.ShellType, BuildValidIgnoredActorArray(),
	                                        ShellAdjustedData.WeaponCalibre);
	Projectile->SetupHomingMissileLaunch(
		LaunchLocation,
		TargetActor,
		TargetLocation,
		ShellAdjustedData.ProjectileMovementSpeed,
		M_HomingMissileSettings);
	if (FRTSNetRole::GetIsNetworkedMatch(World))
	{
		Projectile->NetNoteLaunch(ERTSNetShellKind::Homing);
	}
	if (M_HomingMissileSettings.RocketSettings.RocketMesh)
	{
		Projectile->SetupAttachedRocketMesh(M_HomingMissileSettings.RocketSettings.RocketMesh);
	}
}

void URailRocketWeaponState::InitRailRocketWeapon(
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
	const float NewBurstCooldown,
	const int32 NewSingleBurstAmountMaxBurstAmount,
	const int32 NewMinBurstAmount,
	const bool bNewCreateShellCasingOnEveryRandomBurst)
{
	M_RailRocketSettings = NewRailRocketSettings;
	bM_HasLaunchVfxForNextRocket = false;
	InitRocketProjectileWeapon(
		NewOwningPlayer,
		NewWeaponIndex,
		NewWeaponName,
		NewWeaponBurstMode,
		NewWeaponOwner,
		NewMeshComponent,
		NewFireSocketName,
		NewWorld,
		ProjectileNiagaraSystem,
		NewWeaponVFX,
		NewWeaponShellCase,
		NewRailRocketSettings.RocketSettings,
		NewBurstCooldown,
		NewSingleBurstAmountMaxBurstAmount,
		NewMinBurstAmount,
		bNewCreateShellCasingOnEveryRandomBurst);
}

void URailRocketWeaponState::CreateLaunchVfx(
	const FVector& LaunchLocation,
	const FVector& ForwardVector,
	const bool bCreateShellCase)
{
	// The base effect reads the socket that fires next (not yet advanced), so it plays at the rail about to fire.
	Super::CreateLaunchVfx(LaunchLocation, ForwardVector, bCreateShellCase);
	bM_HasLaunchVfxForNextRocket = true;
}

void URailRocketWeaponState::FireProjectile(const FVector& TargetLocationRaw)
{
	if (FRTSNetRole::BlockClientFire(World))
	{
		return;
	}
	// Consumed up front so an aborted shot never hands its launch effect to the next rocket.
	const bool bLaunchVfxAlreadyCreated = bM_HasLaunchVfxForNextRocket;
	bM_HasLaunchVfxForNextRocket = false;

	ASmallArmsProjectileManager* ProjectileManager = GetProjectileManager();
	if (not ProjectileManager)
	{
		return;
	}

	AProjectile* SpawnedProjectile = ProjectileManager->GetDormantTankProjectile();
	if (not IsValid(SpawnedProjectile))
	{
		ReportErrorForWeapon("RAIL ROCKET weapon failed to get dormant projectile from pool manager.");
		return;
	}

	if (not bLaunchVfxAlreadyCreated)
	{
		// Must run before the socket index advances so the flash plays at the rail that fires.
		Super::CreateLaunchVfx(FVector::ZeroVector, FVector::ZeroVector, false);
	}

	const FRocketLaunchSocketData LaunchData = GetRocketLaunchSocketData(true);
	HideAttachedRocketInstanceForSocket(LaunchData.SocketName);
	FireRailRocketWithShellAdjustedStats(
		GetShellAdjustedWeaponData(),
		SpawnedProjectile,
		LaunchData,
		GetLineSalvoTargetLocation(GetScatteredTargetLocation(TargetLocationRaw), LaunchData));
}

FVector URailRocketWeaponState::GetLineSalvoTargetLocation(const FVector& TargetLocation,
                                                           const FRocketLaunchSocketData& LaunchData) const
{
	const int32 SocketIndex = M_RailRocketSettings.RocketSettings.FireSocketNames.IndexOfByKey(LaunchData.SocketName);
	if (not M_RailRocketSettings.LateralTargetOffsets.IsValidIndex(SocketIndex))
	{
		return TargetLocation;
	}
	const FVector FlatDirection = (TargetLocation - LaunchData.LaunchLocation).GetSafeNormal2D();
	const FVector RightDirection = FVector::CrossProduct(FVector::UpVector, FlatDirection);
	return TargetLocation + RightDirection * M_RailRocketSettings.LateralTargetOffsets[SocketIndex];
}

FVector URailRocketWeaponState::GetScatteredTargetLocation(const FVector& RawTargetLocation) const
{
	FVector TargetLocation = FRTSWeaponHelpers::ApplyAccuracyDeviationForArchWeapon(
		RawTargetLocation, WeaponData.Accuracy);
	const float ScatterRadius = FMath::Max(M_RailRocketSettings.TargetScatterRadius, 0.0f);
	if (ScatterRadius <= KINDA_SMALL_NUMBER)
	{
		return TargetLocation;
	}

	// Uniform over the disc: the square root keeps the rockets from bunching in the middle.
	const float ScatterAngle = FMath::FRandRange(0.0f, UE_TWO_PI);
	const float ScatterDistance = ScatterRadius * FMath::Sqrt(FMath::FRand());
	TargetLocation.X += ScatterDistance * FMath::Cos(ScatterAngle);
	TargetLocation.Y += ScatterDistance * FMath::Sin(ScatterAngle);
	return TargetLocation;
}

FWeaponData URailRocketWeaponState::GetShellAdjustedWeaponData() const
{
	const bool bIsAPShell = (WeaponData.ShellType == EWeaponShellType::Shell_AP)
		|| (WeaponData.ShellType == EWeaponShellType::Shell_APHE)
		|| (WeaponData.ShellType == EWeaponShellType::Shell_Railgun);
	const bool bIsFireShell = WeaponData.ShellType == EWeaponShellType::Shell_Fire;
	return (not bIsAPShell && not bIsFireShell) ? GLOBAL_GetWeaponDataForShellType(WeaponData) : WeaponData;
}

void URailRocketWeaponState::FireRailRocketWithShellAdjustedStats(const FWeaponData& ShellAdjustedData,
                                                                  AProjectile* Projectile,
                                                                  const FRocketLaunchSocketData& LaunchData,
                                                                  const FVector& TargetLocation)
{
	if (FRTSNetRole::BlockClientFire(World))
	{
		return;
	}
	constexpr float PenFluxFactorHigh = 1 + DeveloperSettings::GameBalance::Weapons::ArmorPenFluxPercentage / 100;
	constexpr float PenFluxFactorLow = 1 - DeveloperSettings::GameBalance::Weapons::ArmorPenFluxPercentage / 100;
#if RTS_WITH_MAP_TESTS
	if (FRTSNetRole::GetIsConnectedClient(World))
	{
#if RTS_WITH_MAP_TESTS
		FRTSNetSmokeFight::Counter(TEXT("gameplay_rolls"), 1);
#endif
	}
#endif
	const float PenAdjustedWithGameFlux = FMath::RandRange(ShellAdjustedData.ArmorPen * PenFluxFactorLow,
	                                                       ShellAdjustedData.ArmorPen * PenFluxFactorHigh);
	const float PenMaxRangeAdjustedWithGameFlux = FMath::RandRange(
		ShellAdjustedData.ArmorPenMaxRange * PenFluxFactorLow,
		ShellAdjustedData.ArmorPenMaxRange * PenFluxFactorHigh);

	FProjectileVfxSettings ProjectileVfxSettings;
	ProjectileVfxSettings.ShellType = ShellAdjustedData.ShellType;
	ProjectileVfxSettings.WeaponCaliber = ShellAdjustedData.WeaponCalibre;
	ProjectileVfxSettings.ProjectileNiagaraSystem = GetProjectileNiagaraSystem();

	// The rocket starts pointing along its rail; the projectile solves the arc from the rail exit.
	const FVector RailForward = LaunchData.ForwardVector.IsNearlyZero()
		                            ? (TargetLocation - LaunchData.LaunchLocation).GetSafeNormal()
		                            : LaunchData.ForwardVector.GetSafeNormal();
	Projectile->SetupProjectileForNewLaunch(this, WeaponData.DamageType, ShellAdjustedData.Range,
	                                        ShellAdjustedData.BaseDamage, PenAdjustedWithGameFlux,
	                                        PenMaxRangeAdjustedWithGameFlux,
	                                        ShellAdjustedData.ShrapnelParticles, ShellAdjustedData.ShrapnelRange,
	                                        ShellAdjustedData.ShrapnelDamage, ShellAdjustedData.ShrapnelPen,
	                                        OwningPlayer, M_WeaponVfx.SurfaceImpactEffects, M_WeaponVfx.BounceEffect,
	                                        M_WeaponVfx.BounceSound, M_WeaponVfx.ImpactScale, M_WeaponVfx.BounceScale,
	                                        ShellAdjustedData.ProjectileMovementSpeed, LaunchData.LaunchLocation,
	                                        RailForward.Rotation(), M_WeaponVfx.ImpactAttenuation,
	                                        M_WeaponVfx.ImpactConcurrency, ProjectileVfxSettings, WeaponData.ShellType,
	                                        BuildValidIgnoredActorArray(), ShellAdjustedData.WeaponCalibre);
	Projectile->SetupRailRocketLaunch(
		LaunchData.LaunchLocation,
		RailForward,
		TargetLocation,
		ShellAdjustedData.ProjectileMovementSpeed,
		M_RailRocketSettings);
	if (FRTSNetRole::GetIsNetworkedMatch(World))
	{
		Projectile->NetNoteLaunch(ERTSNetShellKind::RailRocket);
	}

	if (M_RocketSettings.RocketMesh)
	{
		Projectile->SetupAttachedRocketMesh(M_RocketSettings.RocketMesh);
	}
}

void UVerticalRocketWeaponState::InitVerticalRocketWeapon(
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
	const float NewBurstCooldown,
	const int32 NewSingleBurstAmountMaxBurstAmount,
	const int32 NewMinBurstAmount,
	const bool bNewCreateShellCasingOnEveryRandomBurst)
{
	M_VerticalRocketSettings = NewVerticalRocketSettings;
	M_LaunchSocketNames = NewVerticalRocketSettings.FireSocketNames;
	M_NextRocketSocketIndex = 0;

	InitProjectileWeapon(
		NewOwningPlayer,
		NewWeaponIndex,
		NewWeaponName,
		NewWeaponBurstMode,
		NewWeaponOwner,
		NewMeshComponent,
		NewFireSocketName,
		NewWorld,
		ProjectileNiagaraSystem,
		NewWeaponVFX,
		NewWeaponShellCase,
		NewBurstCooldown,
		NewSingleBurstAmountMaxBurstAmount,
		NewMinBurstAmount,
		bNewCreateShellCasingOnEveryRandomBurst);

	if (M_VerticalRocketSettings.bSetupWithAttachedRocketsMesh)
	{
		CollectLaunchSocketsFromAttachedRocketMesh();
		if (SetupAttachedRocketInstances())
		{
			WeaponData.MagCapacity = M_SocketToInstanceIndex.Num();
			ForceInstantReload();
		}
	}
}

void UVerticalRocketWeaponState::FireWeaponSystem()
{
	if (FRTSNetRole::BlockClientFire(World))
	{
		return;
	}
	if (not WeaponOwner)
	{
		return;
	}

	FireProjectile(WeaponOwner->GetTargetLocation(WeaponIndex));
}

void UVerticalRocketWeaponState::CreateLaunchVfx(
	const FVector& /*LaunchLocation*/,
	const FVector& /*ForwardVector*/,
	const bool bCreateShellCase)
{
	if (not IsValid(MeshComponent) || not World)
	{
		return;
	}

	const FVerticalRocketLaunchSocketData LaunchData = GetVerticalRocketLaunchSocketData(bM_NetClient);
	RTS_TRACE_MUZZLE(this);
	if (M_WeaponVfx.LaunchSound && ConsumeLaunchSoundForShot())
	{
		UFarLaunchAudioSubsystem::PlayLaunchSoundAtLocation(World, M_WeaponVfx.LaunchSound, LaunchData.LaunchLocation,
		                                                     M_WeaponVfx.LaunchAttenuation, M_WeaponVfx.LaunchConcurrency,
		                                                     WeaponData.WeaponCalibre);
	}

	CreateLaunchAndSmokeVfx(LaunchData.SocketName, LaunchData.ForwardVector.Rotation(), LaunchData.LaunchLocation);
	if (bCreateShellCase)
	{
		WeaponShellCase.SpawnShellCase();
	}
}

void UVerticalRocketWeaponState::OnReloadFinished_PostReload()
{
	UnhideAllAttachedRocketInstances();
}

void UVerticalRocketWeaponState::CollectLaunchSocketsFromAttachedRocketMesh()
{
	M_LaunchSocketNames.Reset();

	const FString SocketNameFilter = M_VerticalRocketSettings.AttachedRocketsSocketNameFilter.ToString();
	if (SocketNameFilter.IsEmpty())
	{
		RTSFunctionLibrary::ReportError(
			"UVerticalRocketWeaponState requires AttachedRocketsSocketNameFilter when bSetupWithAttachedRocketsMesh is enabled.");
		return;
	}

	if (MeshComponent)
	{
		const TArray<FName> MeshSocketNames = MeshComponent->GetAllSocketNames();
		for (const FName& SocketName : MeshSocketNames)
		{
			if (SocketName.ToString().Contains(SocketNameFilter))
			{
				M_LaunchSocketNames.Add(SocketName);
			}
		}
	}

	if (not M_LaunchSocketNames.IsEmpty())
	{
		return;
	}

	if (not GetIsValidRocketsToSpawnBaseMeshComponent())
	{
		RTSFunctionLibrary::ReportError(
			"UVerticalRocketWeaponState failed to find launch sockets on MeshComponent and has no RocketsToSpawnBaseMeshComponent fallback.");
		return;
	}

	const TArray<FName> FallbackSocketNames = M_VerticalRocketSettings.RocketsToSpawnBaseMeshComponent->
	                                                                   GetAllSocketNames();
	for (const FName& SocketName : FallbackSocketNames)
	{
		if (SocketName.ToString().Contains(SocketNameFilter))
		{
			M_LaunchSocketNames.Add(SocketName);
		}
	}

	if (M_LaunchSocketNames.IsEmpty())
	{
		RTSFunctionLibrary::ReportError(
			"UVerticalRocketWeaponState could not resolve any launch sockets for attached rockets setup.");
	}
}

bool UVerticalRocketWeaponState::SetupAttachedRocketInstances()
{
	if (not IsValid(MeshComponent) || not IsValid(MeshComponent->GetOwner()))
	{
		RTSFunctionLibrary::ReportError(
			"UVerticalRocketWeaponState requires a valid MeshComponent owner to create attached rocket instances.");
		return false;
	}

	if (not M_VerticalRocketSettings.RocketMesh)
	{
		RTSFunctionLibrary::ReportError(
			"UVerticalRocketWeaponState requires RocketMesh to spawn attached rocket instances.");
		return false;
	}

	if (M_LaunchSocketNames.IsEmpty())
	{
		RTSFunctionLibrary::ReportError(
			"UVerticalRocketWeaponState could not find any launch sockets for attached rocket setup.");
		return false;
	}

	M_AttachedRocketInstances = NewObject<URTSHidableInstancedStaticMeshComponent>(
		MeshComponent->GetOwner(),
		TEXT("VerticalRocketWeaponAttachedInstances"));
	if (not GetIsValidAttachedRocketInstances())
	{
		return false;
	}

	M_AttachedRocketInstances->AttachToComponent(MeshComponent, FAttachmentTransformRules::KeepRelativeTransform);
	M_AttachedRocketInstances->SetRelativeTransform(FTransform::Identity);
	M_AttachedRocketInstances->RegisterComponent();
	M_AttachedRocketInstances->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	M_AttachedRocketInstances->SetStaticMesh(M_VerticalRocketSettings.RocketMesh);
	if (FRTSNetRole::GetIsNetworkedMatch(World))
	{
		M_AttachedRocketInstances->ComponentTags.Add(M_LaunchSocketNames[0]);
	}
	if (bM_NetClient)
	{
		M_AttachedRocketInstances->SetGenerateOverlapEvents(false);
		M_AttachedRocketInstances->SetCanEverAffectNavigation(false);
	}

	M_SocketToInstanceIndex.Reset();
	for (const FName& SocketName : M_LaunchSocketNames)
	{
		if (not MeshComponent->DoesSocketExist(SocketName))
		{
			continue;
		}

		const FTransform SocketRelativeTransform = MeshComponent->GetSocketTransform(SocketName, RTS_Component);
		FTransform RocketInstanceTransform = SocketRelativeTransform;
		const FVector RocketInstanceLocation = SocketRelativeTransform.TransformPosition(
			M_VerticalRocketSettings.LocalSocketAttachOffset);
		RocketInstanceTransform.SetLocation(RocketInstanceLocation);
		RocketInstanceTransform.SetScale3D(M_VerticalRocketSettings.RocketScale);

		const int32 InstanceIndex = M_AttachedRocketInstances->AddInstance(RocketInstanceTransform, false);
		if (InstanceIndex != INDEX_NONE)
		{
			M_SocketToInstanceIndex.Add(SocketName, InstanceIndex);
		}
	}

	RTSRackReplay::WeaponReady(*this);
	return not M_SocketToInstanceIndex.IsEmpty();
}

bool UVerticalRocketWeaponState::GetIsValidRocketsToSpawnBaseMeshComponent() const
{
	if (M_VerticalRocketSettings.RocketsToSpawnBaseMeshComponent.IsValid())
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this,
		"M_VerticalRocketSettings.RocketsToSpawnBaseMeshComponent",
		"GetIsValidRocketsToSpawnBaseMeshComponent",
		this);

	return false;
}

UVerticalRocketWeaponState::FVerticalRocketLaunchSocketData
UVerticalRocketWeaponState::GetVerticalRocketLaunchSocketData(
	const bool bAdvanceSocketIndex)
{
	FVerticalRocketLaunchSocketData LaunchData;
	if (not IsValid(MeshComponent))
	{
		return LaunchData;
	}

	const bool bHasSocketOverrides = not M_LaunchSocketNames.IsEmpty();
	const int32 SocketCount = M_LaunchSocketNames.Num();
	const int32 SelectedSocketIndex = bHasSocketOverrides
		                                  ? FMath::Clamp(M_NextRocketSocketIndex, 0, SocketCount - 1)
		                                  : 0;
	const FName SelectedSocketName = bHasSocketOverrides ? M_LaunchSocketNames[SelectedSocketIndex] : FireSocketName;

	if (bHasSocketOverrides && bAdvanceSocketIndex)
	{
		M_NextRocketSocketIndex = (SelectedSocketIndex + 1) % SocketCount;
	}

	LaunchData.SocketName = SelectedSocketName.IsNone() ? FireSocketName : SelectedSocketName;
	const FQuat SocketRotation = MeshComponent->GetSocketQuaternion(LaunchData.SocketName);
	LaunchData.LaunchLocation = MeshComponent->GetSocketLocation(LaunchData.SocketName);
	LaunchData.ForwardVector = SocketRotation.GetForwardVector();
	if (const int32* HiddenRocketIndex = M_SocketToInstanceIndex.Find(LaunchData.SocketName))
	{
		LaunchData.HiddenInstanceIndex = *HiddenRocketIndex;
	}

	return LaunchData;
}

void UVerticalRocketWeaponState::FireProjectile(const FVector& TargetLocationRaw)
{
	if (FRTSNetRole::BlockClientFire(World))
	{
		return;
	}
	ASmallArmsProjectileManager* ProjectileManager = GetProjectileManager();
	if (not ProjectileManager)
	{
		return;
	}

	const FVerticalRocketLaunchSocketData LaunchData = GetVerticalRocketLaunchSocketData(true);

	FVector TargetLocation = FRTSWeaponHelpers::ApplyAccuracyDeviationForArchWeapon(
		TargetLocationRaw,
		WeaponData.Accuracy);
	TargetLocation.Z = TargetLocationRaw.Z;
	FVector LaunchDirection = (TargetLocation - LaunchData.LaunchLocation).GetSafeNormal();
	if (LaunchDirection.IsNearlyZero())
	{
		LaunchDirection = LaunchData.ForwardVector.GetSafeNormal();
	}
	const FRotator LaunchRotation = LaunchDirection.Rotation();

	AProjectile* SpawnedProjectile = ProjectileManager->GetDormantTankProjectile();
	if (not IsValid(SpawnedProjectile))
	{
		ReportErrorForWeapon("VERTICAL ROCKET PROJECTILE weapon failed to get dormant projectile from pool manager.");
		return;
	}

	if (GetIsValidAttachedRocketInstances() && LaunchData.HiddenInstanceIndex != INDEX_NONE)
	{
		M_AttachedRocketInstances->SetInstanceHidden(LaunchData.HiddenInstanceIndex, true);
		RTSRackReplay::WeaponChanged(*this);
	}

	const bool bIsAPShell = (WeaponData.ShellType == EWeaponShellType::Shell_AP) || (WeaponData.ShellType ==
		EWeaponShellType::Shell_APHE) || (WeaponData.ShellType == EWeaponShellType::Shell_Railgun);
	const bool bIsFireShell = (WeaponData.ShellType == EWeaponShellType::Shell_Fire);
	if (not bIsAPShell && not bIsFireShell)
	{
		const FWeaponData ShellAdjustedData = GLOBAL_GetWeaponDataForShellType(WeaponData);
		FireProjectileWithShellAdjustedStats(ShellAdjustedData, SpawnedProjectile, LaunchData, TargetLocation);
		return;
	}

	FireProjectileWithShellAdjustedStats(WeaponData, SpawnedProjectile, LaunchData, TargetLocation);
}

void UVerticalRocketWeaponState::UnhideAllAttachedRocketInstances() const
{
	if (bM_NetClient)
	{
		return;
	}
	if (not GetIsValidAttachedRocketInstances())
	{
		return;
	}

	for (const TPair<FName, int32>& EachSocketToInstance : M_SocketToInstanceIndex)
	{
		// Rockets not fired yet are still shown.
		if (M_AttachedRocketInstances->GetIsInstanceHidden(EachSocketToInstance.Value))
		{
			M_AttachedRocketInstances->SetInstanceHidden(EachSocketToInstance.Value, false);
		}
	}
	RTSRackReplay::WeaponChanged(*this);
}

bool UVerticalRocketWeaponState::GetIsValidAttachedRocketInstances() const
{
	if (IsValid(M_AttachedRocketInstances))
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this,
		"M_AttachedRocketInstances",
		"GetIsValidAttachedRocketInstances",
		this);
	return false;
}

void UVerticalRocketWeaponState::FireProjectileWithShellAdjustedStats(const FWeaponData& ShellAdjustedData,
                                                                      AProjectile* Projectile,
                                                                      const FVerticalRocketLaunchSocketData& LaunchData,
                                                                      const FVector& TargetLocation)
{
	if (FRTSNetRole::BlockClientFire(World))
	{
		return;
	}
	const float PenFluxFactorHigh = 1 + DeveloperSettings::GameBalance::Weapons::ArmorPenFluxPercentage / 100;
	const float PenFluxFactorLow = 1 - DeveloperSettings::GameBalance::Weapons::ArmorPenFluxPercentage / 100;
#if RTS_WITH_MAP_TESTS
	if (FRTSNetRole::GetIsConnectedClient(World))
	{
#if RTS_WITH_MAP_TESTS
		FRTSNetSmokeFight::Counter(TEXT("gameplay_rolls"), 1);
#endif
	}
#endif
	const float PenAdjustedWithGameFlux = FMath::RandRange(ShellAdjustedData.ArmorPen * PenFluxFactorLow,
	                                                       ShellAdjustedData.ArmorPen * PenFluxFactorHigh);
	const float PenMaxRangeAdjustedWithGameFlux = FMath::RandRange(
		ShellAdjustedData.ArmorPenMaxRange * PenFluxFactorLow,
		ShellAdjustedData.ArmorPenMaxRange * PenFluxFactorHigh);

	FProjectileVfxSettings ProjectileVfxSettings;
	ProjectileVfxSettings.ShellType = ShellAdjustedData.ShellType;
	ProjectileVfxSettings.WeaponCaliber = ShellAdjustedData.WeaponCalibre;
	ProjectileVfxSettings.ProjectileNiagaraSystem = GetProjectileNiagaraSystem();

	const float ApexOffsetMin = FMath::Min(M_VerticalRocketSettings.ApexZOffsetMin,
	                                       M_VerticalRocketSettings.ApexZOffsetMax);
	const float ApexOffsetMax = FMath::Max(M_VerticalRocketSettings.ApexZOffsetMin,
	                                       M_VerticalRocketSettings.ApexZOffsetMax);
	const float RandomApexOffset = FMath::RandRange(ApexOffsetMin, ApexOffsetMax);
	const float RandomAngleMin = FMath::Min(M_VerticalRocketSettings.RandomAngleOffsetMin,
	                                        M_VerticalRocketSettings.RandomAngleOffsetMax);
	const float RandomAngleMax = FMath::Max(M_VerticalRocketSettings.RandomAngleOffsetMin,
	                                        M_VerticalRocketSettings.RandomAngleOffsetMax);
	const float ApexConeAngle = FMath::RandRange(RandomAngleMin, RandomAngleMax);
	const float ApexConeRadians = FMath::DegreesToRadians(ApexConeAngle);
	const float HorizontalApexOffsetDistance = FMath::Tan(ApexConeRadians) * RandomApexOffset;
	FVector HorizontalDirection = FVector::ForwardVector;
	if (not LaunchData.ForwardVector.GetSafeNormal2D().IsNearlyZero())
	{
		HorizontalDirection = LaunchData.ForwardVector.GetSafeNormal2D();
	}
	const float HorizontalRotationYaw = FMath::RandRange(0.0f, 360.0f);
	HorizontalDirection = FRotator(0.0f, HorizontalRotationYaw, 0.0f).RotateVector(HorizontalDirection);
	const FVector ApexLocation = LaunchData.LaunchLocation
		+ FVector(0.0f, 0.0f, RandomApexOffset)
		+ HorizontalDirection * HorizontalApexOffsetDistance;

	const FRotator LaunchRotation = (ApexLocation - LaunchData.LaunchLocation).Rotation();
	Projectile->SetupProjectileForNewLaunch(this, WeaponData.DamageType, ShellAdjustedData.Range,
	                                        ShellAdjustedData.BaseDamage, PenAdjustedWithGameFlux,
	                                        PenMaxRangeAdjustedWithGameFlux,
	                                        ShellAdjustedData.ShrapnelParticles, ShellAdjustedData.ShrapnelRange,
	                                        ShellAdjustedData.ShrapnelDamage,
	                                        ShellAdjustedData.ShrapnelPen, OwningPlayer,
	                                        M_WeaponVfx.SurfaceImpactEffects, M_WeaponVfx.BounceEffect,
	                                        M_WeaponVfx.BounceSound,
	                                        M_WeaponVfx.ImpactScale,
	                                        M_WeaponVfx.BounceScale,
	                                        ShellAdjustedData.ProjectileMovementSpeed,
	                                        LaunchData.LaunchLocation, LaunchRotation,
	                                        M_WeaponVfx.ImpactAttenuation,
	                                        M_WeaponVfx.ImpactConcurrency, ProjectileVfxSettings, WeaponData.ShellType,
	                                        BuildValidIgnoredActorArray(),
	                                        ShellAdjustedData.WeaponCalibre);

	Projectile->SetupVerticalRocketLaunch(
		LaunchData.LaunchLocation,
		ApexLocation,
		TargetLocation,
		ShellAdjustedData.ProjectileMovementSpeed,
		M_VerticalRocketSettings);
	if (FRTSNetRole::GetIsNetworkedMatch(World))
	{
		Projectile->NetNoteLaunch(ERTSNetShellKind::Vertical);
	}

	if (M_VerticalRocketSettings.RocketMesh)
	{
		Projectile->SetupAttachedRocketMesh(M_VerticalRocketSettings.RocketMesh);
	}
}
