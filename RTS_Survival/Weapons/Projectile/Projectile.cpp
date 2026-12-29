// Copyright (C) 2020-2025 Bas Blokzijl - All rights reserved.
#include "RTS_Survival/Environment/DestructableEnvActor/ClimbableRuin/ClimbableRuinSubsystem.h"
#include "RTS_Survival/Weapons/Projectile/Projectile.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathGrowthSubsystem.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetLaunchTrace.h"
#include "LandscapeProxy.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/Weapons/Net/WeaponPlayers.h"
#include "RTS_Survival/Audio/FarLaunch/FarLaunchAudioSubsystem.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Components/AudioComponent.h"
#include "Kismet/GameplayStatics.h"
#include "RTS_Survival/Environment/ImpactDecals/LandscapeImpactDecalSubsystem.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Physics/FRTS_PhysicsHelper.h"
#include "RTS_Survival/Physics/RTSSurfaceSubtypes.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/ArmorCalculation.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/VehicleModules/VehicleModuleDamageEvent.h"
#include "RTS_Survival/RTSComponents/ShieldComponent/ShieldComponent.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Weapons/SmallArmsProjectileManager/SmallArmsProjectileManager.h"
#include "RTS_Survival/Behaviours/BehaviourComp.h"
#include "RTS_Survival/Behaviours/Derived/Damage/MoltenMetalBehaviour.h"
#include "RTS_Survival/Behaviours/Derived/Damage/RadixiteDamageBehaviour.h"
#include "RTS_Survival/Units/Tanks/ElectricArmor/ElectricArmorComponent.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundConcurrency.h"
#include "Sound/SoundCue.h"
#include "UObject/StrongObjectPtr.h"
#include "Trace/Trace.h"
#include "DrawDebugHelpers.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "NiagaraSystem.h"
#include "RTS_Survival/Behaviours/Derived/BehaviourVehicleStunned/BehVehicleStunned.h"
#include "RTS_Survival/GameUI/Pooled_AnimatedVerticalText/Pooling/WorldSubSystem/AnimatedTextWorldSubsystem.h"
#include "RTS_Survival/Weapons/SmallArmsProjectileManager/TankShellTrail/TankShellTrailBatcher.h"
#include "RTS_Survival/Weapons/InfantryWeapon/InfantryWeaponMaster.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Utils/AOE/FRTS_AOE.h"
#include "RTS_Survival/Weapons/Projectile/HEShellKnockdown/HEShellKnockdown.h"
#include "RTS_Survival/Buildings/FieldTrench/RTSFieldTrench.h"
#include "RTS_Survival/Buildings/FieldTrench/ShellProtection/FieldTrenchEarthBank.h"
#include "RTS_Survival/Buildings/FieldTrench/ShellProtection/FieldTrenchShellProtectionSettings.h"
#include "RTS_Survival/Weapons/Projectile/ArcObstacleClearance/ArcObstacleClearance.h"
#include "RTS_Survival/Utils/CollisionSetup/RTSPlayerCollision.h"
#include "RTS_Survival/Utils/RTSMapTests/DamageHooks/DamageMapTestHooks.h"
#include "RTS_Survival/Utils/RTSRichTextConverters/FRTSRichTextConverter.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Game/GameState/CPPGameState.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Subsystems/CameraShakeSubsystem/RTSCameraShakeSubsystem.h"
#include "RTS_Survival/Subsystems/FireSubsystem/RTSFireSubsystem.h"
#include "RTS_Survival/Utils/RTSBlueprintFunctionLibrary.h"
#include "RTS_Survival/Weapons/Projectile/Tests/ProjectileMapTestHooks.h"
#include "RTS_Survival/Environment/DestructableEnvActor/WallChunkDamage/WallHoleDamageComponent.h"
DEFINE_LOG_CATEGORY_STATIC(LogProjectileWallPass, Log, All);
// --- local helpers (file-scope) ------------------------------------------------
namespace ProjectileFilePrivate
{
	// Game-thread serial giving every projectile launch a unique identity for vehicle module rolls.
	uint32 GProjectileModuleShotSerial = 0;
	constexpr float MinCurvatureVelocityMultiplier = 0.25f;
	constexpr float MaxCurvatureVelocityMultiplier = 4.0f;
	constexpr float RocketSwingStrengthMin = 1.0f;
	constexpr float RocketSwingStrengthMax = 100.0f;
	constexpr float RocketSwingCurveDistanceMinPercent = 0.2f;
	constexpr float RocketSwingCurveDistanceMaxPercent = 0.65f;
	constexpr float RocketSwingMinStraightPercent = 0.15f;
	constexpr float RocketSwingMinSpeedMultiplier = 0.1f;
	constexpr float RocketSwingMinCurveDistance = 50.0f;
	// Floor for the rail rocket's rail-speed and arc-speed-cap multipliers, so a zero setting cannot stall the rocket.
	constexpr float RailRocketMinSpeedMultiplier = 0.05f;
	// Shells through walls (WallChunkDamage.md "Shells through walls"): what is left after punching through concrete.
	namespace WallPassThroughConstants
	{
		constexpr float ArmorPenCarryOver = 0.75f;
		constexpr float DamageCarryOver = 0.85f;
	}
	namespace RadixiteDamageConstants
	{
		constexpr float MinCalibreMm = 20.f;
		constexpr float MaxCalibreMm = 160.f;
		constexpr float MinDurationSeconds = 5.f;
		constexpr float MaxDurationSeconds = 15.f;
	}
	struct FArcedLaunchSolution
	{
		FVector LaunchLocation = FVector::ZeroVector;
		FVector TargetLocation = FVector::ZeroVector;
		FVector ApexLocation = FVector::ZeroVector;
		FVector LaunchVelocity = FVector::ZeroVector;
		float TimeToTarget = 0.0f;
	};
	struct FRocketSwingLaunchSolution
	{
		FVector CurveDirection = FVector::ZeroVector;
		FVector CurveEndLocation = FVector::ZeroVector;
		float CurveSpeed = 0.0f;
		float StraightSpeed = 0.0f;
		float CurveTime = 0.0f;
		float StraightTime = 0.0f;
		bool bUseStraightOnly = false;
	};
	// Builds a rotation whose +Z points outward along the impact normal.
	inline FRotator MakeImpactOutwardRotationZ(const FHitResult& Hit)
	{
		const FVector N = Hit.ImpactNormal.GetSafeNormal();
		return FRotationMatrix::MakeFromZ(N).Rotator();
	}
	inline void PlayNiagaraAt(
		UWorld* World,
		UNiagaraSystem* Vfx,
		const FVector& Location,
		const FRotator& Rotation,
		const FVector& Scale)
	{
		if (World && Vfx)
		{
			UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, Vfx, Location, Rotation, Scale);
		}
	}
	inline void PlaySoundAt(
		UWorld* World,
		USoundBase* Sound,
		const FVector& Location,
		const FRotator& Rotation,
		USoundAttenuation* Attenuation,
		USoundConcurrency* Concurrency)
	{
		if (World && Sound)
		{
			UGameplayStatics::PlaySoundAtLocation(World, Sound, Location, Rotation, 1.f, 1.f, 0.f,
			                                      Attenuation, Concurrency);
		}
	}
	inline const FRTSSurfaceImpactData* FindImpactData(
		const TMap<ERTSSurfaceType, FRTSSurfaceImpactData>& Map,
		ERTSSurfaceType Surface)
	{
		return Map.Contains(Surface) ? &Map.FindChecked(Surface) : nullptr;
	}
	inline void ReportMissingSurface(const AProjectile* Self, ERTSSurfaceType Surface)
	{
		const FString SurfaceString = FRTS_PhysicsHelper::GetSurfaceTypeString(Surface);
		RTSFunctionLibrary::ReportError(
			"The impact vfx for projectile: " + (Self ? Self->GetName() : TEXT("<null>")) +
			" does not contain a surface: " + SurfaceString + " in the impact vfx map.");
	}
	inline FVector CalculateApexLocation(const FVector& LaunchLocation,
	                                     const FVector& HorizontalDirection,
	                                     const float HorizontalSpeed,
	                                     const float InitialVerticalVelocity,
	                                     const float Gravity)
	{
		const float TimeToApex = InitialVerticalVelocity / Gravity;
		const FVector HorizontalDisplacement = HorizontalDirection * HorizontalSpeed * TimeToApex;
		const float VerticalDisplacement = (InitialVerticalVelocity * TimeToApex) - (0.5f * Gravity * TimeToApex *
			TimeToApex);
		return LaunchLocation + HorizontalDisplacement + FVector(0.0f, 0.0f, VerticalDisplacement);
	}
	inline void DebugDrawArcedLaunch(const AProjectile* Projectile, const FArcedLaunchSolution& Solution)
	{
		if constexpr (DeveloperSettings::Debugging::GArchProjectile_Compile_DebugSymbols)
		{
			if (const UWorld* World = Projectile ? Projectile->GetWorld() : nullptr)
			{
				DrawDebugString(World, Solution.TargetLocation, TEXT("Arc Target"), nullptr, FColor::Green, 2.0f, false,
				                1.5f);
				DrawDebugString(World, Solution.ApexLocation, TEXT("Arc Apex"), nullptr, FColor::Yellow, 2.0f, false,
				                1.5f);
				DrawDebugLine(World, Solution.LaunchLocation, Solution.ApexLocation, FColor::Yellow, false, 2.0f, 0,
				              1.5f);
				DrawDebugLine(World, Solution.ApexLocation, Solution.TargetLocation, FColor::Green, false, 2.0f, 0,
				              1.5f);
			}
		}
	}
	inline bool BuildRocketSwingLaunchSolution(const FVector& LaunchLocation,
	                                           const FVector& TargetLocation,
	                                           const float ProjectileSpeed,
	                                           const FRocketWeaponSettings& RocketSettings,
	                                           FRocketSwingLaunchSolution& OutSolution)
	{
		const FVector LaunchToTarget = TargetLocation - LaunchLocation;
		const float DistanceToTarget = LaunchToTarget.Size();
		if (DistanceToTarget <= KINDA_SMALL_NUMBER)
		{
			return false;
		}
		const float SafeProjectileSpeed = FMath::Max(ProjectileSpeed, KINDA_SMALL_NUMBER);
		OutSolution.CurveSpeed = SafeProjectileSpeed * FMath::Max(RocketSettings.InCurveSpeedMlt,
		                                                          RocketSwingMinSpeedMultiplier);
		OutSolution.StraightSpeed = SafeProjectileSpeed * FMath::Max(RocketSettings.StraightSpeedMlt,
		                                                             RocketSwingMinSpeedMultiplier);
		const float StrengthClamped = FMath::Clamp(RocketSettings.RandomSwingStrength, RocketSwingStrengthMin,
		                                           RocketSwingStrengthMax);
		const float StrengthAlpha = (StrengthClamped - RocketSwingStrengthMin) /
			(RocketSwingStrengthMax - RocketSwingStrengthMin);
		const float CurveDistancePercent = FMath::Lerp(RocketSwingCurveDistanceMinPercent,
		                                               RocketSwingCurveDistanceMaxPercent,
		                                               StrengthAlpha);
		const float MaxCurveDistance = DistanceToTarget * (1.0f - RocketSwingMinStraightPercent);
		const FVector BaseDirection = LaunchToTarget.GetSafeNormal();
		if (MaxCurveDistance <= RocketSwingMinCurveDistance)
		{
			OutSolution.bUseStraightOnly = true;
			OutSolution.CurveDirection = BaseDirection;
			OutSolution.CurveEndLocation = LaunchLocation;
			OutSolution.StraightTime = DistanceToTarget / OutSolution.StraightSpeed;
			return true;
		}
		const float CurveDistance = FMath::Clamp(DistanceToTarget * CurveDistancePercent,
		                                         RocketSwingMinCurveDistance,
		                                         MaxCurveDistance);
		const float SwingYawMin = FMath::Min(RocketSettings.RandomSwingYawDeviationMin,
		                                     RocketSettings.RandomSwingYawDeviationMax);
		const float SwingYawMax = FMath::Max(RocketSettings.RandomSwingYawDeviationMin,
		                                     RocketSettings.RandomSwingYawDeviationMax);
		const float SwingYawDeviation = FMath::RandRange(SwingYawMin, SwingYawMax);
		const float SwingYawSigned = FMath::RandBool() ? SwingYawDeviation : -SwingYawDeviation;
		OutSolution.CurveDirection = FRotator(0.0f, SwingYawSigned, 0.0f).RotateVector(BaseDirection);
		if (OutSolution.CurveDirection.IsNearlyZero())
		{
			OutSolution.CurveDirection = BaseDirection;
		}
		OutSolution.CurveEndLocation = LaunchLocation + (OutSolution.CurveDirection * CurveDistance);
		const float StraightDistance = FVector::Distance(OutSolution.CurveEndLocation, TargetLocation);
		OutSolution.CurveTime = CurveDistance / OutSolution.CurveSpeed;
		OutSolution.StraightTime = StraightDistance / OutSolution.StraightSpeed;
		return true;
	}
} // namespace
AProjectile::AProjectile(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer), M_ProjectileOwner(nullptr), M_ProjectileSpawn(), M_ProjectileMovement(nullptr),
	  M_TraceChannel()
{
	PrimaryActorTick.bCanEverTick = false;
	PrimaryActorTick.bStartWithTickEnabled = false;
}
void AProjectile::OverwriteGravityScale(const float NewGravityScale) const
{
	if (not M_ProjectileMovement)
	{
		return;
	}
	M_ProjectileMovement->ProjectileGravityScale = NewGravityScale;
}
void AProjectile::OnCreatedInPoolSetDormant()
{
	// Is this enough for the projectile to stay alive and hidden in game till it needs to be used?
	OnProjectileDormant();
}
void AProjectile::InitProjectilePoolSettings(const TWeakObjectPtr<ASmallArmsProjectileManager> Manager,
                                             const int32 Index)
{
	if (not Manager.IsValid())
	{
		RTSFunctionLibrary::ReportError("Invalid projectile pool manager provided for tank projectile: " + GetName());
		return;
	}
	M_ProjectilePoolSettings.ProjectileManager = Manager;
	M_ProjectilePoolSettings.ProjectileIndex = Index;
}
void AProjectile::SetCameraShakeSubsystem(URTSCameraShakeSubsystem* CameraShakeSubsystem)
{
	M_CameraShakeSubsystem = CameraShakeSubsystem;
}
bool AProjectile::GetIsValidCameraShakeSubsystem() const
{
	if (M_CameraShakeSubsystem.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(
		this,
		"M_CameraShakeSubsystem",
		"GetIsValidCameraShakeSubsystem",
		this);
	return false;
}
void AProjectile::SetupProjectileForNewLaunch(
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
	const FRotator& LaunchRotation,
	USoundAttenuation* ImpactAttenuation,
	USoundConcurrency* ImpactConcurrency,
	const FProjectileVfxSettings& ProjectileVfxSettings,
	const EWeaponShellType ShellType, const TArray<AActor*>& ActorsToIgnore,
	const int32	WeaponCalibre,
	const bool bCanArmorOverPenetrate,
	const float PostPenArmorPenCarryOver,
	const float FloorArmorPenPercentageNeededAllowOverpen)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	M_ShellType = ShellType;
	M_ProjectileOwner = NewProjectileOwner;
	M_BrittleTargetDamageMlt = IsValid(NewProjectileOwner)
		                           ? NewProjectileOwner->GetRawWeaponData().BrittleTargetDamageMlt
		                           : 1.f;
	ResetGroundFireForLaunch(IsValid(NewProjectileOwner)
		                         ? NewProjectileOwner->GetRawWeaponData().GroundFire
		                         : FRTSGroundFireSettings());
	if (IsValid(NewProjectileOwner))
	{
		const FWeaponData& OwnerWeaponData = NewProjectileOwner->GetRawWeaponData();
		ResetRadixiteDotForLaunch(OwnerWeaponData.RadixiteDotTotalDamage, OwnerWeaponData.RadixiteDotDurationSeconds);
		ResetMoltenMetalForLaunch(OwnerWeaponData.MoltenMetal);
	}
	else
	{
		ResetRadixiteDotForLaunch(0.f, 0.f);
		ResetMoltenMetalForLaunch(FMoltenMetalSettings());
	}
	OnNewDamageType(DamageType);
	M_OwningPlayer = OwningPlayer;
	// NOTE: this cannot be applied on the weapon itself as it would provide misleading info to the player
	// (turret range is limited)
	if (bCanArmorOverPenetrate)
	{
		M_Range = Range * DeveloperSettings::GameBalance::Weapons::RailGun::RailGunProjectileRangeMlt;
	}
	else
	{
		M_Range = Range * DeveloperSettings::GameBalance::Weapons::Projectiles::DefaultProjectileRangeMlt;
	}
	// Shells fired at an aircraft must reach the anti-air engage range and fly faster to hit it.
	float LaunchSpeed = ProjectileSpeed;
	if (IsValid(NewProjectileOwner))
	{
		M_Range *= NewProjectileOwner->GetFlightRangeMltForCurrentTarget();
		LaunchSpeed *= NewProjectileOwner->GetProjectileSpeedMltForCurrentTarget();
	}
	M_FullDamage = Damage;
	M_ArmorPen = ArmorPen;
	M_ArmorPenAtMaxRange = ArmorPenMaxRange;
#if RTS_WITH_MAP_TESTS
	if (IsValid(NewProjectileOwner))
	{
		FProjectileMapTestHooks::ReportShellLaunched(this, NewProjectileOwner->GetWeaponOwnerObject(),
		                                             NewProjectileOwner->GetRawWeaponData().WeaponName);
	}
#endif
	bM_CanArmorOverPenetrate = bCanArmorOverPenetrate;
	bM_CanPunchThroughWalls = GetIsWallPunchingShell(ShellType);
	M_LaunchTargetActor = IsValid(NewProjectileOwner) ? NewProjectileOwner->GetCurrentTargetActor() : nullptr;
	M_PostPenArmorPenCarryOver = FMath::Clamp(PostPenArmorPenCarryOver, 0.0f, 1.0f);
	M_FloorArmorPenPercentageNeededAllowOverpen = FMath::Clamp(FloorArmorPenPercentageNeededAllowOverpen, 0.0f, 1.0f);
	M_ShrapnelParticles = ShrapnelParticles;
	M_ShrapnelRange = ShrapnelRange;
	M_ShrapnelDamage = ShrapnelDamage;
	M_ShrapnelArmorPen = ShrapnelArmorPen;
	M_ShrapnelVsInfantryMlt = IsValid(NewProjectileOwner)
		                          ? NewProjectileOwner->GetRawWeaponData().ShrapnelVsInfantryMlt
		                          : 1.f;
	// SetupCollision(OwningPlayer);
	M_ImpactVfx = ImpactSurfaceData;
	M_ImpactScale = ImpactScale;
	M_BounceSound = BounceSound;
	M_BounceVfx = BounceEffect;
	M_BounceScale = BounceScale;
	M_ImpactAttenuation = ImpactAttenuation;
	M_ImpactConcurrency = ImpactConcurrency;
	M_ActorsToIgnore.Empty();
	M_ActorsToIgnore = ActorsToIgnore;
	const UWorld* const World = GetWorld();
	const UClimbableRuinSubsystem* const Ruins = IsValid(World) ? World->GetSubsystem<UClimbableRuinSubsystem>() : nullptr;
	if (AActor* const OwnRuin = IsValid(Ruins) ? Ruins->FindRuinShotFrom(LaunchLocation, LaunchRotation.Vector()) : nullptr)
	{
		M_ActorsToIgnore.AddUnique(OwnRuin);
	}
	M_ComponentsToIgnore.Empty();
	M_WeaponCalibre = WeaponCalibre;
	M_ProjectileTraceRadius = 0.0f;
	OnRestartProjectile(LaunchLocation, LaunchRotation, LaunchSpeed);
	SetupNiagaraWithPrjVfxSettings(ProjectileVfxSettings);
	// Reset the amount of bounced allowed.
	M_MaxBounces = DeveloperSettings::GameBalance::Weapons::Projectiles::MaxBouncesPerProjectile;
	// Only notify on first bounce; reset as we have a new projectile fire.
	bM_AlreadyNotified = false;
	// Used to calculate armor pen at different ranges.
	M_ProjectileSpawn = GetActorLocation();
	SetupTraceChannel(OwningPlayer);
	StartFlightTimers(M_Range / LaunchSpeed);
}
void AProjectile::SetupBarrageProjectileForNewLaunch(
	const FWeaponData& WeaponData,
	const FWeaponVFX& WeaponVfx,
	const FProjectileVfxSettings& ProjectileVfxSettings,
	const FBarrageShellFlight& Flight,
	const int32 OwningPlayer,
	const TArray<AActor*>& ActorsToIgnore)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	// The ground hit must come from the trace (surface effects, AOE on the ground), which only runs every trace
	// interval; the timed burst is the fallback for a shell that missed the ground (a hole, a cliff edge).
	const float TimedExplosionMarginSeconds = 2.0f * DeveloperSettings::Optimization::ProjectileTraceInterval;
	const FRotator LaunchRotation = Flight.LaunchVelocity.Rotation();
	ApplyBarrageProjectileLaunchData(WeaponData, WeaponVfx, ActorsToIgnore, OwningPlayer);
	OnRestartProjectile(Flight.LaunchLocation, LaunchRotation, Flight.LaunchVelocity.Size());
	M_ProjectileSpawn = GetActorLocation();
	SetupNiagaraWithPrjVfxSettings(ProjectileVfxSettings);
	SetupTraceChannel(OwningPlayer);
	SpawnBarrageLaunchEffects(WeaponVfx, Flight.LaunchLocation, LaunchRotation);
	StartFlightTimers(Flight.FlightTimeSeconds + TimedExplosionMarginSeconds);
	if (not GetIsValidProjectileMovement())
	{
		return;
	}
	M_ProjectileMovement->ProjectileGravityScale = Flight.GravityScale;
	M_ProjectileMovement->Velocity = Flight.LaunchVelocity;
	M_ProjectileMovement->bRotationFollowsVelocity = true;
}
void AProjectile::ApplyBarrageProjectileLaunchData(
	const FWeaponData& WeaponData,
	const FWeaponVFX& WeaponVfx,
	const TArray<AActor*>& ActorsToIgnore,
	const int32 OwningPlayer)
{
	M_ShellType = WeaponData.ShellType;
	M_ProjectileOwner = nullptr;
	M_BrittleTargetDamageMlt = WeaponData.BrittleTargetDamageMlt;
	ResetGroundFireForLaunch(WeaponData.GroundFire);
	ResetRadixiteDotForLaunch(WeaponData.RadixiteDotTotalDamage, WeaponData.RadixiteDotDurationSeconds);
	ResetMoltenMetalForLaunch(WeaponData.MoltenMetal);
	OnNewDamageType(WeaponData.DamageType);
	M_OwningPlayer = OwningPlayer;
	M_Range = WeaponData.Range * DeveloperSettings::GameBalance::Weapons::Projectiles::DefaultProjectileRangeMlt;
	M_FullDamage = WeaponData.BaseDamage;
	M_ArmorPen = WeaponData.ArmorPen;
	M_ArmorPenAtMaxRange = WeaponData.ArmorPenMaxRange;
	bM_CanArmorOverPenetrate = false;
	// Barrage shells come down on their target; they only pass openings that are already there.
	bM_CanPunchThroughWalls = false;
	M_LaunchTargetActor = nullptr;
	M_PostPenArmorPenCarryOver = 0.0f;
	M_FloorArmorPenPercentageNeededAllowOverpen = 0.0f;
	M_ShrapnelParticles = WeaponData.ShrapnelParticles;
	M_ShrapnelRange = WeaponData.ShrapnelRange;
	M_ShrapnelDamage = WeaponData.ShrapnelDamage;
	M_ShrapnelArmorPen = WeaponData.ShrapnelPen;
	M_ShrapnelVsInfantryMlt = WeaponData.ShrapnelVsInfantryMlt;
	M_ImpactVfx = WeaponVfx.SurfaceImpactEffects;
	M_ImpactScale = WeaponVfx.ImpactScale;
	M_BounceSound = WeaponVfx.BounceSound;
	M_BounceVfx = WeaponVfx.BounceEffect;
	M_BounceScale = WeaponVfx.BounceScale;
	M_ImpactAttenuation = WeaponVfx.ImpactAttenuation;
	M_ImpactConcurrency = WeaponVfx.ImpactConcurrency;
	M_ActorsToIgnore = ActorsToIgnore;
	M_ComponentsToIgnore.Empty();
	M_WeaponCalibre = FMath::RoundToInt(WeaponData.WeaponCalibre);
	M_ProjectileTraceRadius = 0.0f;
	M_MaxBounces = DeveloperSettings::GameBalance::Weapons::Projectiles::MaxBouncesPerProjectile;
	bM_AlreadyNotified = false;
}
void AProjectile::SpawnBarrageLaunchEffects(
	const FWeaponVFX& WeaponVfx,
	const FVector& LaunchLocation,
	const FRotator& LaunchRotation) const
{
	RTS_TRACE_MUZZLE(this);
	if (IsValid(WeaponVfx.LaunchSound))
	{
		UFarLaunchAudioSubsystem::PlayLaunchSoundAtLocation(this, WeaponVfx.LaunchSound, LaunchLocation,
			WeaponVfx.LaunchAttenuation, WeaponVfx.LaunchConcurrency, static_cast<float>(M_WeaponCalibre));
	}
	if (not IsValid(WeaponVfx.LaunchEffectSettings.LaunchEffect))
	{
		return;
	}
	RTS_TRACE_REQUEST(WeaponVfx.LaunchEffectSettings.LaunchEffect);
	const auto* const LaunchComponent = UNiagaraFunctionLibrary::SpawnSystemAtLocation(
		this, WeaponVfx.LaunchEffectSettings.LaunchEffect, LaunchLocation, LaunchRotation, WeaponVfx.LaunchScale);
	RTS_TRACE_CREATED(LaunchComponent);
}
void AProjectile::StartFlightTimers(const float ExpectedFlightTime)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	if (ExpectedFlightTime <= 0.0f)
	{
		return;
	}
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_ArcFallbackTimerHandle);
		World->GetTimerManager().ClearTimer(M_RocketSwingTimerHandle);
		World->GetTimerManager().ClearTimer(M_VerticalRocketStraightTimerHandle);
		World->GetTimerManager().ClearTimer(M_RailwayCannonTransitionTimerHandle);
		World->GetTimerManager().ClearTimer(M_RailRocketTransitionTimerHandle);
		World->GetTimerManager().ClearTimer(M_HomingMissileTimerHandle);
		World->GetTimerManager().ClearTimer(M_BarrageProjectileTimerHandle);
		World->GetTimerManager().ClearTimer(M_ExplosionTimerHandle);
		World->GetTimerManager().ClearTimer(M_LineTraceTimerHandle);
		World->GetTimerManager().ClearTimer(M_DescentSoundTimerHandle);
		ResetAsyncTraceState();
		World->GetTimerManager().SetTimer(M_ExplosionTimerHandle, this, &AProjectile::HandleTimedExplosion,
		                                  ExpectedFlightTime, false);
		const float LineTraceInterval = DeveloperSettings::Optimization::ProjectileTraceInterval;
		World->GetTimerManager().SetTimer(M_LineTraceTimerHandle, this, &AProjectile::PerformAsyncLineTrace,
		                                  LineTraceInterval, true);
		M_LastTraceTime = World->GetTimeSeconds() - LineTraceInterval;
		M_LastTraceLocation = GetActorLocation();
		bM_HasLastTraceLocation = true;
		PerformAsyncLineTrace();
	}
}
void AProjectile::SetupAttachedRocketMesh(UStaticMesh* RocketMesh)
{
	if (GetIsValidNiagara())
	{
		M_NiagaraComponent->SetVariableStaticMesh(*NiagaraRocketMeshName, RocketMesh);
	}
}
void AProjectile::PlayDescentSound(USoundBase* DescentSound,
                                   USoundAttenuation* DescentAttenuation,
                                   USoundConcurrency* DescentConcurrency)
{
	if (not DescentSound)
	{
		return;
	}
	if (UAudioComponent* DescentAudio = M_DescentAudioComponent.Get())
	{
		DescentAudio->Stop();
		DescentAudio->DestroyComponent();
		M_DescentAudioComponent.Reset();
	}
	if (USceneComponent* Root = GetRootComponent())
	{
		UAudioComponent* SpawnedAudio = UGameplayStatics::SpawnSoundAttached(
			DescentSound,
			Root,
			NAME_None,
			FVector::ZeroVector,
			EAttachLocation::KeepRelativeOffset,
			false,
			1.0f,
			1.0f,
			0.0f,
			DescentAttenuation,
			DescentConcurrency);
		M_DescentAudioComponent = SpawnedAudio;
		return;
	}
	ProjectileFilePrivate::PlaySoundAt(GetWorld(), DescentSound, GetActorLocation(), GetActorRotation(), DescentAttenuation,
	            DescentConcurrency);
}
bool AProjectile::CalculateArcedLaunchParameters(const FVector& LaunchLocation,
                                                 const FVector& TargetLocation,
                                                 const FArchProjectileSettings& ArchSettings,
                                                 FVector& OutLaunchVelocity,
                                                 FVector& OutApexLocation,
                                                 float& OutTimeToTarget,
                                                 FVector& OutHorizontalDirection,
                                                 float& OutGravity)
{
	const FVector LaunchToTarget = TargetLocation - LaunchLocation;
	const FVector FlatDelta(LaunchToTarget.X, LaunchToTarget.Y, 0.0f);
	const float HorizontalDistance = FlatDelta.Size();
	const float GravityZ = GetWorld() ? GetWorld()->GetGravityZ() : 0.0f;
	if (HorizontalDistance <= KINDA_SMALL_NUMBER || FMath::IsNearlyZero(GravityZ))
	{
		return false;
	}
	const float Gravity = FMath::Abs(GravityZ) * DeveloperSettings::GamePlay::Projectile::GlobalArcGravityMlt;
	const float DesiredApexHeight = CalculateDesiredApexHeight(
		LaunchLocation,
		TargetLocation,
		HorizontalDistance,
		ArchSettings);
	if (DesiredApexHeight <= LaunchLocation.Z)
	{
		return false;
	}
	const float BaseVerticalVelocity = FMath::Sqrt(2.0f * Gravity * (DesiredApexHeight - LaunchLocation.Z));
	const float InitialVerticalVelocity = ApplyCurvatureToVerticalVelocity(
		BaseVerticalVelocity,
		ArchSettings.CurvatureVerticalVelocityMultiplier);
	const float DeltaZ = TargetLocation.Z - LaunchLocation.Z;
	const float Discriminant = (InitialVerticalVelocity * InitialVerticalVelocity) - (2.0f * Gravity * DeltaZ);
	if (Discriminant < 0.0f)
	{
		return false;
	}
	const float TimeToTarget = (InitialVerticalVelocity + FMath::Sqrt(Discriminant)) / Gravity;
	if (TimeToTarget <= KINDA_SMALL_NUMBER)
	{
		return false;
	}
	OutHorizontalDirection = FlatDelta.GetSafeNormal();
	const float HorizontalSpeed = HorizontalDistance / TimeToTarget;
	if (HorizontalSpeed <= KINDA_SMALL_NUMBER)
	{
		return false;
	}
	OutLaunchVelocity = (OutHorizontalDirection * HorizontalSpeed) + FVector(
		0.0f, 0.0f, InitialVerticalVelocity);
	OutGravity = Gravity;
	OutTimeToTarget = TimeToTarget;
	OutApexLocation = ProjectileFilePrivate::CalculateApexLocation(
		LaunchLocation,
		OutHorizontalDirection,
		HorizontalSpeed,
		InitialVerticalVelocity,
		Gravity);
	return true;
}
void AProjectile::SetupArcedLaunch(
	const FVector& LaunchLocation,
	const FVector& TargetLocation,
	const float ProjectileSpeed,
	const float Range,
	const FArchProjectileSettings& ArchSettings,
	USoundAttenuation* DescentAttenuation,
	USoundConcurrency* DescentConcurrency)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	if (not GetIsValidProjectileMovement())
	{
		return;
	}
	StopDescentSound();
	const FArchProjectileSettings UsedArchSettings = ArchSettings.bRaiseArcOverObstacles
		                                                 ? RaiseArcOverObstacles(LaunchLocation, TargetLocation,
		                                                                         ArchSettings)
		                                                 : ArchSettings;
	const float SafeProjectileSpeed = FMath::Max(ProjectileSpeed, KINDA_SMALL_NUMBER);
	FVector LaunchVelocity = FVector::ZeroVector;
	FVector ApexLocation = FVector::ZeroVector;
	FVector HorizontalDirection = FVector::ZeroVector;
	float TimeToTarget = 0.0f;
	float Gravity = 0.0f;
	if (not CalculateArcedLaunchParameters(
		LaunchLocation,
		TargetLocation,
		UsedArchSettings,
		LaunchVelocity,
		ApexLocation,
		TimeToTarget,
		HorizontalDirection,
		Gravity))
	{
		LaunchStraightFallback(LaunchLocation, TargetLocation, SafeProjectileSpeed, Range, UsedArchSettings);
		return;
	}
	SetActorLocation(LaunchLocation);
	SetActorRotation(LaunchVelocity.Rotation());
	M_ProjectileMovement->Activate();
	M_ProjectileMovement->ProjectileGravityScale = DeveloperSettings::GamePlay::Projectile::GlobalArcGravityMlt;
	M_ProjectileMovement->Velocity = LaunchVelocity;
	StartFlightTimers(TimeToTarget);
	ScheduleDescentSound(TimeToTarget, ArchSettings, DescentAttenuation, DescentConcurrency);
	if constexpr (DeveloperSettings::Debugging::GArchProjectile_Compile_DebugSymbols)
	{
		ProjectileFilePrivate::DebugDrawArcedLaunch(
			this,
			ProjectileFilePrivate::FArcedLaunchSolution{
				LaunchLocation,
				TargetLocation,
				ApexLocation,
				LaunchVelocity,
				TimeToTarget
			});
	}
}
void AProjectile::LaunchStraightFallback(const FVector& LaunchLocation,
                                         const FVector& TargetLocation,
                                         const float SafeProjectileSpeed,
                                         const float Range,
                                         const FArchProjectileSettings& ArchSettings)
{
	if (not GetIsValidProjectileMovement())
	{
		return;
	}
	StopDescentSound();
	const FVector LaunchToTarget = TargetLocation - LaunchLocation;
	const FVector FlatDelta(LaunchToTarget.X, LaunchToTarget.Y, 0.0f);
	const float GravityZ = GetWorld() ? GetWorld()->GetGravityZ() : 0.0f;
	const float Gravity = FMath::Abs(GravityZ) * DeveloperSettings::GamePlay::Projectile::GlobalArcGravityMlt;
	if (FlatDelta.IsNearlyZero() || FMath::IsNearlyZero(Gravity))
	{
		LaunchStraightFallbackDirect(LaunchLocation, LaunchToTarget, SafeProjectileSpeed, Range);
		return;
	}
	LaunchStraightFallbackStartAscent(
		LaunchLocation,
		TargetLocation,
		LaunchToTarget,
		FlatDelta,
		SafeProjectileSpeed,
		Range,
		Gravity,
		ArchSettings);
}
void AProjectile::SetupRocketSwingLaunch(const FVector& LaunchLocation,
                                         const FVector& TargetLocation,
                                         const float ProjectileSpeed,
                                         const FRocketWeaponSettings& RocketSettings)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	if (not GetIsValidProjectileMovement())
	{
		return;
	}
	StopDescentSound();
	ProjectileFilePrivate::FRocketSwingLaunchSolution LaunchSolution;
	if (not ProjectileFilePrivate::BuildRocketSwingLaunchSolution(LaunchLocation, TargetLocation, ProjectileSpeed, RocketSettings,
	                                       LaunchSolution))
	{
		return;
	}
	SetActorLocation(LaunchLocation);
	M_ProjectileMovement->Activate();
	M_ProjectileMovement->ProjectileGravityScale = M_DefaultGravityScale;
	if (LaunchSolution.bUseStraightOnly)
	{
		if (LaunchSolution.CurveDirection.IsNearlyZero())
		{
			return;
		}
		SetActorRotation(LaunchSolution.CurveDirection.Rotation());
		M_ProjectileMovement->Velocity = LaunchSolution.CurveDirection * LaunchSolution.StraightSpeed;
		StartFlightTimers(LaunchSolution.StraightTime);
		return;
	}
	SetActorRotation(LaunchSolution.CurveDirection.Rotation());
	M_ProjectileMovement->Velocity = LaunchSolution.CurveDirection * LaunchSolution.CurveSpeed;
	StartFlightTimers(LaunchSolution.CurveTime + LaunchSolution.StraightTime);
	ScheduleRocketSwingTransition(TargetLocation, LaunchSolution.StraightSpeed, LaunchSolution.CurveTime);
}
void AProjectile::SetupVerticalRocketLaunch(const FVector& LaunchLocation,
                                            const FVector& ApexLocation,
                                            const FVector& TargetLocation,
                                            const float ProjectileSpeed,
                                            const FVerticalRocketWeaponSettings& VerticalRocketSettings)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	if (not GetIsValidProjectileMovement())
	{
		return;
	}
	const float SafeProjectileSpeed = FMath::Max(ProjectileSpeed, KINDA_SMALL_NUMBER);
	const float Stage1Speed = SafeProjectileSpeed * FMath::Max(VerticalRocketSettings.Stage1SpeedMultiplier, 0.1f);
	const float Stage2ArcSpeed = SafeProjectileSpeed *
		FMath::Max(VerticalRocketSettings.Stage2ArcSpeedMultiplier, 0.1f);
	const float Stage2StraightSpeed = SafeProjectileSpeed * FMath::Max(
		VerticalRocketSettings.Stage2StraightSpeedMultiplier,
		0.1f);
	const FVector LaunchToApex = ApexLocation - LaunchLocation;
	if (LaunchToApex.IsNearlyZero())
	{
		return;
	}
	const float CurvatureAlpha = FMath::Clamp(VerticalRocketSettings.FirstStageBezierCurvature, 0.1f, 5.0f);
	FVector Stage1ControlPoint = FMath::Lerp(LaunchLocation, ApexLocation, 0.5f);
	Stage1ControlPoint += FVector(0.0f, 0.0f, FVector::Distance(LaunchLocation, ApexLocation) * 0.25f * CurvatureAlpha);
	FVector Stage1Direction = (Stage1ControlPoint - LaunchLocation).GetSafeNormal();
	if (Stage1Direction.IsNearlyZero())
	{
		Stage1Direction = LaunchToApex.GetSafeNormal();
	}
	const float Stage1Distance = FVector::Distance(LaunchLocation, Stage1ControlPoint) + FVector::Distance(
		Stage1ControlPoint,
		ApexLocation);
	const float Stage1Time = Stage1Distance / Stage1Speed;
	const float Stage2ArcDistanceSetting = FMath::Max(VerticalRocketSettings.Stage2ArcDistance, 0.0f);
	const FVector Stage2ArcHeightOffset = FVector(0.0f, 0.0f, VerticalRocketSettings.Stage2ArcHeight);
	const float Stage2ArcTime = (Stage2ArcDistanceSetting > KINDA_SMALL_NUMBER || FMath::Abs(
			                            VerticalRocketSettings.Stage2ArcHeight) >
		                            KINDA_SMALL_NUMBER)
		                            ? (FMath::Sqrt((Stage2ArcDistanceSetting * Stage2ArcDistanceSetting)
			                            + (VerticalRocketSettings.Stage2ArcHeight * VerticalRocketSettings.
				                            Stage2ArcHeight)) / Stage2ArcSpeed)
		                            : 0.0f;
	const float Stage2StraightTime = FVector::Distance(ApexLocation, TargetLocation) / Stage2StraightSpeed;
	SetActorLocation(LaunchLocation);
	SetActorRotation(Stage1Direction.Rotation());
	M_ProjectileMovement->Activate();
	M_ProjectileMovement->ProjectileGravityScale = 0.0f;
	M_ProjectileMovement->Velocity = Stage1Direction * Stage1Speed;
	StartFlightTimers(Stage1Time + Stage2ArcTime + Stage2StraightTime);
	ScheduleVerticalRocketTransitions(
		TargetLocation,
		Stage2ArcDistanceSetting,
		Stage2ArcHeightOffset,
		Stage2ArcSpeed,
		Stage2StraightSpeed,
		Stage1Time,
		Stage2ArcTime);
}
void AProjectile::SetupRailwayCannonLaunch(
	const FVector& LaunchLocation,
	const FVector& LaunchDirection,
	const FVector& TargetLocation,
	const float ProjectileSpeed,
	const FRailwayCannonWeaponSettings& RailwayCannonSettings)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	if (not GetIsValidProjectileMovement())
	{
		return;
	}
	StopDescentSound();
	const FVector SafeLaunchDirection = LaunchDirection.GetSafeNormal();
	if (SafeLaunchDirection.IsNearlyZero())
	{
		return;
	}
	const float SafeProjectileSpeed = FMath::Max(ProjectileSpeed, KINDA_SMALL_NUMBER);
	const float LaunchStageSpeed = SafeProjectileSpeed * FMath::Max(
		RailwayCannonSettings.LaunchStageSpeedMultiplier,
		0.1f);
	const float DirectStageSpeed = SafeProjectileSpeed * FMath::Max(
		RailwayCannonSettings.DirectStageSpeedMultiplier,
		0.1f);
	const float TransitionHeight = FMath::Max(
		RailwayCannonSettings.TransitionHeightAboveLaunch,
		0.0f);
	SetActorLocation(LaunchLocation);
	SetActorRotation(SafeLaunchDirection.Rotation());
	M_ProjectileMovement->Activate();
	M_ProjectileMovement->ProjectileGravityScale = 0.0f;
	M_ProjectileMovement->Velocity = SafeLaunchDirection * LaunchStageSpeed;
	const float VerticalSpeed = M_ProjectileMovement->Velocity.Z;
	if (TransitionHeight <= KINDA_SMALL_NUMBER || VerticalSpeed <= KINDA_SMALL_NUMBER)
	{
		const float DirectStageTime = FVector::Distance(LaunchLocation, TargetLocation) / DirectStageSpeed;
		StartFlightTimers(DirectStageTime);
		TransitionRailwayCannonToTarget(TargetLocation, DirectStageSpeed);
		return;
	}
	const float LaunchStageTime = TransitionHeight / VerticalSpeed;
	const FVector TransitionLocation = LaunchLocation + M_ProjectileMovement->Velocity * LaunchStageTime;
	const float DirectStageTime = FVector::Distance(TransitionLocation, TargetLocation) / DirectStageSpeed;
	StartFlightTimers(LaunchStageTime + DirectStageTime);
	ScheduleRailwayCannonTransition(TargetLocation, DirectStageSpeed, LaunchStageTime);
}
void AProjectile::TransitionRailwayCannonToTarget(
	const FVector& TargetLocation,
	const float DirectStageSpeed)
{
	if (not GetIsValidProjectileMovement())
	{
		return;
	}
	const FVector DirectStageDirection = (TargetLocation - GetActorLocation()).GetSafeNormal();
	if (DirectStageDirection.IsNearlyZero())
	{
		return;
	}
	M_ProjectileMovement->ProjectileGravityScale = 0.0f;
	M_ProjectileMovement->Velocity = DirectStageDirection * DirectStageSpeed;
	SetActorRotation(DirectStageDirection.Rotation());
	if (M_NetShot)
	{
		NetNoteCourse();
	}
}
void AProjectile::ScheduleRailwayCannonTransition(
	const FVector& TargetLocation,
	const float DirectStageSpeed,
	const float LaunchStageTime)
{
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	const TWeakObjectPtr<AProjectile> WeakThis(this);
	World->GetTimerManager().SetTimer(
		M_RailwayCannonTransitionTimerHandle,
		[WeakThis, TargetLocation, DirectStageSpeed]()
		{
			if (not WeakThis.IsValid())
			{
				return;
			}
			WeakThis->TransitionRailwayCannonToTarget(TargetLocation, DirectStageSpeed);
		},
		LaunchStageTime,
		false);
}
void AProjectile::SetupRailRocketLaunch(
	const FVector& LaunchLocation,
	const FVector& RailForward,
	const FVector& TargetLocation,
	const float ProjectileSpeed,
	const FRailRocketWeaponSettings& RailRocketSettings)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	if (not GetIsValidProjectileMovement())
	{
		return;
	}
	StopDescentSound();
	const float SafeProjectileSpeed = FMath::Max(ProjectileSpeed, KINDA_SMALL_NUMBER);
	const FVector RailDirection = RailForward.GetSafeNormal();
	if (RailDirection.IsNearlyZero())
	{
		SetupArcedLaunch(LaunchLocation, TargetLocation, SafeProjectileSpeed, M_Range, FArchProjectileSettings(),
		                 nullptr, nullptr);
		return;
	}
	const float RailSpeed = SafeProjectileSpeed * FMath::Max(RailRocketSettings.RailExitSpeedMultiplier,
	                                                         ProjectileFilePrivate::RailRocketMinSpeedMultiplier);
	const float RailLength = FMath::Max(RailRocketSettings.RailLength, 0.0f);
	const float RailTime = RailLength / RailSpeed;
	const FRailRocketArcRequest ArcRequest = BuildRailRocketArcRequest(
		LaunchLocation + RailDirection * RailLength,
		RailDirection,
		TargetLocation,
		SafeProjectileSpeed,
		RailSpeed,
		RailRocketSettings);
	// Stage 1: straight along the rail without gravity.
	SetActorLocation(LaunchLocation);
	SetActorRotation(RailDirection.Rotation());
	M_ProjectileMovement->Activate();
	M_ProjectileMovement->ProjectileGravityScale = 0.0f;
	M_ProjectileMovement->Velocity = RailDirection * RailSpeed;
	// Provisional; the rail-exit transition re-times the explosion (or the fallback restarts every flight timer).
	FRailRocketFreeFlightSolution PredictedFreeFlight;
	const float PredictedFreeFlightTime = FRailRocketArcSolver::SolveFreeFlight(ArcRequest, PredictedFreeFlight)
		                                      ? PredictedFreeFlight.FlightTime
		                                      : M_Range / SafeProjectileSpeed;
	// Clears every stage timer, including the rail transition, so it must run before that is scheduled.
	StartFlightTimers(RailTime + PredictedFreeFlightTime);
	ScheduleRailRocketFreeFlight(ArcRequest, SafeProjectileSpeed, RailTime);
}
FRailRocketArcRequest AProjectile::BuildRailRocketArcRequest(
	const FVector& RailExitLocation,
	const FVector& RailDirection,
	const FVector& TargetLocation,
	const float ProjectileSpeed,
	const float RailSpeed,
	const FRailRocketWeaponSettings& RailRocketSettings) const
{
	const float ElevationJitter = FMath::Max(RailRocketSettings.ElevationJitterDegrees, 0.0f);
	const float ExitWobble = FMath::Max(RailRocketSettings.RailExitWobbleDegrees, 0.0f);
	const UWorld* World = GetWorld();
	FRailRocketArcRequest ArcRequest;
	ArcRequest.RailExitLocation = RailExitLocation;
	ArcRequest.RailDirection = RailDirection;
	ArcRequest.TargetLocation = TargetLocation;
	ArcRequest.WorldGravity = World ? FMath::Abs(World->GetGravityZ()) : 0.0f;
	ArcRequest.ArcGravityScale = RailRocketSettings.ArcGravityScale;
	ArcRequest.MinElevationDegrees = RailRocketSettings.MinArcElevationDegrees;
	ArcRequest.MaxElevationDegrees = RailRocketSettings.MaxArcElevationDegrees;
	ArcRequest.ElevationOffsetDegrees = FMath::FRandRange(-ElevationJitter, ElevationJitter);
	ArcRequest.MinLaunchSpeed = RailSpeed;
	ArcRequest.MaxLaunchSpeed = ProjectileSpeed * FMath::Max(RailRocketSettings.MaxArcSpeedMultiplier,
	                                                         ProjectileFilePrivate::RailRocketMinSpeedMultiplier);
	ArcRequest.ExitYawWobbleDegrees = FMath::FRandRange(-ExitWobble, ExitWobble);
	ArcRequest.ExitPitchWobbleDegrees = FMath::FRandRange(-ExitWobble, ExitWobble);
	return ArcRequest;
}
void AProjectile::ScheduleRailRocketFreeFlight(const FRailRocketArcRequest& ArcRequest, const float ProjectileSpeed,
                                               const float RailTime)
{
	if (RailTime <= KINDA_SMALL_NUMBER)
	{
		TransitionRailRocketToFreeFlight(ArcRequest, ProjectileSpeed);
		return;
	}
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	const TWeakObjectPtr<AProjectile> WeakThis(this);
	World->GetTimerManager().SetTimer(
		M_RailRocketTransitionTimerHandle,
		[WeakThis, ArcRequest, ProjectileSpeed]()
		{
			if (not WeakThis.IsValid())
			{
				return;
			}
			WeakThis->TransitionRailRocketToFreeFlight(ArcRequest, ProjectileSpeed);
		},
		RailTime,
		false);
}
void AProjectile::TransitionRailRocketToFreeFlight(FRailRocketArcRequest ArcRequest, const float ProjectileSpeed)
{
	if (not GetIsValidProjectileMovement())
	{
		return;
	}
	// Solve from where the rocket really left the rail; the timer fires on a frame boundary.
	ArcRequest.RailExitLocation = GetActorLocation();
	FRailRocketFreeFlightSolution FreeFlight;
	if (not FRailRocketArcSolver::SolveFreeFlight(ArcRequest, FreeFlight))
	{
		// No arc at the rail's elevation: target above it, too close, or the speed cap was exceeded.
		SetupArcedLaunch(ArcRequest.RailExitLocation, ArcRequest.TargetLocation, ProjectileSpeed, M_Range,
		                 FArchProjectileSettings(), nullptr, nullptr);
		if (M_NetShot)
		{
			NetNoteCourse();
		}
		return;
	}
	// Stage 2: the motor boost only changes the speed; the direction stays the rail's unless it was clamped.
	M_ProjectileMovement->ProjectileGravityScale = FreeFlight.GravityScale;
	M_ProjectileMovement->Velocity = FreeFlight.LaunchVelocity;
	// The rocket noses over along the arc (the pooled Blueprint keeps a fixed rotation for straight shells).
	M_ProjectileMovement->bRotationFollowsVelocity = true;
	SetActorRotation(FreeFlight.LaunchVelocity.Rotation());
	// Re-time the explosion from the real arc start so a rocket that hits nothing bursts on the target.
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(M_ExplosionTimerHandle, this, &AProjectile::HandleTimedExplosion,
		                                  FreeFlight.FlightTime, false);
	}
	if constexpr (DeveloperSettings::Debugging::GArchProjectile_Compile_DebugSymbols)
	{
		DebugDrawRailRocketFreeFlight(ArcRequest, FreeFlight);
	}
	if (M_NetShot)
	{
		NetNoteCourse();
	}
}
void AProjectile::DebugDrawRailRocketFreeFlight(const FRailRocketArcRequest& ArcRequest,
                                                const FRailRocketFreeFlightSolution& FreeFlight) const
{
	const FVector HorizontalVelocity(FreeFlight.LaunchVelocity.X, FreeFlight.LaunchVelocity.Y, 0.0f);
	const FVector ApexLocation = FreeFlight.LaunchVelocity.Z > KINDA_SMALL_NUMBER
		                             ? ProjectileFilePrivate::CalculateApexLocation(ArcRequest.RailExitLocation,
		                                                     HorizontalVelocity.GetSafeNormal(),
		                                                     HorizontalVelocity.Size(),
		                                                     FreeFlight.LaunchVelocity.Z,
		                                                     FreeFlight.EffectiveGravity)
		                             : ArcRequest.RailExitLocation;
	ProjectileFilePrivate::DebugDrawArcedLaunch(
		this,
		ProjectileFilePrivate::FArcedLaunchSolution{
			ArcRequest.RailExitLocation,
			ArcRequest.TargetLocation,
			ApexLocation,
			FreeFlight.LaunchVelocity,
			FreeFlight.FlightTime
		});
}
void AProjectile::TransitionVerticalRocketToArcOrStraight(const FVector& TargetLocation,
                                                          const float Stage2ArcDistanceSetting,
                                                          const FVector& Stage2ArcHeightOffset,
                                                          const float Stage2ArcSpeed,
                                                          const float Stage2StraightSpeed,
                                                          const float Stage2ArcTime)
{
	if (not GetIsValidProjectileMovement())
	{
		return;
	}
	const FVector Stage2StartLocation = GetActorLocation();
	const FVector Stage2StartToTarget = TargetLocation - Stage2StartLocation;
	const FVector Stage2ArcAnchor = Stage2StartLocation
		+ (Stage2StartToTarget.GetSafeNormal() * Stage2ArcDistanceSetting)
		+ Stage2ArcHeightOffset;
	const FVector Stage2ArcDirection = (Stage2ArcAnchor - Stage2StartLocation).GetSafeNormal();
	if (Stage2ArcDirection.IsNearlyZero() || Stage2ArcTime <= 0.0f)
	{
		TransitionVerticalRocketToStraight(TargetLocation, Stage2StraightSpeed);
		return;
	}
	SetActorRotation(Stage2ArcDirection.Rotation());
	M_ProjectileMovement->Velocity = Stage2ArcDirection * Stage2ArcSpeed;
	if (M_NetShot)
	{
		NetNoteCourse();
	}
}
void AProjectile::TransitionVerticalRocketToStraight(const FVector& TargetLocation, const float Stage2StraightSpeed)
{
	if (not GetIsValidProjectileMovement())
	{
		return;
	}
	const FVector StraightDirection = (TargetLocation - GetActorLocation()).GetSafeNormal();
	if (StraightDirection.IsNearlyZero())
	{
		return;
	}
	SetActorRotation(StraightDirection.Rotation());
	M_ProjectileMovement->Velocity = StraightDirection * Stage2StraightSpeed;
	if (M_NetShot)
	{
		NetNoteCourse();
	}
}
void AProjectile::SetupHomingMissileLaunch(const FVector& LaunchLocation,
                                           AActor* TargetActor,
                                           const FVector& FallbackTargetLocation,
                                           const float ProjectileSpeed,
                                           const FHomingMissileWeaponSettings& HomingSettings)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	if (not GetIsValidProjectileMovement())
	{
		return;
	}
	constexpr int32 MotionTypeCount = 3;
	M_HomingMissileRuntimeState.M_Settings = HomingSettings;
	M_HomingMissileRuntimeState.M_MotionType = static_cast<EHomingMissileMotionType>(
		FMath::RandRange(0, MotionTypeCount - 1));
	M_HomingMissileRuntimeState.M_Target = TargetActor;
	M_HomingMissileRuntimeState.M_FallbackTargetLocation = FallbackTargetLocation;
	M_HomingMissileRuntimeState.M_Speed = FMath::Max(
		ProjectileSpeed * HomingSettings.HomingSpeedMultiplier,
		KINDA_SMALL_NUMBER);
	M_HomingMissileRuntimeState.M_LaunchLocation = LaunchLocation;
	M_HomingMissileRuntimeState.M_ElapsedSeconds = 0.0f;
	M_HomingMissileRuntimeState.bM_UseDirectHoming = false;
	const FVector InitialTargetLocation = IsValid(TargetActor)
		                                      ? TargetActor->GetActorLocation()
		                                      : FallbackTargetLocation;
	const float InitialTargetDistance = FVector::Distance(LaunchLocation, InitialTargetLocation);
	M_HomingMissileRuntimeState.M_ExpectedFlightSeconds = InitialTargetDistance / M_HomingMissileRuntimeState.M_Speed;
	PrepareDirectHomingSwitchThreshold();
	const FVector InitialDirection = (InitialTargetLocation - LaunchLocation).GetSafeNormal();
	if (InitialDirection.IsNearlyZero())
	{
		return;
	}
	M_HomingMissileRuntimeState.M_BezierControlPoint = LaunchLocation
		+ InitialDirection * HomingSettings.BezierSettings.ControlPointForwardDistance
		+ FVector::CrossProduct(InitialDirection, FVector::UpVector).GetSafeNormal()
		* HomingSettings.BezierSettings.ControlPointSideOffset
		+ FVector::UpVector * HomingSettings.BezierSettings.ControlPointUpOffset;
	SetActorLocation(LaunchLocation);
	SetActorRotation(InitialDirection.Rotation());
	M_ProjectileMovement->Activate();
	M_ProjectileMovement->ProjectileGravityScale = 0.0f;
	M_ProjectileMovement->Velocity = InitialDirection * M_HomingMissileRuntimeState.M_Speed;
	constexpr float MinimumHomingMissileTraceRadius = 12.0f;
	constexpr float MillimetersToCentimeters = 0.1f;
	M_ProjectileTraceRadius = FMath::Max(
		MinimumHomingMissileTraceRadius,
		static_cast<float>(M_WeaponCalibre) * MillimetersToCentimeters);
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	const float HomingMissileMaximumFlightSeconds = M_Range / M_HomingMissileRuntimeState.M_Speed;
	StartFlightTimers(FMath::Max(
		M_HomingMissileRuntimeState.M_ExpectedFlightSeconds,
		HomingMissileMaximumFlightSeconds));
	World->GetTimerManager().SetTimer(
		M_HomingMissileTimerHandle,
		this,
		&AProjectile::UpdateHomingMissileCourse,
		GetHomingMissileTimerIntervalSeconds(),
		true);
}
void AProjectile::UpdateHomingMissileCourse()
{
	if (not GetIsValidProjectileMovement())
	{
		return;
	}
	M_HomingMissileRuntimeState.M_ElapsedSeconds += GetHomingMissileTimerIntervalSeconds();
	AActor* HomingTarget = M_HomingMissileRuntimeState.M_Target.Get();
	const FVector TargetLocation = IsValid(HomingTarget)
		                               ? HomingTarget->GetActorLocation()
		                               : M_HomingMissileRuntimeState.M_FallbackTargetLocation;
	const bool bWasDirect = M_HomingMissileRuntimeState.bM_UseDirectHoming;
	if (not FRTSNetRole::GetIsConnectedClient(*this))
	{
		TrySwitchHomingMissileToDirectHoming(TargetLocation);
	}
	const FVector DesiredDirection = BuildHomingMissileDesiredDirection(TargetLocation);
	if (DesiredDirection.IsNearlyZero())
	{
		return;
	}
	FVector NewDirection = DesiredDirection;
	if (not M_HomingMissileRuntimeState.bM_UseDirectHoming)
	{
		const FVector CurrentDirection = M_ProjectileMovement->Velocity.GetSafeNormal();
		NewDirection = FMath::Lerp(
			CurrentDirection,
			DesiredDirection,
			FMath::Clamp(M_HomingMissileRuntimeState.M_Settings.TurnResponsiveness, 0.0f, 1.0f)).GetSafeNormal();
	}
	SetActorRotation(NewDirection.Rotation());
	M_ProjectileMovement->Velocity = NewDirection * M_HomingMissileRuntimeState.M_Speed;
	if (M_NetShot && not bWasDirect && M_HomingMissileRuntimeState.bM_UseDirectHoming)
	{
		NetNoteCourse();
	}
}
void AProjectile::PrepareDirectHomingSwitchThreshold()
{
	if (not GetCanHomingMissileSwitchToDirectHoming())
	{
		M_HomingMissileRuntimeState.M_DirectHomingSwitchPathAlpha = 1.0f;
		return;
	}
	constexpr float MidpointPathAlpha = 0.5f;
	constexpr float PercentToAlpha = 0.01f;
	const float WindowAlpha = FMath::Clamp(
		M_HomingMissileRuntimeState.M_Settings.DirectHomingSwitchMidpointWindowPercent,
		0.0f,
		50.0f) * PercentToAlpha;
	M_HomingMissileRuntimeState.M_DirectHomingSwitchPathAlpha = FMath::FRandRange(
		MidpointPathAlpha - WindowAlpha,
		MidpointPathAlpha + WindowAlpha);
}
void AProjectile::TrySwitchHomingMissileToDirectHoming(const FVector& TargetLocation)
{
	if (M_HomingMissileRuntimeState.bM_UseDirectHoming)
	{
		return;
	}
	if (not GetCanHomingMissileSwitchToDirectHoming())
	{
		return;
	}
	const float SafeExpectedFlightSeconds = FMath::Max(
		M_HomingMissileRuntimeState.M_ExpectedFlightSeconds,
		KINDA_SMALL_NUMBER);
	const float CurrentPathAlpha = M_HomingMissileRuntimeState.M_ElapsedSeconds / SafeExpectedFlightSeconds;
	if (CurrentPathAlpha < M_HomingMissileRuntimeState.M_DirectHomingSwitchPathAlpha)
	{
		return;
	}
	if (not GetIsHomingMissileTooFarOff(TargetLocation))
	{
		return;
	}
	M_HomingMissileRuntimeState.bM_UseDirectHoming = true;
}
bool AProjectile::GetCanHomingMissileSwitchToDirectHoming() const
{
	return M_HomingMissileRuntimeState.M_MotionType == EHomingMissileMotionType::Bezier
		|| M_HomingMissileRuntimeState.M_MotionType == EHomingMissileMotionType::Spherical;
}
bool AProjectile::GetIsHomingMissileTooFarOff(const FVector& TargetLocation) const
{
	const float RemainingFlightSeconds = FMath::Max(
		M_HomingMissileRuntimeState.M_ExpectedFlightSeconds - M_HomingMissileRuntimeState.M_ElapsedSeconds,
		0.0f);
	const float ExpectedRemainingDistance = M_HomingMissileRuntimeState.M_Speed * RemainingFlightSeconds;
	return FVector::DistSquared(GetActorLocation(), TargetLocation) > FMath::Square(ExpectedRemainingDistance);
}
FVector AProjectile::BuildHomingMissileDesiredDirection(const FVector& TargetLocation) const
{
	const FVector ToTarget = (TargetLocation - GetActorLocation()).GetSafeNormal();
	if (M_HomingMissileRuntimeState.bM_UseDirectHoming)
	{
		return ToTarget;
	}
	if (M_HomingMissileRuntimeState.M_MotionType == EHomingMissileMotionType::Bezier)
	{
		return BuildBezierHomingDesiredDirection(TargetLocation);
	}
	if (M_HomingMissileRuntimeState.M_MotionType == EHomingMissileMotionType::Wave)
	{
		const FVector SideVector = FVector::CrossProduct(ToTarget, FVector::UpVector).GetSafeNormal();
		const float WaveOffset = FMath::Sin(
			                         M_HomingMissileRuntimeState.M_ElapsedSeconds
			                         * M_HomingMissileRuntimeState.M_Settings.WaveSettings.Frequency)
			* M_HomingMissileRuntimeState.M_Settings.WaveSettings.Amplitude;
		const FVector WaveTargetLocation = TargetLocation + SideVector * WaveOffset;
		const FVector WaveDirection = (WaveTargetLocation - GetActorLocation()).GetSafeNormal();
		return FMath::Lerp(
			WaveDirection,
			ToTarget,
			M_HomingMissileRuntimeState.M_Settings.WaveSettings.ForwardBlend).GetSafeNormal();
	}
	const FVector OrbitAxis = FVector::CrossProduct(ToTarget, FVector::UpVector).GetSafeNormal();
	const float AngleRadians = FMath::DegreesToRadians(
		M_HomingMissileRuntimeState.M_ElapsedSeconds
		* M_HomingMissileRuntimeState.M_Settings.SphericalSettings.OrbitSpeedDegrees);
	const FVector OrbitOffset = (OrbitAxis * FMath::Cos(AngleRadians) + FVector::UpVector * FMath::Sin(AngleRadians))
		* M_HomingMissileRuntimeState.M_Settings.SphericalSettings.OrbitRadius;
	const FVector OrbitTargetLocation = TargetLocation + OrbitOffset;
	const FVector OrbitDirection = (OrbitTargetLocation - GetActorLocation()).GetSafeNormal();
	return FMath::Lerp(
		OrbitDirection,
		ToTarget,
		M_HomingMissileRuntimeState.M_Settings.SphericalSettings.ForwardBlend).GetSafeNormal();
}
FVector AProjectile::BuildBezierHomingDesiredDirection(const FVector& TargetLocation) const
{
	constexpr float BezierLookAheadAlpha = 0.08f;
	const float SafeExpectedFlightSeconds = FMath::Max(
		M_HomingMissileRuntimeState.M_ExpectedFlightSeconds,
		KINDA_SMALL_NUMBER);
	const float PathAlpha = FMath::Clamp(
		(M_HomingMissileRuntimeState.M_ElapsedSeconds / SafeExpectedFlightSeconds) + BezierLookAheadAlpha,
		0.0f,
		1.0f);
	const FVector FirstSegmentPoint = FMath::Lerp(
		M_HomingMissileRuntimeState.M_LaunchLocation,
		M_HomingMissileRuntimeState.M_BezierControlPoint,
		PathAlpha);
	const FVector SecondSegmentPoint = FMath::Lerp(
		M_HomingMissileRuntimeState.M_BezierControlPoint,
		TargetLocation,
		PathAlpha);
	const FVector DesiredPathPoint = FMath::Lerp(FirstSegmentPoint, SecondSegmentPoint, PathAlpha);
	return (DesiredPathPoint - GetActorLocation()).GetSafeNormal();
}
float AProjectile::GetHomingMissileTimerIntervalSeconds() const
{
	const UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return KINDA_SMALL_NUMBER;
	}
	constexpr float MinimumExpectedFrameSeconds = 1.0f / 120.0f;
	const float SafeFrameSeconds = FMath::Max(World->GetDeltaSeconds(), MinimumExpectedFrameSeconds);
	return SafeFrameSeconds * FMath::Max(M_HomingMissileRuntimeState.M_Settings.RetargetEveryTicks, 1);
}
void AProjectile::ScheduleVerticalRocketTransitions(const FVector& TargetLocation,
                                                    const float Stage2ArcDistanceSetting,
                                                    const FVector& Stage2ArcHeightOffset,
                                                    const float Stage2ArcSpeed,
                                                    const float Stage2StraightSpeed,
                                                    const float Stage1Time,
                                                    const float Stage2ArcTime)
{
	if (Stage1Time <= 0.0f)
	{
		TransitionVerticalRocketToArcOrStraight(
			TargetLocation,
			Stage2ArcDistanceSetting,
			Stage2ArcHeightOffset,
			Stage2ArcSpeed,
			Stage2StraightSpeed,
			Stage2ArcTime);
		return;
	}

	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}

	World->GetTimerManager().ClearTimer(M_RocketSwingTimerHandle);
	World->GetTimerManager().ClearTimer(M_VerticalRocketStraightTimerHandle);
	World->GetTimerManager().ClearTimer(M_HomingMissileTimerHandle);
	World->GetTimerManager().ClearTimer(M_BarrageProjectileTimerHandle);
	const TWeakObjectPtr<AProjectile> WeakThis(this);
	World->GetTimerManager().SetTimer(
		M_RocketSwingTimerHandle,
		[WeakThis, TargetLocation, Stage2ArcDistanceSetting, Stage2ArcHeightOffset, Stage2ArcSpeed,
			Stage2StraightSpeed, Stage2ArcTime]()
		{
			if (not WeakThis.IsValid())
			{
				return;
			}

			WeakThis->TransitionVerticalRocketToArcOrStraight(
				TargetLocation,
				Stage2ArcDistanceSetting,
				Stage2ArcHeightOffset,
				Stage2ArcSpeed,
				Stage2StraightSpeed,
				Stage2ArcTime);
		},
		Stage1Time,
		false);

	if (Stage2ArcTime <= 0.0f)
	{
		return;
	}

	World->GetTimerManager().SetTimer(
		M_VerticalRocketStraightTimerHandle,
		[WeakThis, TargetLocation, Stage2StraightSpeed]()
		{
			if (not WeakThis.IsValid())
			{
				return;
			}

			WeakThis->TransitionVerticalRocketToStraight(TargetLocation, Stage2StraightSpeed);
		},
		Stage1Time + Stage2ArcTime,
		false);
}

void AProjectile::LaunchStraightFallbackStartAscent(const FVector& LaunchLocation,
                                                    const FVector& TargetLocation,
                                                    const FVector& LaunchToTarget,
                                                    const FVector& FlatDelta,
                                                    const float SafeProjectileSpeed,
                                                    const float Range,
                                                    const float Gravity,
                                                    const FArchProjectileSettings& ArchSettings)
{
	FVector LaunchVelocity = FVector::ZeroVector;
	FVector ApexLocation = FVector::ZeroVector;
	float TimeToApex = 0.0f;
	float TotalFlightTime = 0.0f;
	if (not CalculateFallbackArcParameters(
		LaunchLocation,
		TargetLocation,
		LaunchToTarget,
		FlatDelta,
		SafeProjectileSpeed,
		Range,
		Gravity,
		ArchSettings,
		LaunchVelocity,
		ApexLocation,
		TimeToApex,
		TotalFlightTime))
	{
		return;
	}

	SetActorLocation(LaunchLocation);
	SetActorRotation(LaunchVelocity.Rotation());
	M_ProjectileMovement->Activate();
	M_ProjectileMovement->ProjectileGravityScale = DeveloperSettings::GamePlay::Projectile::GlobalArcGravityMlt;
	M_ProjectileMovement->Velocity = LaunchVelocity;

	StartFlightTimers(TotalFlightTime);

	if constexpr (DeveloperSettings::Debugging::GArchProjectile_Compile_DebugSymbols)
	{
		ProjectileFilePrivate::DebugDrawArcedLaunch(
			this,
			ProjectileFilePrivate::FArcedLaunchSolution{
				LaunchLocation,
				TargetLocation,
				ApexLocation,
				LaunchVelocity,
				TotalFlightTime
			});
	}

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_ArcFallbackTimerHandle);
		TWeakObjectPtr<AProjectile> WeakThis(this);
		World->GetTimerManager().SetTimer(
			M_ArcFallbackTimerHandle,
			[WeakThis, TargetLocation, SafeProjectileSpeed]()
			{
				if (not WeakThis.IsValid())
				{
					return;
				}
				WeakThis->TransitionArcFallbackToStraight(TargetLocation, SafeProjectileSpeed);
			},
			TimeToApex,
			false);
	}
}

bool AProjectile::CalculateFallbackArcParameters(const FVector& LaunchLocation,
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
                                                 float& OutTotalFlightTime)
{
	const float HorizontalDistance = FlatDelta.Size();
	const float DesiredApexHeight = CalculateDesiredApexHeight(
		LaunchLocation,
		TargetLocation,
		HorizontalDistance,
		ArchSettings);
	if (DesiredApexHeight <= LaunchLocation.Z)
	{
		LaunchStraightFallbackDirect(LaunchLocation, LaunchToTarget, SafeProjectileSpeed, Range);
		return false;
	}

	const float VerticalVelocity = FMath::Sqrt(2.0f * Gravity * (DesiredApexHeight - LaunchLocation.Z));
	if (VerticalVelocity <= KINDA_SMALL_NUMBER)
	{
		LaunchStraightFallbackDirect(LaunchLocation, LaunchToTarget, SafeProjectileSpeed, Range);
		return false;
	}

	OutTimeToApex = VerticalVelocity / Gravity;
	const FVector HorizontalDirection = FlatDelta.GetSafeNormal();
	const float DesiredHorizontalSpeed = (HorizontalDistance * 0.5f) / FMath::Max(OutTimeToApex, KINDA_SMALL_NUMBER);
	const float HorizontalSpeed = FMath::Clamp(DesiredHorizontalSpeed, KINDA_SMALL_NUMBER, SafeProjectileSpeed);
	OutLaunchVelocity = (HorizontalDirection * HorizontalSpeed) + FVector(0.0f, 0.0f, VerticalVelocity);
	OutApexLocation = ProjectileFilePrivate::CalculateApexLocation(
		LaunchLocation,
		HorizontalDirection,
		HorizontalSpeed,
		VerticalVelocity,
		Gravity);
	const float StraightDistance = FVector::Dist(OutApexLocation, TargetLocation);
	const float StraightTime = StraightDistance / SafeProjectileSpeed;
	OutTotalFlightTime = OutTimeToApex + StraightTime;
	return true;
}

void AProjectile::LaunchStraightFallbackDirect(const FVector& LaunchLocation,
                                               const FVector& LaunchToTarget,
                                               const float SafeProjectileSpeed,
                                               const float Range)
{
	OnRestartProjectile(LaunchLocation, LaunchToTarget.Rotation(), SafeProjectileSpeed);
	StartFlightTimers(Range / SafeProjectileSpeed);
}

void AProjectile::TransitionArcFallbackToStraight(const FVector TargetLocation, const float SafeProjectileSpeed)
{
	if (not GetIsValidProjectileMovement())
	{
		return;
	}

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_ArcFallbackTimerHandle);
	}

	const FVector CurrentLocation = GetActorLocation();
	const FVector Direction = (TargetLocation - CurrentLocation).GetSafeNormal();
	if (Direction.IsNearlyZero())
	{
		return;
	}

	M_ProjectileMovement->ProjectileGravityScale = 0.0f;
	M_ProjectileMovement->Velocity = Direction * SafeProjectileSpeed;
	SetActorRotation(Direction.Rotation());
	if (M_NetShot)
	{
		NetNoteCourse();
	}
}

void AProjectile::TransitionRocketSwingToStraight(const FVector& TargetLocation, const float StraightSpeed)
{
	if (not GetIsValidProjectileMovement())
	{
		return;
	}

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_RocketSwingTimerHandle);
		World->GetTimerManager().ClearTimer(M_VerticalRocketStraightTimerHandle);
		World->GetTimerManager().ClearTimer(M_HomingMissileTimerHandle);
	World->GetTimerManager().ClearTimer(M_BarrageProjectileTimerHandle);
	}

	const FVector CurrentLocation = GetActorLocation();
	const FVector Direction = (TargetLocation - CurrentLocation).GetSafeNormal();
	if (Direction.IsNearlyZero())
	{
		return;
	}

	M_ProjectileMovement->ProjectileGravityScale = M_DefaultGravityScale;
	M_ProjectileMovement->Velocity = Direction * StraightSpeed;
	SetActorRotation(Direction.Rotation());
	if (M_NetShot)
	{
		NetNoteCourse();
	}
}

void AProjectile::ScheduleRocketSwingTransition(const FVector& TargetLocation,
                                                const float StraightSpeed,
                                                const float CurveTime)
{
	if (CurveTime <= 0.0f)
	{
		TransitionRocketSwingToStraight(TargetLocation, StraightSpeed);
		return;
	}

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_RocketSwingTimerHandle);
		World->GetTimerManager().ClearTimer(M_VerticalRocketStraightTimerHandle);
		World->GetTimerManager().ClearTimer(M_HomingMissileTimerHandle);
		World->GetTimerManager().ClearTimer(M_BarrageProjectileTimerHandle);
		TWeakObjectPtr<AProjectile> WeakThis(this);
		World->GetTimerManager().SetTimer(
			M_RocketSwingTimerHandle,
			[WeakThis, TargetLocation, StraightSpeed]()
			{
				if (not WeakThis.IsValid())
				{
					return;
				}
				WeakThis->TransitionRocketSwingToStraight(TargetLocation, StraightSpeed);
			},
			CurveTime,
			false);
	}
}

void AProjectile::StopDescentSound()
{
	if (UAudioComponent* DescentAudio = M_DescentAudioComponent.Get())
	{
		DescentAudio->Stop();
		DescentAudio->DestroyComponent();
		M_DescentAudioComponent.Reset();
	}
}

float AProjectile::CalculateDesiredApexHeight(const FVector& LaunchLocation,
                                              const FVector& TargetLocation,
                                              const float HorizontalDistance,
                                              const FArchProjectileSettings& ArchSettings) const
{
	const float HighestPoint = FMath::Max(LaunchLocation.Z, TargetLocation.Z);
	const float BaseApexHeight = HighestPoint + (HorizontalDistance * ArchSettings.ApexHeightMultiplier) +
		ArchSettings.ApexHeightOffset;
	const float MinimumHeight = HighestPoint + ArchSettings.MinApexOffset;
	return FMath::Max(BaseApexHeight, MinimumHeight);
}

FArchProjectileSettings AProjectile::RaiseArcOverObstacles(const FVector& LaunchLocation,
                                                           const FVector& TargetLocation,
                                                           const FArchProjectileSettings& ArchSettings)
{
	using namespace ArcObstacleClearance;
	FArchProjectileSettings RaisedSettings = ArchSettings;
	const UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return RaisedSettings;
	}
	const FCollisionQueryParams TraceParams = BuildProjectileTraceParams();
	const float HighestEnd = FMath::Max(LaunchLocation.Z, TargetLocation.Z);
	const float MaxApexAboveHighestEnd = GetMaxApexAboveHighestEnd(FVector::Dist2D(LaunchLocation, TargetLocation));
	FString Blocker;
	bool bBlocked = false;
	bool bBlockedAtDefaultApex = false;
	for (int32 Step = 0; Step <= MaxRaiseSteps; ++Step)
	{
		FArcObstacleBallisticArc Arc;
		FVector ApexLocation;
		FVector HorizontalDirection;
		Arc.LaunchLocation = LaunchLocation;
		if (not CalculateArcedLaunchParameters(LaunchLocation, TargetLocation, RaisedSettings, Arc.LaunchVelocity,
		                                       ApexLocation, Arc.TimeToTarget, HorizontalDirection, Arc.Gravity))
		{
			break;
		}
		bBlocked = GetIsArcBlocked(*World, Arc, M_TraceChannel, TraceParams, Blocker);
		bBlockedAtDefaultApex = Step == 0 ? bBlocked : bBlockedAtDefaultApex;
		const float ApexAboveHighestEnd = ApexLocation.Z - HighestEnd;
		if (not bBlocked || ApexAboveHighestEnd >= MaxApexAboveHighestEnd || Step == MaxRaiseSteps)
		{
			break;
		}
		const float RaisedApex = FMath::Min(MaxApexAboveHighestEnd,
		                                    FMath::Max(ApexAboveHighestEnd * RaiseFactor,
		                                               ApexAboveHighestEnd + MinRaiseStepCm));
		RaisedSettings.ApexHeightOffset += RaisedApex - ApexAboveHighestEnd;
		RaisedSettings.MinApexOffset = FMath::Max(RaisedSettings.MinApexOffset, RaisedApex);
	}
	RecordArcClearance(bBlockedAtDefaultApex, bBlocked, Blocker);
	return RaisedSettings;
}

void AProjectile::RecordArcClearance(const bool bBlockedAtDefaultApex, const bool bStillBlocked,
                                     const FString& Blocker)
{
#if RTS_WITH_MAP_TESTS
	FArcObstacleClearanceStats& Stats = ArcObstacleClearance::GetMutableStats();
	++Stats.ArcsChecked;
	Stats.ArcsBlockedAtDefaultApex += bBlockedAtDefaultApex ? 1 : 0;
	Stats.ArcsRaisedClear += bBlockedAtDefaultApex && not bStillBlocked ? 1 : 0;
	Stats.ArcsStillBlocked += bStillBlocked ? 1 : 0;
	if (bBlockedAtDefaultApex)
	{
		Stats.LastBlocker = Blocker;
	}
#endif
}

float AProjectile::ApplyCurvatureToVerticalVelocity(const float BaseVerticalVelocity,
                                                    const float CurvatureVerticalVelocityMultiplier) const
{
	const float ClampedMultiplier = FMath::Clamp(
		CurvatureVerticalVelocityMultiplier,
		ProjectileFilePrivate::MinCurvatureVelocityMultiplier,
		ProjectileFilePrivate::MaxCurvatureVelocityMultiplier);
	return BaseVerticalVelocity * ClampedMultiplier;
}

void AProjectile::ScheduleDescentSound(const float TimeToTarget,
                                       const FArchProjectileSettings& ArchSettings,
                                       USoundAttenuation* DescentAttenuation,
                                       USoundConcurrency* DescentConcurrency)
{
	if (TimeToTarget <= 0.0f || not ArchSettings.DescentSound)
	{
		return;
	}

	const float DescentSoundDuration = ArchSettings.DescentSound->GetDuration();
	if (DescentSoundDuration <= 0.0f)
	{
		return;
	}

	const float LeadTime = FMath::Max(TimeToTarget - DescentSoundDuration, 0.0f);
	if (LeadTime <= KINDA_SMALL_NUMBER)
	{
		PlayDescentSound(ArchSettings.DescentSound, DescentAttenuation, DescentConcurrency);
		return;
	}

	if (UWorld* World = GetWorld())
	{
		FTimerDelegate DescentDelegate;
		TWeakObjectPtr<AProjectile> WeakThis(this);
		// The weapon that owns these assets can be gone before the shell comes down.
		DescentDelegate.BindLambda([WeakThis, Sound = TStrongObjectPtr<USoundBase>(ArchSettings.DescentSound),
			Attenuation = TStrongObjectPtr<USoundAttenuation>(DescentAttenuation),
			Concurrency = TStrongObjectPtr<USoundConcurrency>(DescentConcurrency)]()
		{
			if (not WeakThis.IsValid())
			{
				return;
			}
			WeakThis->PlayDescentSound(Sound.Get(), Attenuation.Get(), Concurrency.Get());
		});
		World->GetTimerManager().SetTimer(M_DescentSoundTimerHandle, DescentDelegate, LeadTime, false);
	}
}

void AProjectile::ApplyAccelerationFactor(const float Factor, const bool bUseGravityTArch, const float LowestZValue)
{
	if (not GetIsValidProjectileMovement())
	{
		return;
	}

	// 1) Scale overall velocity by Factor to accelerate movement over time.
	if (FMath::IsNearlyZero(Factor))
	{
		RTSFunctionLibrary::ReportError(TEXT("ApplyAccelerationFactor: Factor is zero; cannot scale velocity."));
		return;
	}
	M_ProjectileMovement->Velocity *= Factor;

	// 2) If the gravity‐based trajectory adjustment is requested, compute and set a custom gravity scale
	if (bUseGravityTArch)
	{
		// Retrieve current position and velocity components
		const FVector CurrentLocation = GetActorLocation();
		const FVector CurrentVelocity = M_ProjectileMovement->Velocity;

		// Horizontal (XY) speed remains constant
		const FVector HorizontalVel = FVector(CurrentVelocity.X, CurrentVelocity.Y, 0.0f);
		const float HorizontalSpeed = HorizontalVel.Size();
		if (HorizontalSpeed <= SMALL_NUMBER)
		{
			RTSFunctionLibrary::ReportError(
				TEXT("ApplyAccelerationFactor: Horizontal speed is zero; cannot compute flight time."));
			return;
		}

		// We want the projectile to travel M_Range (which is the total horizontal distance) before exploding.
		// Flight time t = Range / horizontal speed.
		if (M_Range <= 0.0f)
		{
			RTSFunctionLibrary::ReportError(
				TEXT("ApplyAccelerationFactor: M_Range is not positive; cannot compute trajectory."));
			return;
		}
		const float FlightTime = M_Range / HorizontalSpeed;

		// Initial vertical position and velocity
		const float Z0 = CurrentLocation.Z;
		const float Vz = CurrentVelocity.Z;

		// Solve z(t) = Z0 + Vz * t + 0.5 * a_z * t^2 = LowestZValue
		// => a_z = 2 * (LowestZValue - Z0 - Vz * t) / (t^2)
		const float Numerator = LowestZValue - Z0 - Vz * FlightTime;
		const float Denominator = 0.5f * FlightTime * FlightTime;
		if (FMath::IsNearlyZero(Denominator))
		{
			RTSFunctionLibrary::ReportError(
				TEXT("ApplyAccelerationFactor: FlightTime too small; cannot compute gravity."));
			return;
		}
		const float DesiredAccelZ = Numerator / Denominator;

		// Unreal’s default gravity is obtained from the world’s gravity Z (negative value)
		const float DefaultGravityZ = GetWorld()->GetGravityZ();
		if (FMath::IsNearlyZero(DefaultGravityZ))
		{
			RTSFunctionLibrary::ReportError(
				TEXT("ApplyAccelerationFactor: Default gravity is zero; cannot adjust gravity scale."));
			return;
		}

		// GravityScale = DesiredAccelZ / DefaultGravityZ
		// If DesiredAccelZ and DefaultGravityZ are both negative (downward), the scale is positive.
		const float NewGravityScale = DesiredAccelZ / DefaultGravityZ;
		M_ProjectileMovement->ProjectileGravityScale = NewGravityScale;
	}
	if (M_NetShot)
	{
		NetNoteCourse();
	}
}

void AProjectile::SetupTraceChannel(const int NewOwningPlayer)
{
	// Only half of the filter: BuildProjectileTraceParams adds the ignore mask of the owner to every trace.
	M_TraceChannel = FRTSPlayerCollision::GetWeaponTraceChannel(NewOwningPlayer);
}

void AProjectile::HandleTimedExplosion()
{
	// Explode mid air.
	FRotator Rotation = FRotator::ZeroRotator;
	// Arcing shells are timed to land on their target, so a timed explosion just above the landscape is a ground hit.
	ULandscapeImpactDecalSubsystem::RequestImpactDecalBelowExplosion(this, static_cast<float>(M_WeaponCalibre),
	                                                                 GetActorLocation());
	if (M_NetShot)
	{
		NetNoteHit(ERTSNetShellResult::AirBurst, GetActorLocation(), Rotation, ERTSSurfaceType::Air, nullptr);
	}
	SpawnExplosionHandleAOE(GetActorLocation(), Rotation, ERTSSurfaceType::Air, nullptr);

	OnProjectileDormant();
}

// Called when the game starts or when spawned
void AProjectile::BeginPlay()
{
	Super::BeginPlay();
}

void AProjectile::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	Super::EndPlay(EndPlayReason);
	if (const UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_ExplosionTimerHandle);
		World->GetTimerManager().ClearTimer(M_LineTraceTimerHandle);
		World->GetTimerManager().ClearTimer(M_DescentSoundTimerHandle);
		World->GetTimerManager().ClearTimer(M_ArcFallbackTimerHandle);
		World->GetTimerManager().ClearTimer(M_RocketSwingTimerHandle);
		World->GetTimerManager().ClearTimer(M_VerticalRocketStraightTimerHandle);
		World->GetTimerManager().ClearTimer(M_RailwayCannonTransitionTimerHandle);
		World->GetTimerManager().ClearTimer(M_RailRocketTransitionTimerHandle);
		World->GetTimerManager().ClearTimer(M_HomingMissileTimerHandle);
	World->GetTimerManager().ClearTimer(M_BarrageProjectileTimerHandle);
	}
	ResetAsyncTraceState();
	StopDescentSound();
}

void AProjectile::FellOutOfWorld(const UDamageType& DamageType)
{
	if (not M_ProjectilePoolSettings.ProjectileManager.IsValid())
	{
		Super::FellOutOfWorld(DamageType);
		return;
	}
	SetProjectileDormant();
}

void AProjectile::BeginDestroy()
{
	Super::BeginDestroy();
	if (const UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_ExplosionTimerHandle);
		World->GetTimerManager().ClearTimer(M_LineTraceTimerHandle);
		World->GetTimerManager().ClearTimer(M_DescentSoundTimerHandle);
		World->GetTimerManager().ClearTimer(M_ArcFallbackTimerHandle);
		World->GetTimerManager().ClearTimer(M_RocketSwingTimerHandle);
		World->GetTimerManager().ClearTimer(M_VerticalRocketStraightTimerHandle);
		World->GetTimerManager().ClearTimer(M_RailwayCannonTransitionTimerHandle);
		World->GetTimerManager().ClearTimer(M_RailRocketTransitionTimerHandle);
		World->GetTimerManager().ClearTimer(M_HomingMissileTimerHandle);
	World->GetTimerManager().ClearTimer(M_BarrageProjectileTimerHandle);
	}
	ResetAsyncTraceState();
	StopDescentSound();
}

void AProjectile::OnHitActor(
	AActor* HitActor,
	const FVector& HitLocation,
	const FRotator& HitRotation, const ERTSSurfaceType HitSurface, const float DamageMlt,
	const FVehicleModuleDamageEvent* ModuleDamageEvent)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(PrjWp_OnHitActor);
	if (RTSFunctionLibrary::RTSIsValid(HitActor))
	{
		if (M_NetShot)
		{
			NetNoteHit(HitActor->IsA<ALandscapeProxy>() ? ERTSNetShellResult::ExplodedGround :
				ModuleDamageEvent && ModuleDamageEvent->bPenetrated ?
				ERTSNetShellResult::Penetrated : ERTSNetShellResult::ExplodedActor, HitLocation, HitRotation, HitSurface, HitActor);
		}
		M_DamageEvent.HitInfo.Location = HitLocation;
		// The module event resolves module damage once, after the pawn applied the actual hull damage.
		const FDamageEvent& DamageEvent = ModuleDamageEvent != nullptr
			                                  ? static_cast<const FDamageEvent&>(*ModuleDamageEvent)
			                                  : static_cast<const FDamageEvent&>(M_DamageEvent);
		RTS_MAPTEST_DAMAGE_ATTACKER_WEAPON_SCOPE(M_OwningPlayer, M_ProjectileOwner);
		if (HitActor->TakeDamage(M_FullDamage * DamageMlt, DamageEvent, nullptr, this) == 0 && M_ProjectileOwner)
		{
			M_ProjectileOwner->OnProjectileKilledActor(HitActor);
		}
		ApplyRadixiteDamageBehaviour(HitActor);
		ApplyMoltenMetal(HitActor);
		// On vehicles with modules a non-penetrating HE/HEAT chip damages external modules instead of stunning.
		if (not GetIsNonPenetratingVehicleModuleHit(ModuleDamageEvent))
		{
			He_Heat_AttemptStunOnPen(HitActor);
		}
		SpawnExplosionHandleAOE(HitLocation, HitRotation, HitSurface, HitActor);
		OnProjectileDormant();
	}
}

void AProjectile::DamageActorWithShrapnel(AActor* HitActor)
{
	RTS_MAPTEST_DAMAGE_ATTACKER_WEAPON_SCOPE(M_OwningPlayer, M_ProjectileOwner);
	HitActor->TakeDamage(M_ShrapnelDamage, M_DamageEvent, nullptr, this);
}

void AProjectile::ApplyRadixiteDamageBehaviour(AActor* HitActor)
{
	if (M_ShellType != EWeaponShellType::Shell_Radixite)
	{
		return;
	}
	if (not IsValid(HitActor))
	{
		return;
	}

	const bool bHasWeaponDotOverride = M_RadixiteDotTotalDamage > 0.f && M_RadixiteDotDurationSeconds > 0.f;
	if (bHasWeaponDotOverride)
	{
		URadixiteDamageBehaviour::ApplyRadixiteDamageToActor(
			HitActor, M_RadixiteDotDurationSeconds, M_RadixiteDotTotalDamage / M_RadixiteDotDurationSeconds);
		return;
	}

	UBehaviourComp* BehaviourComponent = HitActor->FindComponentByClass<UBehaviourComp>();
	if (not IsValid(BehaviourComponent))
	{
		return;
	}

	const float RadixiteDurationSeconds = GetRadixiteDamageDurationSeconds();
	BehaviourComponent->AddBehaviourWithDuration(URadixiteDamageBehaviour::StaticClass(), RadixiteDurationSeconds);
}

float AProjectile::GetRadixiteDamageDurationSeconds() const
{
	const float WeaponCalibre = static_cast<float>(M_WeaponCalibre);
	const float ClampedCalibre = FMath::Clamp(WeaponCalibre,
	                                          ProjectileFilePrivate::RadixiteDamageConstants::MinCalibreMm,
	                                          ProjectileFilePrivate::RadixiteDamageConstants::MaxCalibreMm);
	const float InterpolationFactor = (ClampedCalibre - ProjectileFilePrivate::RadixiteDamageConstants::MinCalibreMm)
		/ (ProjectileFilePrivate::RadixiteDamageConstants::MaxCalibreMm - ProjectileFilePrivate::RadixiteDamageConstants::MinCalibreMm);
	return FMath::Lerp(ProjectileFilePrivate::RadixiteDamageConstants::MinDurationSeconds,
	                   ProjectileFilePrivate::RadixiteDamageConstants::MaxDurationSeconds,
	                   InterpolationFactor);
}

void AProjectile::ResetGroundFireForLaunch(const FRTSGroundFireSettings& GroundFireSettings)
{
	M_GroundFireSettings = GroundFireSettings;
	bM_HasRequestedGroundFire = false;
}

void AProjectile::SetGroundFireForLaunch(const FRTSGroundFireSettings& GroundFireSettings)
{
	ResetGroundFireForLaunch(GroundFireSettings);
}

void AProjectile::ResetRadixiteDotForLaunch(const float RadixiteDotTotalDamage, const float RadixiteDotDurationSeconds)
{
	M_RadixiteDotTotalDamage = RadixiteDotTotalDamage;
	M_RadixiteDotDurationSeconds = RadixiteDotDurationSeconds;
}

void AProjectile::ResetMoltenMetalForLaunch(const FMoltenMetalSettings& MoltenMetalSettings)
{
	M_MoltenMetal = MoltenMetalSettings;
}

void AProjectile::ApplyMoltenMetal(AActor* HitActor) const
{
	if (not M_MoltenMetal.GetIsEnabled() || not RTSFunctionLibrary::RTSIsValid(HitActor))
	{
		return;
	}
	UMoltenMetalBehaviour::ApplyToVehicle(HitActor, M_MoltenMetal);
}

void AProjectile::TryRequestGroundFire(const FVector& ImpactLocation, const ERTSSurfaceType HitSurface)
{
	if (bM_HasRequestedGroundFire || not M_GroundFireSettings.GetIsEnabled())
	{
		return;
	}
	bM_HasRequestedGroundFire = true;

	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	URTSFireSubsystem* FireSubsystem = World->GetSubsystem<URTSFireSubsystem>();
	if (not IsValid(FireSubsystem))
	{
		return;
	}

	// One landscape trace per incendiary impact: hull hits and timed (Air) bursts burn on the ground below.
	constexpr float GroundTraceUpCm = 100.f;
	constexpr float GroundTraceDownCm = 1500.f;
	FHitResult GroundHit;
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(ProjectileGroundFireTrace), false, this);
	const bool bFoundGround = World->LineTraceSingleByChannel(
		GroundHit,
		ImpactLocation + FVector(0.f, 0.f, GroundTraceUpCm),
		ImpactLocation - FVector(0.f, 0.f, GroundTraceDownCm),
		COLLISION_TRACE_LANDSCAPE,
		QueryParams);
	if (not bFoundGround && HitSurface == ERTSSurfaceType::Air)
	{
		// A real air burst far above the ground leaves nothing burning.
		return;
	}

	const FVector GroundLocation = bFoundGround ? GroundHit.ImpactPoint : ImpactLocation;
	FireSubsystem->RequestGroundFire(M_GroundFireSettings, GroundLocation, M_OwningPlayer);
}

bool AProjectile::GetIsValidWidgetPoolManager() const
{
	if (not M_AnimatedTextWidgetPoolManager.IsValid())
	{
		RTSFunctionLibrary::ReportError("Projectile attempted to get widget pool manager but it is invalid!"
			"\n projectile: " + GetName());
		return false;
	}
	return true;
}

void AProjectile::PostInit_SetupWidgetPoolManager()
{
	M_AnimatedTextWidgetPoolManager = FRTS_Statics::GetVerticalAnimatedTextWidgetPoolManager(this);
}

void AProjectile::SetProjectileDormant()
{
	OnProjectileDormant();
}

void AProjectile::OnProjectileDormant()
{
	if (M_NetShot)
	{
		NetNoteHit(ERTSNetShellResult::Faded, GetActorLocation(), FRotator::ZeroRotator, ERTSSurfaceType::Air, nullptr);
	}
	ResetAsyncTraceState();
	if (not GetIsValidProjectileMovement() || not GetIsValidProjectileManager())
	{
		return;
	}
	SetActorHiddenInGame(true);
	// A hidden pooled projectile kept simulating its Niagara system: every dormant shell in the pool dispatched GPU
	// sims each frame (performance audit). It is hidden already, so stopping it at once changes nothing visible.
	if (GetIsValidNiagara())
	{
		M_NiagaraComponent->DeactivateImmediate();
	}
	M_ProjectileMovement->Velocity = FVector::ZeroVector;
	M_ProjectileMovement->Deactivate();
	M_ProjectileMovement->ProjectileGravityScale = M_DefaultGravityScale;
	StopDescentSound();
	if (const UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_ExplosionTimerHandle);
		World->GetTimerManager().ClearTimer(M_LineTraceTimerHandle);
		World->GetTimerManager().ClearTimer(M_DescentSoundTimerHandle);
		World->GetTimerManager().ClearTimer(M_ArcFallbackTimerHandle);
		World->GetTimerManager().ClearTimer(M_RocketSwingTimerHandle);
		World->GetTimerManager().ClearTimer(M_VerticalRocketStraightTimerHandle);
		World->GetTimerManager().ClearTimer(M_RailwayCannonTransitionTimerHandle);
		World->GetTimerManager().ClearTimer(M_RailRocketTransitionTimerHandle);
		World->GetTimerManager().ClearTimer(M_HomingMissileTimerHandle);
	World->GetTimerManager().ClearTimer(M_BarrageProjectileTimerHandle);
	}
	M_ProjectilePoolSettings.ProjectileManager->OnTankProjectileDormant(M_ProjectilePoolSettings.ProjectileIndex);
}

void AProjectile::OnRestartProjectile(const FVector& NewLocation, const FRotator& LaunchRotation,
                                      const float ProjectileSpeed)
{
	M_NetShot = 0;
	M_NetFlags = 0;
	M_BouncedActorsToIgnore.Reset();
	// Pooled projectiles get a fresh activation identity so reuse never repeats module rolls.
	M_ModuleShotActivationId = ++ProjectileFilePrivate::GProjectileModuleShotSerial;
	M_ModuleImpactOrdinal = 0;
	StopDescentSound();
	SetActorHiddenInGame(false);
	// Move projectile to new location.
	SetActorLocation(NewLocation);
	SetActorRotation(LaunchRotation);
	// Dormant projectiles stop their Niagara system; restart it fresh at the launch location.
	if (GetIsValidNiagara())
	{
		M_NiagaraComponent->Activate(true);
	}
	if (GetIsValidProjectileMovement())
	{
		M_ProjectileMovement->Activate();
		M_ProjectileMovement->ProjectileGravityScale = M_DefaultGravityScale;
		M_ProjectileMovement->bRotationFollowsVelocity = bM_DefaultRotationFollowsVelocity;
		const FVector Direction = LaunchRotation.Vector();
		M_ProjectileMovement->Velocity = Direction * ProjectileSpeed;
		DebugProjectile("Projectile speed: " + FString::SanitizeFloat(ProjectileSpeed));
	}

	M_LastTraceLocation = NewLocation;
	bM_HasLastTraceLocation = true;
}

bool AProjectile::GetIsValidProjectileManager() const
{
	if (M_ProjectilePoolSettings.ProjectileManager.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportError("Projectile attempted to get pool manager but it is invalid!"
		"\n TANK projectile: " + GetName());
	return false;
}

void AProjectile::OnNewDamageType(const ERTSDamageType DamageType)
{
	M_RTSDamageType = DamageType;
	M_DamageEvent.DamageTypeClass = FRTSWeaponHelpers::GetDamageTypeClass(M_RTSDamageType);
}

void AProjectile::PerformAsyncLineTrace()
{
	TRACE_CPUPROFILER_EVENT_SCOPE(PrjWp_AsyncLineTrace);
	if (not GetIsValidProjectileMovement())
	{
		return;
	}

	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}

	if (bM_TraceInFlight)
	{
		return;
	}

	if (not bM_HasLastTraceLocation)
	{
		M_LastTraceLocation = GetActorLocation();
		bM_HasLastTraceLocation = true;
		return;
	}

	// Sample game time; respect dilation.
	const double Now = World->GetTimeSeconds();
	M_LastTraceTime = Now;

	const FVector StartLocation = M_LastTraceLocation;
	const FVector CurrentLocation = GetActorLocation();
	const FVector Dir = M_ProjectileMovement->Velocity.GetSafeNormal();
	constexpr float ForwardTracePaddingUnits = 10.0f;
	const FVector EndLocation = CurrentLocation + (Dir * ForwardTracePaddingUnits);
	M_LastTraceLocation = CurrentLocation;

	DispatchAsyncProjectileTrace(World, StartLocation, EndLocation);
}

void AProjectile::DispatchAsyncProjectileTrace(UWorld* World, const FVector& StartLocation, const FVector& EndLocation)
{
	if (not IsValid(World))
	{
		return;
	}

	const FCollisionQueryParams TraceParams = BuildProjectileTraceParams();

	const int32 TraceRequestId = ++M_TraceRequestId;
	bM_TraceInFlight = true;
	const TWeakObjectPtr<AProjectile> WeakThis(this);
	FTraceDelegate TraceDelegate;
	TraceDelegate.BindLambda(
		[WeakThis, TraceRequestId](const FTraceHandle& TraceHandle, FTraceDatum& TraceDatum)
		{
			if (not WeakThis.IsValid())
			{
				return;
			}

			WeakThis->OnAsyncTraceComplete(TraceHandle, TraceDatum, TraceRequestId);
		});

	if (M_ProjectileTraceRadius > 0.0f)
	{
		World->AsyncSweepByChannel(
			EAsyncTraceType::Single,
			StartLocation,
			EndLocation,
			FQuat::Identity,
			M_TraceChannel,
			FCollisionShape::MakeSphere(M_ProjectileTraceRadius),
			TraceParams,
			FCollisionResponseParams::DefaultResponseParam,
			&TraceDelegate
		);
		return;
	}

	World->AsyncLineTraceByChannel(
		EAsyncTraceType::Single,
		StartLocation,
		EndLocation,
		M_TraceChannel,
		TraceParams,
		FCollisionResponseParams::DefaultResponseParam,
		&TraceDelegate
	);
}

FCollisionQueryParams AProjectile::BuildProjectileTraceParams() const
{
	FCollisionQueryParams TraceParams(FName(TEXT("ProjectileTrace")), false, this);
	TraceParams.bTraceComplex = false;
	TraceParams.bReturnPhysicalMaterial = true;
	// Read per trace: the shell flies through the units of its owner and of whoever is allied with it right now.
	FRTSPlayerCollision::ApplyWeaponIgnoreMask(TraceParams, M_OwningPlayer);
	TraceParams.AddIgnoredActors(M_ActorsToIgnore);
	for (const TWeakObjectPtr<AActor>& IgnoredActor : M_BouncedActorsToIgnore)
	{
		const AActor* Actor = IgnoredActor.Get();
		if (not IsValid(Actor))
		{
			continue;
		}
		TraceParams.AddIgnoredActor(Actor);
	}
	for (const TWeakObjectPtr<UPrimitiveComponent>& IgnoredComponent : M_ComponentsToIgnore)
	{
		const UPrimitiveComponent* Component = IgnoredComponent.Get();
		if (not IsValid(Component))
		{
			continue;
		}
		TraceParams.AddIgnoredComponent(Component);
	}
	return TraceParams;
}

void AProjectile::IgnoreActorAfterBounce(AActor* HitActor)
{
	if (not IsValid(HitActor))
	{
		return;
	}

	M_BouncedActorsToIgnore.AddUnique(TWeakObjectPtr<AActor>(HitActor));
	TArray<AActor*> ChildActors;
	HitActor->GetAllChildActors(ChildActors, true);
	for (AActor* ChildActor : ChildActors)
	{
		if (not IsValid(ChildActor))
		{
			continue;
		}
		M_BouncedActorsToIgnore.AddUnique(TWeakObjectPtr<AActor>(ChildActor));
	}
}

void AProjectile::ResetAsyncTraceState()
{
	++M_TraceRequestId;
	bM_TraceInFlight = false;
	bM_HasLastTraceLocation = false;
	M_LastTraceLocation = FVector::ZeroVector;
}

void AProjectile::OnAsyncTraceComplete(const FTraceHandle& TraceHandle, FTraceDatum& TraceDatum,
                                       const int32 TraceRequestId)
{
	if (TraceRequestId != M_TraceRequestId)
	{
		return;
	}

	bM_TraceInFlight = false;
	if (TryBurstInTrenchBank(TraceDatum) || TraceDatum.OutHits.Num() == 0)
	{
		return;
	}

	const FHitResult& HitResult = TraceDatum.OutHits[0];
	if (not HitResult.GetActor() || not HitResult.GetComponent())
	{
		return;
	}

	TRACE_CPUPROFILER_EVENT_SCOPE(Projectile::SearchArmorCalc);

	AActor* HitActor = nullptr;
	UArmorCalculation* ArmorCalculationComp = FRTSWeaponHelpers::GetArmorAndActorOrParentFromHit(
		HitResult, HitActor);
	if (M_BouncedActorsToIgnore.Contains(TWeakObjectPtr<AActor>(HitActor)))
	{
		return;
	}
	if (IsValid(ArmorCalculationComp))
	{
		if (HandleShieldHit(ArmorCalculationComp, HitResult))
		{
			return;
		}

		OnHitArmorCalcComponent(ArmorCalculationComp, HitResult, HitActor);
		return;
	}
	ERTSSurfaceType SurfaceType = FRTS_PhysicsHelper::GetRTSSurfaceType(HitResult.PhysMaterial);
	if (TryPassThroughWall(HitResult, SurfaceType))
	{
		return;
	}
	// Handle propagation of succesful hit.
	ProjectileHitPropagateNotification(false);
	// Always deals damage; no armor detected.
	HandleHitActorAndClearTimer(
		HitResult.GetActor(),
		HitResult.Location,
		SurfaceType,
		ProjectileFilePrivate::MakeImpactOutwardRotationZ(HitResult), 1.f);
}

bool AProjectile::TryBurstInTrenchBank(const FTraceDatum& TraceDatum)
{
	const UFieldTrenchShellProtectionSettings* const Settings = UFieldTrenchShellProtectionSettings::Get();
	const UWorld* const World = GetWorld();
	if (not Settings->bEarthBankStopsShells || M_WeaponCalibre < Settings->MinCalibreStoppedByBankMm ||
		not IsValid(World) || FRTSNetRole::GetIsConnectedClient(*this))
	{
		return false;
	}
	const FVector FlightEnd = TraceDatum.OutHits.IsEmpty() ? TraceDatum.End : TraceDatum.OutHits[0].Location;
	FFieldTrenchBankHit BankHit;
	if (not FieldTrenchEarthBank::TryFindShellEntry(*World, TraceDatum.Start, FlightEnd, M_OwningPlayer, BankHit) ||
		M_ActorsToIgnore.Contains(BankHit.Trench.Get()))
	{
		return false;
	}
	UE_LOG(LogProjectileWallPass, Verbose, TEXT("RTS_TRENCH_BANK %s burst on %s calibre=%d at %s"), *GetName(),
	       *GetNameSafe(BankHit.Trench.Get()), M_WeaponCalibre, *BankHit.Location.ToCompactString());
	ProjectileHitPropagateNotification(false);
	HandleHitActorAndClearTimer(BankHit.Trench.Get(), BankHit.Location, ERTSSurfaceType::Sand,
	                            FRotationMatrix::MakeFromZ(BankHit.Normal).Rotator(), 1.f);
	return true;
}

bool AProjectile::GetIsWallPunchingShell(const EWeaponShellType ShellType)
{
	switch (ShellType)
	{
	case EWeaponShellType::Shell_AP:
	case EWeaponShellType::Shell_APHE:
	case EWeaponShellType::Shell_APHEBC:
	case EWeaponShellType::Shell_APCR:
	case EWeaponShellType::Shell_Railgun:
		return true;
	default:
		return false;
	}
}

UWallHoleDamageComponent* AProjectile::FindPassThroughWall(const FHitResult& HitResult)
{
	const AActor* const HitActor = HitResult.GetActor();
	if (not IsValid(HitActor))
	{
		return nullptr;
	}
	TInlineComponentArray<UWallHoleDamageComponent*> WallComponents(HitActor);
	UWallHoleDamageComponent* OnlyPassThroughWall = nullptr;
	int32 PassThroughWallCount = 0;
	for (UWallHoleDamageComponent* const WallComponent : WallComponents)
	{
		if (not IsValid(WallComponent) || not WallComponent->GetLetsShellsPassThrough())
		{
			continue;
		}
		if (WallComponent->GetWallMeshComponent() == HitResult.GetComponent())
		{
			return WallComponent;
		}
		OnlyPassThroughWall = WallComponent;
		++PassThroughWallCount;
	}
	// The collision may sit on another component than the mesh the holes are drawn on.
	return PassThroughWallCount == 1 ? OnlyPassThroughWall : nullptr;
}

bool AProjectile::TryPassThroughWall(const FHitResult& HitResult, const ERTSSurfaceType SurfaceType)
{
	UWallHoleDamageComponent* const Wall = FindPassThroughWall(HitResult);
	if (Wall == nullptr || not GetIsValidProjectileMovement())
	{
		return false;
	}
	const FVector Direction = M_ProjectileMovement->Velocity.GetSafeNormal();
	// Any shell flies through an opening that is already there, without touching the wall; a wall that is the target
	// is always struck, or fire aimed at its few aim points would sail through their holes and never bring it down.
	const bool bIsAimedAtWall = M_LaunchTargetActor.Get() == HitResult.GetActor();
	if (not bIsAimedAtWall && Wall->GetIsOpenThroughAt(HitResult.ImpactPoint, Direction))
	{
		UE_LOG(LogProjectileWallPass, Verbose, TEXT("RTS_WALL_PASS %s through opening in %s at %s"), *GetName(),
		       *GetNameSafe(HitResult.GetActor()), *HitResult.ImpactPoint.ToCompactString());
		ContinueThroughWall(HitResult);
		return true;
	}
	if (not bM_CanPunchThroughWalls)
	{
		return false;
	}
	AActor* const WallActor = HitResult.GetActor();
	ProjectileHitPropagateNotification(false);
	// The wall cuts its hole from this damage; the shell flies on only when that hole goes through.
	// The struck mesh routes the hit on actors with several hole components; the wall reads the shot direction from
	// this projectile's velocity.
	M_DamageEvent.HitInfo.Location = HitResult.ImpactPoint;
	M_DamageEvent.HitInfo.Component = HitResult.GetComponent();
	{
		RTS_MAPTEST_DAMAGE_ATTACKER_WEAPON_SCOPE(M_OwningPlayer, M_ProjectileOwner);
		if (WallActor->TakeDamage(M_FullDamage, M_DamageEvent, nullptr, this) == 0 && M_ProjectileOwner)
		{
			M_ProjectileOwner->OnProjectileKilledActor(WallActor);
		}
	}
	// Pooled: the next launch must not route its hits by this wall's mesh.
	M_DamageEvent.HitInfo.Component = nullptr;
	const FRotator ImpactRotation = ProjectileFilePrivate::MakeImpactOutwardRotationZ(HitResult);
	const bool bIsThrough = IsValid(Wall) && Wall->GetIsOpenThroughAt(HitResult.ImpactPoint, Direction);
	UE_LOG(LogProjectileWallPass, Verbose, TEXT("RTS_WALL_PASS %s punched %s calibre=%d shell=%d through=%d at %s"),
	       *GetName(), *GetNameSafe(WallActor), M_WeaponCalibre, static_cast<int32>(M_ShellType), bIsThrough ? 1 : 0, *HitResult.ImpactPoint.ToCompactString());
	if (not bIsThrough)
	{
		// The wall already took the damage: explode here without hitting it again.
		if (M_NetShot)
		{
			NetNoteContact(ERTSNetShellResult::ExplodedActor, HitResult);
		}
		SpawnExplosionHandleAOE(HitResult.Location, ImpactRotation, SurfaceType, WallActor);
		OnProjectileDormant();
		GetWorld()->GetTimerManager().ClearTimer(M_LineTraceTimerHandle);
		return true;
	}
	// Concrete dust and sound where it went in; no blast, the shell is still flying.
	if (M_ProjectileOwner)
	{
		M_ProjectileOwner->CreateWeaponImpact(HitResult.ImpactPoint, SurfaceType, ImpactRotation);
	}
	M_ArmorPen *= ProjectileFilePrivate::WallPassThroughConstants::ArmorPenCarryOver;
	M_ArmorPenAtMaxRange *= ProjectileFilePrivate::WallPassThroughConstants::ArmorPenCarryOver;
	M_FullDamage *= ProjectileFilePrivate::WallPassThroughConstants::DamageCarryOver;
	ContinueThroughWall(HitResult);
	return true;
}

void AProjectile::ContinueThroughWall(const FHitResult& HitResult)
{
	if (M_NetShot)
	{
		NetNoteContact(ERTSNetShellResult::PassedWall, HitResult);
	}
	// Only the struck wall mesh, for the rest of the flight: other actors (a wall behind) still stop or hole the shell.
	// A path that would cross another leg of the same mesh (corner walls) never gets here (GetIsOpenThroughAt).
	M_ComponentsToIgnore.AddUnique(TWeakObjectPtr<UPrimitiveComponent>(HitResult.GetComponent()));
	// The trace that found the wall already ran on to where the shell is now; trace that stretch again without the
	// wall, or a unit right behind it is never hit.
	M_LastTraceLocation = HitResult.ImpactPoint;
	bM_HasLastTraceLocation = true;
}

bool AProjectile::HandleShieldHit(UArmorCalculation* ArmorCalculation, const FHitResult& HitResult)
{
	if (not IsValid(ArmorCalculation))
	{
		return false;
	}

	UShieldComponent* ShieldComponent = ArmorCalculation->GetShieldComponent();
	UPrimitiveComponent* HitComponent = HitResult.GetComponent();
	if (not IsValid(ShieldComponent) || not IsValid(HitComponent) ||
		HitComponent != ShieldComponent->GetShieldMeshComponent())
	{
		return false;
	}

	const TWeakObjectPtr<UPrimitiveComponent> ShieldMeshToIgnore(HitComponent);
	FShieldDamageRequest DamageRequest;
	DamageRequest.BaseDamage = M_FullDamage;
	DamageRequest.RangeAdjustedArmorPenetration = GetArmorPenAtRange();
	DamageRequest.ShellType = M_ShellType;
	DamageRequest.DamageSource = EShieldDamageSource::Projectile;
	DamageRequest.ImpactLocation = HitResult.ImpactPoint;

	const EShieldDamageResult DamageResult = ShieldComponent->ApplyShieldDamage(DamageRequest);
	if (DamageResult == EShieldDamageResult::NotHandled)
	{
		return false;
	}

	if (DamageResult == EShieldDamageResult::PassThrough)
	{
		if (ShieldMeshToIgnore.IsValid())
		{
			M_ComponentsToIgnore.AddUnique(ShieldMeshToIgnore);
		}
		return true;
	}

	ProjectileHitPropagateNotification(false);
	if (M_NetShot)
	{
		NetNoteContact(ERTSNetShellResult::ShieldAbsorbed, HitResult);
	}
	SpawnShieldAbsorbedImpact(HitResult.ImpactPoint, ProjectileFilePrivate::MakeImpactOutwardRotationZ(HitResult));
	OnProjectileDormant();
	return true;
}

void AProjectile::SpawnShieldAbsorbedImpact(const FVector& Location, const FRotator& ImpactRotation) const
{
	if (M_ProjectileOwner != nullptr)
	{
		M_ProjectileOwner->CreateWeaponImpact(Location, ERTSSurfaceType::Air, ImpactRotation);
		return;
	}

	const FRTSSurfaceImpactData* ImpactData = ProjectileFilePrivate::FindImpactData(M_ImpactVfx, ERTSSurfaceType::Air);
	if (ImpactData == nullptr)
	{
		ProjectileFilePrivate::ReportMissingSurface(this, ERTSSurfaceType::Air);
		return;
	}

	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}

	ProjectileFilePrivate::PlayNiagaraAt(World, ImpactData->ImpactEffect, Location, ImpactRotation, M_ImpactScale);
	UFarLaunchAudioSubsystem::PlayImpactSoundAtLocation(World, ImpactData->ImpactSound, Location, M_ImpactAttenuation,
	                                                    M_ImpactConcurrency);
}


float AProjectile::CalculateImpactAngle(const FVector& Velocity, const FVector& ImpactNormal) const
{
	FVector ImpactDirection = Velocity.GetSafeNormal();
	float DotProduct = FVector::DotProduct(ImpactDirection, ImpactNormal);
	float ClampedDot = FMath::Clamp(DotProduct, -1.0f, 1.0f); // Prevent NaN from Acos
	float ImpactAngleRadians = FMath::Acos(ClampedDot);
	return FMath::RadiansToDegrees(ImpactAngleRadians);
}

void AProjectile::HandleProjectileBounce(const FHitResult& HitResult, const EArmorPlate PlateHit, AActor* HitActor,
                                         const FRotator& HitRotation, const FVehicleModuleDamageEvent* ModuleDamageEvent)
{
	if (not GetIsValidProjectileMovement())
	{
		return;
	}
	if (OnBounce_HandleHeHeatModuleDamage(HitResult.Location, PlateHit, HitActor, HitRotation, ModuleDamageEvent))
	{
		// The HE or HEAT bounce already spawned explosion, damaged actor and modules and set to dormant.
		return;
	}
	IgnoreActorAfterBounce(HitActor);
	// Non-penetrating hit without hull damage: external modules roll once.
	if (ModuleDamageEvent != nullptr)
	{
		ModuleDamageEvent->ApplyModuleDamageWithoutHullDamage();
	}
	ProjectileHitPropagateNotification(true);

	// Reflect the velocity based on the hit normal
	const FVector ReflectedVelocity = FVector::VectorPlaneProject(M_ProjectileMovement->Velocity,
	                                                              HitResult.ImpactNormal).
		GetSafeNormal();
	const float VelocityScale = M_ProjectileMovement->Velocity.Size();

	// Update projectile's position and rotation
	SetActorLocation(HitResult.ImpactPoint);
	SetActorRotation(ReflectedVelocity.Rotation());
	M_ProjectileMovement->Velocity = ReflectedVelocity * VelocityScale;

	// Spawn bounce effects
	if (M_NetShot)
	{
		NetNoteContact(ERTSNetShellResult::Bounced, HitResult);
	}
	SpawnBounce(HitResult.ImpactPoint, ReflectedVelocity.Rotation());

	// Reduce armor penetration
	const float Divider = DeveloperSettings::GameBalance::Weapons::Projectiles::AmorPenBounceDivider;
	M_ArmorPen /= Divider;
	M_ArmorPenAtMaxRange /= Divider;

	// Decrement remaining bounces
	M_MaxBounces--;
	if (M_MaxBounces <= 0)
	{
		GetWorld()->GetTimerManager().ClearTimer(M_LineTraceTimerHandle);
	}
}

void AProjectile::HandleHitActorAndClearTimer(AActor* HitActor, const FVector& HitLocation,
                                              const ERTSSurfaceType HitSurface, const FRotator& HitRotation,
                                              const float DamageMlt, const FVehicleModuleDamageEvent* ModuleDamageEvent)
{
	OnHitActor(HitActor, HitLocation, HitRotation, HitSurface, DamageMlt, ModuleDamageEvent);
	GetWorld()->GetTimerManager().ClearTimer(M_LineTraceTimerHandle);
}


void AProjectile::SpawnExplosionHandleAOE(const FVector& Location, const FRotator& HitRotation,
                                          const ERTSSurfaceType HitSurface, AActor* HitActor)
{
	if (GetIsValidCameraShakeSubsystem())
	{
		FRTSCameraShakeRequest ShakeRequest;
		ShakeRequest.M_EventType = ERTSCameraShakeEventType::Explosion;
		ShakeRequest.M_CalibreMm = M_WeaponCalibre;
		ShakeRequest.M_WorldLocation = Location;
		M_CameraShakeSubsystem->RequestExplosionShake(ShakeRequest);
	}

	// Before the impact-data check: a surface without impact VFX must still burn.
	const bool bCopy = FRTSNetRole::GetIsConnectedClient(*this);
	if (not bCopy)
	{
		TryRequestGroundFire(Location, HitSurface);
		UPurpleDeathGrowthSubsystem::NoteExplosion(this, Location, static_cast<float>(M_WeaponCalibre));
	}
	// Shells above 15 mm leave a crater, but only on a landscape (HitRotation's Z axis is the impact normal).
	ULandscapeImpactDecalSubsystem::RequestImpactDecal(this, static_cast<float>(M_WeaponCalibre), Location,
	                                                   HitRotation.Quaternion().GetUpVector(), HitActor);

	// Resolve impact data once.
	const FRTSSurfaceImpactData* const Data = ProjectileFilePrivate::FindImpactData(M_ImpactVfx, HitSurface);
	if (!Data)
	{
		ProjectileFilePrivate::ReportMissingSurface(this, HitSurface);
		return;
	}
	if (not bCopy)
	{
		HandleAoe(Location, HitActor);
		// HE of 75 mm and up throws the soldiers around the impact flat; the splash above still does the damage.
		FHEShellKnockdown::KnockDown(GetWorld(), Location, M_ShellType, M_WeaponCalibre, M_OwningPlayer);
	}

	// Normal pooled path:
	if (M_ProjectileOwner)
	{
		M_ProjectileOwner->CreateWeaponImpact(Location, HitSurface, HitRotation);
		return;
	}

	// Fallback (no owner → non-pooled).
	if (UWorld* World = GetWorld())
	{
		ProjectileFilePrivate::PlayNiagaraAt(World, Data->ImpactEffect, Location, FRotator::ZeroRotator, M_ImpactScale);
		UFarLaunchAudioSubsystem::PlayImpactSoundAtLocation(World, Data->ImpactSound, Location, M_ImpactAttenuation,
		                                                    M_ImpactConcurrency);
	}
}

void AProjectile::SpawnBounce(const FVector& Location, const FRotator& BounceDirection) const
{
	// Forward to owner’s pooled bounce player (VFX + SFX).
	const bool bValidOwner = IsValid(M_ProjectileOwner);
	if (bValidOwner)
	{
		M_ProjectileOwner->CreateWeaponNonPenVfx(Location, BounceDirection, false);
	}

	if (UWorld* World = GetWorld())
	{
		if (not bValidOwner)
		{
			ProjectileFilePrivate::PlayNiagaraAt(World, M_BounceVfx, Location, BounceDirection, M_BounceScale);
		}
		UFarLaunchAudioSubsystem::PlayImpactSoundAtLocation(World, M_BounceSound, Location, M_ImpactAttenuation,
		                                                    M_ImpactConcurrency,
		                                                    UFarLaunchAudioSubsystem::GetBounceVolumeMultiplier(
			                                                    static_cast<float>(M_WeaponCalibre)));
	}
}


void AProjectile::OnHitArmorCalcComponent(UArmorCalculation* ArmorCalculation, const FHitResult& HitResult,
                                          AActor* HitActor)
{
	if (M_RTSDamageType == ERTSDamageType::Kinetic)
	{
		ArmorCalc_KineticProjectile(ArmorCalculation, HitResult, HitActor);
	}
	else
	{
		ArmorCalc_FireProjectile(ArmorCalculation, HitResult, HitActor);
	}
}

bool AProjectile::GetCanArmorOverPenetrate(const float EffectiveArmor, const float AdjustedArmorPen) const
{
	if (not bM_CanArmorOverPenetrate || AdjustedArmorPen <= KINDA_SMALL_NUMBER)
	{
		return false;
	}

	const float ArmorPenPercentageNeededToPenetrate = EffectiveArmor / AdjustedArmorPen;
	return ArmorPenPercentageNeededToPenetrate <= M_FloorArmorPenPercentageNeededAllowOverpen;
}

bool AProjectile::GetIsArmorOvermatched(const float PenAtImpact, const float EffectiveArmor, const float ShellDamage,
                                        const float TargetMaxHealth)
{
	using namespace DeveloperSettings::GameBalance::Weapons::ArmorAndModules;
	if (EffectiveArmor <= KINDA_SMALL_NUMBER || TargetMaxHealth <= KINDA_SMALL_NUMBER)
	{
		return false;
	}
	return PenAtImpact >= OvermatchPenToEffectiveArmorRatio * EffectiveArmor
		&& ShellDamage >= OvermatchMinDamageShareOfMaxHealth * TargetMaxHealth;
}

float AProjectile::GetKineticPenDamageMlt(AActor* HitActor, const EArmorPlate PlateHit, const float PenAtImpact,
                                          const float EffectiveArmor, bool& bOutArmorDestroyed, bool& bOutAmmoDetonation) const
{
	using namespace DeveloperSettings::GameBalance::Weapons::ArmorAndModules;
	bOutArmorDestroyed = false;
	bOutAmmoDetonation = false;
	const EArmorPlateDamageType PlateSide = Global_GetDamageTypeFromPlate(PlateHit);
	const float* const PlateDamageMlt = PlateTypeToKineticPenDamageMlt.Find(PlateSide);
	const float DamageMlt = PlateDamageMlt != nullptr ? *PlateDamageMlt : 1.f;

	ATankMaster* const Tank = Cast<ATankMaster>(HitActor);
	if (not IsValid(Tank) || not IsValid(Tank->GetHealthComponent()) || not Tank->IsUnitAlive()
		|| M_FullDamage <= KINDA_SMALL_NUMBER || not ACPPGameState::GetIsRealisticVehicleBalance(this))
	{
		return DamageMlt;
	}

	if (GetIsArmorOvermatched(PenAtImpact, EffectiveArmor, M_FullDamage, Tank->GetHealthComponent()->GetMaxHealth()))
	{
		bOutArmorDestroyed = true;
		bOutAmmoDetonation = StartOvermatchDeath(*Tank, PlateSide);
		return GetLethalDamageMlt(*Tank, DamageMlt);
	}

	const float* const DetonationChance = PlateTypeToAmmoDetonationChance.Find(PlateSide);
	if (DetonationChance == nullptr || M_WeaponCalibre < AmmoDetonationMinCalibreMm
		|| FMath::FRand() >= *DetonationChance || not Tank->StartAmmoDetonation())
	{
		return DamageMlt;
	}
	bOutAmmoDetonation = true;
	return GetLethalDamageMlt(*Tank, DamageMlt);
}

bool AProjectile::StartOvermatchDeath(ATankMaster& Tank, const EArmorPlateDamageType PlateSide)
{
	using namespace DeveloperSettings::GameBalance::Weapons::ArmorAndModules;
	if (PlateSide != EArmorPlateDamageType::DamageFront)
	{
		return false;
	}
	const float DeathRoll = FMath::FRand();
	if (DeathRoll < OvermatchRegularDeathChance)
	{
		return false;
	}
	// The other half splits evenly; a tank with that effect turned off falls back to the regular death.
	constexpr float AmmoDetonationShareOfSpecialDeaths = 0.5f;
	const float AmmoDetonationRollLimit = OvermatchRegularDeathChance
		+ (1.f - OvermatchRegularDeathChance) * AmmoDetonationShareOfSpecialDeaths;
	if (DeathRoll < AmmoDetonationRollLimit)
	{
		return Tank.StartAmmoDetonation();
	}
	Tank.StartFuelDetonation();
	return false;
}

float AProjectile::GetLethalDamageMlt(const ATankMaster& Tank, const float DamageMlt) const
{
	// Twice the max health outlasts any damage reduction; the health component only applies what the tank had left.
	const float LethalDamage = 2.f * Tank.GetHealthComponent()->GetMaxHealth();
	return FMath::Max(DamageMlt, LethalDamage / M_FullDamage);
}

void AProjectile::OnOverPenetratingArmorHit(AActor* HitActor, const FHitResult& HitResult,
                                            const ERTSSurfaceType HitSurface,
                                            const FRotator& HitRotation, const float DamageMlt,
                                            const FVehicleModuleDamageEvent* ModuleDamageEvent)
{
	if (not RTSFunctionLibrary::RTSIsValid(HitActor))
	{
		return;
	}

	M_DamageEvent.HitInfo.Location = HitResult.Location;
	// One receipt per victim; the event carries the global overpenetration energy factor.
	const FDamageEvent& DamageEvent = ModuleDamageEvent != nullptr
		                                  ? static_cast<const FDamageEvent&>(*ModuleDamageEvent)
		                                  : static_cast<const FDamageEvent&>(M_DamageEvent);
	{
		RTS_MAPTEST_DAMAGE_ATTACKER_WEAPON_SCOPE(M_OwningPlayer, M_ProjectileOwner);
		if (HitActor->TakeDamage(M_FullDamage * DamageMlt, DamageEvent, nullptr, this) == 0 && M_ProjectileOwner)
		{
			M_ProjectileOwner->OnProjectileKilledActor(HitActor);
		}
	}
	ApplyRadixiteDamageBehaviour(HitActor);
	ApplyMoltenMetal(HitActor);
	if (M_NetShot)
	{
		NetNoteHit(ERTSNetShellResult::OverPenetrated, HitResult.Location, HitRotation, HitSurface, HitActor);
	}
	SpawnExplosionHandleAOE(HitResult.Location, HitRotation, HitSurface, HitActor);
	M_ActorsToIgnore.AddUnique(HitActor);
	M_ArmorPen *= M_PostPenArmorPenCarryOver;
	M_ArmorPenAtMaxRange *= M_PostPenArmorPenCarryOver;
}

float AProjectile::GetElectricArmorDamageMlt(const UArmorCalculation& ArmorCalculation, const EArmorPlate PlateHit,
                                             const FVector& HitLocation) const
{
	if (M_ShellType != EWeaponShellType::Shell_HEAT)
	{
		return 1.f;
	}
	UElectricArmorComponent* const ElectricArmor = ArmorCalculation.GetElectricArmorComponent();
	// Optional: only the few vehicles with charged plates have it.
	if (not IsValid(ElectricArmor))
	{
		return 1.f;
	}
	return ElectricArmor->TryDischargeAgainstHeat(PlateHit, HitLocation);
}

void AProjectile::ArmorCalc_KineticProjectile(UArmorCalculation* ArmorCalculation, const FHitResult& HitResult,
                                              AActor* HitActor)
{
	float RawArmorValue = 0.0f;
	float AdjustedArmorPen = GetArmorPenAtRange();
	const FVector Velocity = M_ProjectileMovement->Velocity;
	EArmorPlate PlateHit = EArmorPlate::Plate_Front;
	int32 PlateRegistrationId = INDEX_NONE;
	const float EffectiveArmor = ArmorCalculation->GetEffectiveArmorOnHit(
		HitResult.Component, HitResult.Location, Velocity,
		HitResult.ImpactNormal, RawArmorValue, AdjustedArmorPen, PlateHit, PlateRegistrationId);
	const bool bShouldBounce = (EffectiveArmor >= AdjustedArmorPen) &&
	(M_ArmorPen < DeveloperSettings::GameBalance::Weapons::Projectiles::AllowPenRegardlessOfAngleFactor *
		RawArmorValue);
	// Charged plates only spend a charge on a jet that would go through.
	const float ElectricDamageMlt = bShouldBounce
		                                ? 1.f
		                                : GetElectricArmorDamageMlt(*ArmorCalculation, PlateHit, HitResult.Location);
	const bool bJetBrokenUp = ElectricDamageMlt < 1.f;
	const bool bOverpenetrating = not bShouldBounce && not bJetBrokenUp
		&& GetCanArmorOverPenetrate(EffectiveArmor, AdjustedArmorPen);
	// Existing penetration result is reused; module damage resolves exactly once for this impact.
	FVehicleModuleDamageEvent ModuleDamageEvent = MakeKineticModuleDamageEvent(
		ArmorCalculation, HitResult, PlateHit, PlateRegistrationId, EffectiveArmor, not bShouldBounce,
		bOverpenetrating);
	ModuleDamageEvent.ProjectileBaseDamage *= ElectricDamageMlt;
#if RTS_WITH_MAP_TESTS
	// The hit is reported after its damage landed, so the report carries the health the victim really lost.
	const bool bReportHitForMapTests = FProjectileMapTestHooks::GetHasListeners();
	FMapTestArmorHitReport MapTestHitReport;
	if (bReportHitForMapTests)
	{
		MapTestHitReport.ShellLaunchId = FProjectileMapTestHooks::GetShellLaunchId(this);
		MapTestHitReport.WeaponOwner = IsValid(M_ProjectileOwner) ? M_ProjectileOwner->GetWeaponOwnerObject() : nullptr;
		MapTestHitReport.WeaponName = IsValid(M_ProjectileOwner)
			                              ? M_ProjectileOwner->GetRawWeaponData().WeaponName
			                              : EWeaponName::DEFAULT_WEAPON;
		MapTestHitReport.HitActor = HitActor;
		MapTestHitReport.HitActorUniqueId = IsValid(HitActor) ? HitActor->GetUniqueID() : 0;
		MapTestHitReport.ShellType = M_ShellType;
		MapTestHitReport.WeaponCalibre = M_WeaponCalibre;
		MapTestHitReport.PlateHit = PlateHit;
		MapTestHitReport.RawArmor = RawArmorValue;
		MapTestHitReport.EffectiveArmor = EffectiveArmor;
		MapTestHitReport.PenAtImpact = AdjustedArmorPen;
		MapTestHitReport.ShellDamage = M_FullDamage;
		MapTestHitReport.HealthBefore = FProjectileMapTestHooks::GetHealthOrZero(HitActor);
	}
	const TWeakObjectPtr<AActor> MapTestHitActor(HitActor);
	auto BroadcastMapTestHit = [&MapTestHitReport, &MapTestHitActor, bReportHitForMapTests](
		const EMapTestArmorHitVerdict Verdict, const float DamageMlt)
	{
		if (not bReportHitForMapTests)
		{
			return;
		}
		MapTestHitReport.Verdict = Verdict;
		MapTestHitReport.DamageMlt = DamageMlt;
		MapTestHitReport.HealthAfter = FProjectileMapTestHooks::GetHealthOrZero(MapTestHitActor.Get());
		FProjectileMapTestHooks::OnArmorHit().Broadcast(MapTestHitReport);
	};
#endif
	if (bShouldBounce)
	{
		HandleProjectileBounce(HitResult, PlateHit, HitActor, ProjectileFilePrivate::MakeImpactOutwardRotationZ(HitResult),
		                       &ModuleDamageEvent);
#if RTS_WITH_MAP_TESTS
		BroadcastMapTestHit(EMapTestArmorHitVerdict::Bounce, 0.f);
#endif
		return;
	}
	if constexpr (DeveloperSettings::Debugging::GWeapon_ArmorPen_Compile_DebugSymbols)
	{
		DebugArmorHit(RawArmorValue, EffectiveArmor, AdjustedArmorPen, HitResult.Location, not bShouldBounce);
	}
	bool bArmorDestroyed = false;
	bool bAmmoDetonation = false;
	// A broken jet neither overmatches the plate nor reaches the ammunition.
	const float ArmorDamageMlt = bJetBrokenUp
		                             ? ElectricDamageMlt
		                             : GetKineticPenDamageMlt(HitActor, PlateHit, AdjustedArmorPen, EffectiveArmor,
		                                                      bArmorDestroyed, bAmmoDetonation);
	const float DamageMlt = ArmorDamageMlt * FCryoChill::GetPenetrationDamageMlt(HitActor, M_BrittleTargetDamageMlt);
	if (M_NetShot)
	{
		M_NetFlags = bArmorDestroyed ? RTSWeaponReplay::Overmatch + uint8(bAmmoDetonation)
			: uint8(PlateHit) + (bAmmoDetonation ? RTSWeaponReplay::AmmoOffset : 0);
	}
	if (bArmorDestroyed)
	{
		OnArmorDestroyed_DisplayText(HitResult.Location);
	}
	else
	{
		OnArmorPen_DisplayText(HitResult.Location, PlateHit);
	}
	ProjectileHitPropagateNotification(false);
#if RTS_WITH_MAP_TESTS
	EMapTestArmorHitVerdict MapTestPenVerdict = bOverpenetrating
		                                            ? EMapTestArmorHitVerdict::OverPenetration
		                                            : EMapTestArmorHitVerdict::Penetration;
	if (bArmorDestroyed)
	{
		MapTestPenVerdict = EMapTestArmorHitVerdict::ArmorDestroyed;
	}
	else if (bReportHitForMapTests)
	{
		// A flank ammo detonation returns the lethal multiplier (twice the max health) without destroying the armor.
		const UHealthComponent* const MapTestHealth = IsValid(HitActor)
			                                              ? HitActor->FindComponentByClass<UHealthComponent>()
			                                              : nullptr;
		if (IsValid(MapTestHealth) && M_FullDamage * DamageMlt >= 2.f * MapTestHealth->GetMaxHealth() - KINDA_SMALL_NUMBER)
		{
			MapTestPenVerdict = EMapTestArmorHitVerdict::FlankAmmoDetonation;
		}
	}
#endif

	const ERTSSurfaceType SurfaceTypeHit = FRTS_PhysicsHelper::GetRTSSurfaceType(HitResult.PhysMaterial);
	if (bOverpenetrating)
	{
		OnOverPenetratingArmorHit(HitActor, HitResult, SurfaceTypeHit, ProjectileFilePrivate::MakeImpactOutwardRotationZ(HitResult),
		                          DamageMlt, &ModuleDamageEvent);
		OnArmorOverPen_DisplayText(HitResult.Location);
		if (M_ProjectileMovement)
		{
			M_ProjectileMovement->MaxSpeed *=
				DeveloperSettings::GameBalance::Weapons::RailGun::OverPenProjectileSpeedMlt;
		}
#if RTS_WITH_MAP_TESTS
		BroadcastMapTestHit(MapTestPenVerdict, DamageMlt);
#endif
		return;
	}

	HandleHitActorAndClearTimer(
		HitActor,
		HitResult.Location,
		SurfaceTypeHit,
		ProjectileFilePrivate::MakeImpactOutwardRotationZ(HitResult), DamageMlt, &ModuleDamageEvent);
#if RTS_WITH_MAP_TESTS
	BroadcastMapTestHit(MapTestPenVerdict, DamageMlt);
#endif
}

FVehicleModuleDamageEvent AProjectile::MakeKineticModuleDamageEvent(
	UArmorCalculation* ArmorCalculation,
	const FHitResult& HitResult,
	const EArmorPlate PlateHit,
	const int32 PlateRegistrationId,
	const float EffectiveArmor,
	const bool bPenetrated,
	const bool bOverpenetrating)
{
	FVehicleModuleBallisticHit BallisticHit;
	BallisticHit.ArmorCalculation = ArmorCalculation;
	BallisticHit.HitLocation = HitResult.Location;
	BallisticHit.PlateHit = PlateHit;
	BallisticHit.PlateRegistrationId = PlateRegistrationId;
	BallisticHit.EffectiveArmor = EffectiveArmor;
	BallisticHit.ProjectileBaseDamage = M_FullDamage;
	BallisticHit.ProjectileCalibre = M_WeaponCalibre;
	BallisticHit.bPenetrated = bPenetrated;
	BallisticHit.bOverpenetrating = bOverpenetrating;
	BallisticHit.ShellType = M_ShellType;
	BallisticHit.ShotActivationId = M_ModuleShotActivationId;
	// Each impact of one launch (e.g. overpenetrating several victims) gets its own roll identity.
	BallisticHit.ImpactOrdinal = ++M_ModuleImpactOrdinal;
	return FVehicleModuleDamageEvent::MakeBallisticEvent(BallisticHit, M_DamageEvent.DamageTypeClass);
}

void AProjectile::ArmorCalc_FireProjectile(UArmorCalculation* ArmorCalculation, const FHitResult& HitResult,
                                           AActor* HitActor)
{
	ProjectileHitPropagateNotification(false);

	const ERTSSurfaceType SurfaceTypeHit = FRTS_PhysicsHelper::GetRTSSurfaceType(HitResult.PhysMaterial);
	constexpr float DamageMlt = 1.f;
	HandleHitActorAndClearTimer(
		HitActor,
		HitResult.Location,
		SurfaceTypeHit,
		ProjectileFilePrivate::MakeImpactOutwardRotationZ(HitResult), DamageMlt);
}

void AProjectile::ProjectileHitPropagateNotification(const bool bBounced)
{
	if (bM_AlreadyNotified || not FRTSPlayers::IsHumanPlayer(M_OwningPlayer)
		|| ((FRTSPlayerStates::NetworkWorlds && FRTSNetRole::GetIsNetworkedMatch(GetWorld())) && not FRTSPlayerStates::IsLocalPlayer(this, M_OwningPlayer)))
	{
		// no proagation and hence voice lines if owning player is 1.
		return;
	}
	bM_AlreadyNotified = true;
	if (M_ProjectileOwner)
	{
		M_ProjectileOwner->OnProjectileHit(bBounced);
	}
}

bool AProjectile::DecideIsDrawnByTankShellTrailBatcher(const EProjectileNiagaraSystem Type) const
{
	if (Type != EProjectileNiagaraSystem::TankShell || not M_ProjectilePoolSettings.ProjectileManager.IsValid())
	{
		return false;
	}
	// Infantry projectiles keep the shell effect they had (the weapon state is created inside the weapon actor); barrage shells have no weapon state and count as guns.
	if (IsValid(M_ProjectileOwner) && M_ProjectileOwner->GetTypedOuter<AInfantryWeaponMaster>() != nullptr)
	{
		return false;
	}
	const UTankShellTrailBatcher* TrailBatcher = M_ProjectilePoolSettings.ProjectileManager->GetTankShellTrailBatcher();
	return IsValid(TrailBatcher) && TrailBatcher->GetIsDrawingTankShells();
}

void AProjectile::SetupNiagaraWithPrjVfxSettings(const FProjectileVfxSettings& NewSettings)
{
	bM_IsDrawnByTankShellTrailBatcher = DecideIsDrawnByTankShellTrailBatcher(NewSettings.ProjectileNiagaraSystem);
	if (bM_IsDrawnByTankShellTrailBatcher)
	{
		// The trail batcher draws this shell; the restart just activated the shell's own system, stop it again.
		if (GetIsValidNiagara())
		{
			M_NiagaraComponent->DeactivateImmediate();
		}
		M_ProjectileVfxSettings = NewSettings;
		return;
	}
	if (UNiagaraSystem* System = GetSystemFromType(NewSettings.ProjectileNiagaraSystem))
	{
		const bool bSetSystemCauseInvalid = !IsValid(M_NiagaraComponent->GetAsset());
		if (bSetSystemCauseInvalid || System != M_NiagaraComponent->GetAsset())
		{
			M_NiagaraComponent->SetAsset(System);
			DebugProjectile("Niagara system changed: " + System->GetName());
		}

		// For AttachedRockets this will make sure the effect is not too large.
		ScaleNiagaraSystemDependingOnType(NewSettings.ProjectileNiagaraSystem, NewSettings.WeaponCaliber);

		if (GetCanSetParametersOnSystem(NewSettings.ProjectileNiagaraSystem))
		{
			const int32 ShellTypeAsInt = static_cast<int32>(NewSettings.ShellType);
			M_NiagaraComponent->SetColorParameter(*NiagaraShellColorName,
			                                      GetColorOfShell(NewSettings.ShellType,
			                                                      NewSettings.ProjectileNiagaraSystem));
			const float Width = GetWidthOfShell(NewSettings.WeaponCaliber, NewSettings.ShellType);
			DebugProjectile("Shell width: " + FString::SanitizeFloat(Width) +
				"\n Shell type: " + FString::FromInt(ShellTypeAsInt) +
				"\n Calibre: " + FString::SanitizeFloat(NewSettings.WeaponCaliber) +
				"\n Shell color: " + GetColorOfShell(NewSettings.ShellType,
				                                     NewSettings.ProjectileNiagaraSystem).ToString());
			M_NiagaraComponent->SetFloatParameter(*NiagaraShellWidthName,
			                                      Width);
		}
	}
	M_ProjectileVfxSettings = NewSettings;
}

UNiagaraSystem* AProjectile::GetSystemFromType(const EProjectileNiagaraSystem Type)
{
	if (not GetIsValidNiagara())
	{
		return nullptr;
	}
	// The map is filled in the Blueprint: a type that is missing there must not stop the game.
	return ProjectileNiagaraSystems.FindRef(Type);
}

bool AProjectile::GetIsValidProjectileMovement()
{
	if (IsValid(M_ProjectileMovement))
	{
		return true;
	}
	RTSFunctionLibrary::ReportError("No valid projectile movement on projectile: " + GetName());
	M_ProjectileMovement = FindComponentByClass<UProjectileMovementComponent>();
	return IsValid(M_ProjectileMovement);
}

bool AProjectile::GetIsValidNiagara()
{
	if (IsValid(M_NiagaraComponent))
	{
		return true;
	}
	RTSFunctionLibrary::ReportError("No valid niagara component on projectile: " + GetName());
	M_NiagaraComponent = FindComponentByClass<UNiagaraComponent>();
	return IsValid(M_NiagaraComponent);
}

bool AProjectile::GetCanSetParametersOnSystem(const EProjectileNiagaraSystem Type) const
{
	switch (Type)
	{
	case EProjectileNiagaraSystem::None:
		return false;
	case EProjectileNiagaraSystem::TankShell:
		return true;
	case EProjectileNiagaraSystem::AAShell:
		return true;
	case EProjectileNiagaraSystem::Bazooka:
		return false;
	case EProjectileNiagaraSystem::AttachedRocket:
		// Uses different settings!
		return false;
	case EProjectileNiagaraSystem::RailGun:
		return true;
	}
	RTSFunctionLibrary::ReportError("Invalid projectile type for setting parameters: " +
		FString::FromInt(static_cast<int32>(Type)));
	return false;
}

FLinearColor AProjectile::GetColorOfShell(const EWeaponShellType ShellType,
                                          const EProjectileNiagaraSystem SystemType) const
{
	if (SystemType == EProjectileNiagaraSystem::AAShell)
	{
		return AAShellColor;
	}
	if (auto* Color = ShellColorMap.Find(ShellType))
	{
		return *Color;
	}
	RTSFunctionLibrary::ReportError(
		"No color found for shell type: " + FString::FromInt(static_cast<int32>(ShellType)));
	return FLinearColor::Red;
}

float AProjectile::GetWidthOfShell(const float WeaponCalibre, const EWeaponShellType ShellType) const
{
	using namespace DeveloperSettings::GamePlay::Projectile::ProjectilesVfx;

	float ShellWidth = BaseShellWidth;
	// Calculation base-off 75 mm shells:
	ShellWidth *= (WeaponCalibre / 75.f);
	switch (ShellType)
	{
	// Falls through.
	case EWeaponShellType::Shell_AP:
	case EWeaponShellType::Shell_APHE:
		return ShellWidth * APShellWidthMlt;
	case EWeaponShellType::Shell_APHEBC:
		return ShellWidth * APBCShellWidthMlt;
	case EWeaponShellType::Shell_APCR:
		return ShellWidth * APCRShellWidthMlt;
	case EWeaponShellType::Shell_HE:
		return ShellWidth * HEShellWidthMlt;
	case EWeaponShellType::Shell_HEAT:
		return ShellWidth * HEATShellWidthMlt;
	case EWeaponShellType::Shell_None:
		break;
	case EWeaponShellType::Shell_Fire:
		return ShellWidth * FireShellWidthMlt;
	case EWeaponShellType::Shell_Railgun:
		return ShellWidth * APShellWidthMlt;
	case EWeaponShellType::Shell_Radixite:
		// Radixite rounds are full-calibre shells: the AP width (they used to fall through to the base width with an
		// error on every shot).
		return ShellWidth * APShellWidthMlt;
	}
	RTSFunctionLibrary::ReportError("Invalid shell type for calculating width: " +
		FString::FromInt(static_cast<int32>(ShellType)));
	return ShellWidth;
}


void AProjectile::DebugProjectile(const FString& Message) const
{
	if constexpr (DeveloperSettings::Debugging::GProjectilePooling_Compile_DebugSymbols)
	{
		RTSFunctionLibrary::PrintString(Message + "\n Projectile: " + GetName(), FColor::Magenta);
	}
}

void AProjectile::ScaleNiagaraSystemDependingOnType(const EProjectileNiagaraSystem Type,
                                                    const float WeaponCalibre) const
{
	if (Type == EProjectileNiagaraSystem::AttachedRocket)
	{
		M_NiagaraComponent->SetWorldScale3D(FVector(1.0f, 1.0f, 1.0f));
		// Also restart to recreate rocket.
		M_NiagaraComponent->ReinitializeSystem();
	}
	else if (Type == EProjectileNiagaraSystem::RailGun)
	{
		using namespace DeveloperSettings::GamePlay::Projectile::ProjectilesVfx;

		constexpr float MinimumCalibreForUpscale = 30.0f;
		constexpr float MaximumCalibreForUpscale = 120.0f;
		constexpr float MinimumUpscaleFactor = 1.0f;
		constexpr float MaximumUpscaleFactor = 2.0f;
		constexpr int32 ScalingAxisIndex = 0; // 0=X, 1=Y, 2=Z.

		const float CalibreAlpha = FMath::Clamp(
			(WeaponCalibre - MinimumCalibreForUpscale) / (MaximumCalibreForUpscale - MinimumCalibreForUpscale),
			0.0f,
			1.0f);
		const float CalibreScaleFactor = FMath::Lerp(MinimumUpscaleFactor, MaximumUpscaleFactor, CalibreAlpha);

		FVector RailGunScale = RailGunProjectileScaleBase;
		RailGunScale[ScalingAxisIndex] *= CalibreScaleFactor;
		M_NiagaraComponent->SetWorldScale3D(RailGunScale);
	}
	else
	{
		M_NiagaraComponent->SetWorldScale3D(M_BasicScale);
	}
}

bool AProjectile::OnBounce_HandleHeHeatModuleDamage(const FVector& Location, const EArmorPlate ArmorPlateHit,
                                                    AActor* HitActor, const FRotator& HitRotator,
                                                    const FVehicleModuleDamageEvent* ModuleDamageEvent)
{
	if (M_WeaponCalibre <= 35)
	{
		return false;
	}
	if (M_ShellType != EWeaponShellType::Shell_HE && M_ShellType != EWeaponShellType::Shell_HEAT)
	{
		// Not HE or HEAT shell.
		return false;
	}
	// Vehicle modules replace the legacy stun as the non-penetrating HE/HEAT effect on tanks that have them.
	const UArmorCalculation* ModuleArmor = ModuleDamageEvent != nullptr ? ModuleDamageEvent->ArmorCalculation.Get() : nullptr;
	const bool bTargetHasVehicleModules = IsValid(ModuleArmor) && ModuleArmor->GetAreModulesFinalized();
	// Feedback text is optional; gameplay never depends on the UI pool.
	const bool bCanShowText = M_AnimatedTextWidgetPoolManager.IsValid();
	EArmorPlateDamageType ArmorPlateDamage = EArmorPlateDamageType::DamageFront;
	// Throw die to see if we can damage this type of plate (front, sides or rear).
	if (CanHeHeatDamageOnBounce(ArmorPlateHit, ArmorPlateDamage))
	{
		const float* DamageMltPtr = DeveloperSettings::GameBalance::Weapons::ArmorAndModules::PlateTypeToHeHeatDamageMlt
			.Find(ArmorPlateDamage);
		const float DamageMlt = DamageMltPtr ? *DamageMltPtr : 0.1f;
		if (M_NetShot)
		{
			M_NetFlags = RTSWeaponReplay::ChipOffset + uint8(ArmorPlateDamage);
		}
		//  Hull chip once, explosion and dormant; external modules resolve once after the chip.
		HandleHitActorAndClearTimer(HitActor, Location, ERTSSurfaceType::Metal, HitRotator, DamageMlt,
		                            ModuleDamageEvent);
		if (bCanShowText)
		{
			CreateHeHeatBounceDamageText(Location, ArmorPlateDamage);
		}
		if (not bTargetHasVehicleModules)
		{
			He_Heat_AttemptStunOnBounce(HitActor);
		}
		return true;
	}
	// Shattered shell: no hull damage, but external modules still roll once for the explosion.
	if (ModuleDamageEvent != nullptr)
	{
		ModuleDamageEvent->ApplyModuleDamageWithoutHullDamage();
	}
	if (bCanShowText)
	{
		ShowShellShatteredText(Location);
	}
	if (M_NetShot)
	{
		NetNoteHit(ERTSNetShellResult::Shattered, Location, HitRotator, ERTSSurfaceType::Metal, HitActor);
	}
	SpawnBounce(Location, HitRotator);
	OnProjectileDormant();
	return true;
}

bool AProjectile::GetIsNonPenetratingVehicleModuleHit(const FVehicleModuleDamageEvent* ModuleDamageEvent)
{
	if (ModuleDamageEvent == nullptr || ModuleDamageEvent->bPenetrated)
	{
		return false;
	}
	const UArmorCalculation* ModuleArmor = ModuleDamageEvent->ArmorCalculation.Get();
	return IsValid(ModuleArmor) && ModuleArmor->GetAreModulesFinalized();
}

void AProjectile::ShowShellShatteredText(const FVector& Location) const
{
	// The hit before this text can end the match, which removes the pool.
	if (not M_AnimatedTextWidgetPoolManager.IsValid())
	{
		return;
	}
	FRTSVerticalAnimTextSettings TextSettings;
	TextSettings.DeltaZ = 75.f;
	TextSettings.VisibleDuration = 1.f;
	TextSettings.FadeOutDuration = 1.f;

	M_AnimatedTextWidgetPoolManager->ShowAnimatedText(
		FRTSRichTextConverter::MakeRTSRich("Shell Shattered!", ERTSRichText::Text_Armor),
		Location, false,
		350, ETextJustify::Type::Left,
		TextSettings
	);
}

bool AProjectile::CanHeHeatDamageOnBounce(const EArmorPlate PlateHit,
                                          EArmorPlateDamageType& OutArmorPlateDamageType) const
{
	TMap<EArmorPlateDamageType, int32> HeHeatOnBounce_DamageChance =
		DeveloperSettings::GameBalance::Weapons::ArmorAndModules::PlateTypeToHeHeatDamageChance;
	OutArmorPlateDamageType = Global_GetDamageTypeFromPlate(PlateHit);
	const int32 Chance = FMath::RandRange(0, 100);
	return Chance < (HeHeatOnBounce_DamageChance.FindChecked(OutArmorPlateDamageType) + M_WeaponCalibre / 5);
}

void AProjectile::CreateHeHeatBounceDamageText(const FVector& Location, const EArmorPlateDamageType DamageType) const
{
	// The hit before this text can end the match, which removes the pool.
	if (not M_AnimatedTextWidgetPoolManager.IsValid())
	{
		return;
	}
	FRTSVerticalAnimTextSettings TextSettings;
	TextSettings.DeltaZ = 105.f;
	TextSettings.VisibleDuration = 1.25f;
	TextSettings.FadeOutDuration = 1.f;
	FString Text = FRTSRichTextConverter::MakeRTSRich("Overpressure", ERTSRichText::Text_Exp);
	Text += "\n";
	Text += FRTSRichTextConverter::MakeRTSRich(Global_GetArmorPlateDamageTypeText(DamageType) + " armor damaged!",
	                                           ERTSRichText::Text_Exp);
	M_AnimatedTextWidgetPoolManager->ShowAnimatedText(
		Text,
		Location, true,
		300, ETextJustify::Type::Left,
		TextSettings
	);
}

void AProjectile::OnArmorPen_DisplayText(const FVector& Location, const EArmorPlate PlatePenetrated)
{
	if (M_WeaponCalibre <= 35 || not GetIsValidWidgetPoolManager())
	{
		return;
	}
	if (M_ShellType == EWeaponShellType::Shell_HE)
	{
		OnArmorPen_HeDisplayText(Location);
		return;
	}

	FString PlateName;
	switch (PlatePenetrated)
	{
	case EArmorPlate::Plate_SideLeft:
	case EArmorPlate::Plate_SideRight:
	case EArmorPlate::Plate_SideLowerLeft:
	case EArmorPlate::Plate_SideLowerRight:
		PlateName = "Side armor";
		break;
	case EArmorPlate::Turret_Rear:
	case EArmorPlate::Turret_SidesAndRear:
		PlateName = "Rear-turret armor";
		break;
	case EArmorPlate::Turret_SideLeft:
	case EArmorPlate::Turret_SideRight:
		PlateName = "Side-turret armor";
		break;
	case EArmorPlate::Plate_Rear:
	case EArmorPlate::Plate_RearLowerGlacis:
	case EArmorPlate::Plate_RearUpperGlacis:
		PlateName = "Rear armor";
		break;
	default:

		// No text for other plates.
		return;
	}

	FRTSVerticalAnimTextSettings TextSettings;
	TextSettings.DeltaZ = 75.f;
	TextSettings.VisibleDuration = 1.f;
	TextSettings.FadeOutDuration = 1.f;

	M_AnimatedTextWidgetPoolManager->ShowAnimatedText(
		FRTSRichTextConverter::MakeRTSRich(PlateName + " hit!", ERTSRichText::Text_Exp),
		Location, false,
		350, ETextJustify::Type::Left,
		TextSettings
	);
}

void AProjectile::OnArmorOverPen_DisplayText(const FVector& Location)
{
	if (M_WeaponCalibre <= 19 || not GetIsValidWidgetPoolManager())
	{
		return;
	}

	FRTSVerticalAnimTextSettings TextSettings;
	TextSettings.DeltaZ = 75.f;
	TextSettings.VisibleDuration = 1.f;
	TextSettings.FadeOutDuration = 1.f;

	M_AnimatedTextWidgetPoolManager->ShowAnimatedText(
		FRTSRichTextConverter::MakeRTSRich("Over-Pen!!", ERTSRichText::Text_BBeh),
		Location, false,
		350, ETextJustify::Type::Left,
		TextSettings
	);
}

void AProjectile::OnArmorPen_HeDisplayText(const FVector& Location)
{
	FRTSVerticalAnimTextSettings TextSettings;
	TextSettings.DeltaZ = 75.f;
	TextSettings.VisibleDuration = 1.f;
	TextSettings.FadeOutDuration = 1.f;

	M_AnimatedTextWidgetPoolManager->ShowAnimatedText(
		FRTSRichTextConverter::MakeRTSRich("HE destroyed armor!!", ERTSRichText::Text_Bad14),
		Location, false,
		350, ETextJustify::Type::Left,
		TextSettings
	);
}

void AProjectile::OnArmorDestroyed_DisplayText(const FVector& Location)
{
	if (not GetIsValidWidgetPoolManager())
	{
		return;
	}
	FRTSVerticalAnimTextSettings TextSettings;
	TextSettings.DeltaZ = 75.f;
	TextSettings.VisibleDuration = 1.f;
	TextSettings.FadeOutDuration = 1.f;

	// Same red as the HE armor destroyed text.
	M_AnimatedTextWidgetPoolManager->ShowAnimatedText(
		FRTSRichTextConverter::MakeRTSRich("ARMOR DESTROYED!!", ERTSRichText::Text_Bad14),
		Location, false,
		350, ETextJustify::Type::Left,
		TextSettings
	);
}

void AProjectile::HandleAoe(const FVector& HitLocation, AActor* HitActor)
{
	if (M_WeaponCalibre < 45 || M_ShellType == EWeaponShellType::Shell_APCR || M_ShellType ==
		EWeaponShellType::Shell_AP)
	{
		return;
	}
	using namespace DeveloperSettings::GameBalance::Weapons::ImpactAOE;
	TArray<TWeakObjectPtr<AActor>> ActorsToIgnore;
	ActorsToIgnore.Add(HitActor);
	const float MaxArmorDamaged = M_ShrapnelArmorPen * 1.5;
	const float DamageFallOff = FRTSWeaponHelpers::GetAoEFalloffExponentFromShrapnelParticles(
		M_ShrapnelParticles,
	AOEMaxParticlesScaleDamageFallOffExponent,
	AOEMinParticlesScaleDamageFallOffExponent);
	if constexpr (DeveloperSettings::Debugging::GAOELibrary_Compile_DebugSymbols)
	{
		RTSFunctionLibrary::PrintString(HitLocation, this, "AOE FallOff = " + FString::SanitizeFloat(DamageFallOff));
	}
	FRTS_AOE::DealDamageVsRearArmorInRadiusAsync(
		this,
		HitLocation,
		M_ShrapnelRange,
		M_ShrapnelDamage,
		DamageFallOff,
		M_ShrapnelArmorPen,
		1,
		MaxArmorDamaged,
		ERTSDamageType::Kinetic,
		FAoeInstigator::HostilesOf(M_OwningPlayer),
		EShieldDamageSource::Shrapnel,
		ActorsToIgnore,
		// Shell splash reaches external vehicle modules; the directly hit actor is ignored above.
		EVehicleModuleSplashPolicy::DamageExternalModules,
		M_ShellType,
		EAoeFalloffDistance::ActorOrigin,
		M_ShrapnelVsInfantryMlt,
		EAoeTrenchCover::WallsShieldInfantry
	);
}

void AProjectile::DebugArmorHit(const float Armor, const float EffectiveArmor, const float AdjustedPen,
                                const FVector& HitLcation, const bool bArmorPenned)
{
	FString Message = "A" + FString::SanitizeFloat(Armor) + " EA" + FString::SanitizeFloat(EffectiveArmor) + " APen" +
		FString::SanitizeFloat(AdjustedPen);
	if (bArmorPenned)
	{
		Message = FRTSRichTextConverter::MakeRTSRich(Message, ERTSRichText::Text_Armor);
	}
	else
	{
		Message = FRTSRichTextConverter::MakeRTSRich(Message, ERTSRichText::Text_Bad14);
	}
	FRTSVerticalAnimTextSettings TextSettings;
	TextSettings.DeltaZ = 100.f;
	TextSettings.VisibleDuration = 3.f;
	TextSettings.FadeOutDuration = 0.5f;
	URTSBlueprintFunctionLibrary::RTSSpawnVerticalAnimatedTextAtLocation(
		this,
		Message,
		HitLcation,
		false, 400,
		ETextJustify::Type::Center,
		TextSettings
	);
}

void AProjectile::He_Heat_AttemptStunOnBounce(const AActor* HitActor) const
{
	// The stun is a vehicle behaviour (weapon lock, turret slow-down on the ATankMaster): soldiers, buildings and
	// pits carry a behaviour component too but must not get it.
	if (M_WeaponCalibre < DeveloperSettings::GameBalance::Weapons::Projectiles::StunCalibreThreshold || not
		IsValid(HitActor) || not HitActor->IsA<ATankMaster>())
	{
		return;
	}
	UBehaviourComp* BehaviourComponent = HitActor->FindComponentByClass<UBehaviourComp>();
	if (not IsValid(BehaviourComponent))
	{
		return;
	}
	BehaviourComponent->AddBehaviour(UBehVehicleStunned::StaticClass());
}

void AProjectile::He_Heat_AttemptStunOnPen(const AActor* HitActor) const
{
	if (M_WeaponCalibre < DeveloperSettings::GameBalance::Weapons::Projectiles::StunCalibreThreshold)
	{
		return;
	}
	const bool bIsHe_Heat = M_ShellType == EWeaponShellType::Shell_HE || M_ShellType == EWeaponShellType::Shell_HEAT;
	// Vehicles only, as on a bounce.
	if (not bIsHe_Heat || not IsValid(HitActor) || not HitActor->IsA<ATankMaster>())
	{
		return;
	}
	UBehaviourComp* BehaviourComponent = HitActor->FindComponentByClass<UBehaviourComp>();
	if (not IsValid(BehaviourComponent))
	{
		return;
	}
	BehaviourComponent->AddBehaviour(UBehVehicleStunned::StaticClass());
}

void AProjectile::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	M_ProjectileMovement = FindComponentByClass<UProjectileMovementComponent>();
	if (not IsValid(M_ProjectileMovement))
	{
		RTSFunctionLibrary::ReportNullErrorInitialisation(this, "ProjectileMovement", "PostInitComponents");
	}
	M_DefaultGravityScale = DeveloperSettings::GameBalance::Weapons::ProjectileGravityScale;
	if (IsValid(M_ProjectileMovement))
	{
		bM_DefaultRotationFollowsVelocity = M_ProjectileMovement->bRotationFollowsVelocity;
	}
	M_NiagaraComponent = FindComponentByClass<UNiagaraComponent>();
	if (not IsValid(M_NiagaraComponent))
	{
		RTSFunctionLibrary::ReportNullErrorInitialisation(this, "NiagaraComponent", "PostInitComponents");
	}
	else
	{
		M_BasicScale = M_NiagaraComponent->GetComponentScale();
	}
	PostInit_SetupWidgetPoolManager();
}

float AProjectile::GetArmorPenAtRange()
{
	const float DistanceTravelled = FVector::Dist(M_ProjectileSpawn, GetActorLocation());
	const float InterpolationFactor = FMath::Clamp(DistanceTravelled / M_Range, 0.0f, 1.0f);
	return FMath::Lerp(M_ArmorPen, M_ArmorPenAtMaxRange, InterpolationFactor);
}
