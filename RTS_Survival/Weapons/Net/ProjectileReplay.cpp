// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Weapons/Projectile/Projectile.h"
#include "RTS_Survival/Game/Net/Events/RTSNetCues.h"
#include "RTS_Survival/Weapons/Net/WeaponPlayers.h"
#include "RTS_Survival/Weapons/Net/WeaponReplayMath.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/Barrage/GA_Barrage.h"
#include "RTS_Survival/Environment/ImpactDecals/LandscapeImpactDecalSubsystem.h"
#include "LandscapeProxy.h"
#include "GameFramework/ProjectileMovementComponent.h"

void AProjectile::NetCopy_Launch(const FRTSNetShellLaunch& Launch, UWeaponStateProjectile* LocalWeapon, const float Late)
{
	if (not FRTSNetRole::GetIsConnectedClient(*this) || not GetIsValidProjectileMovement())
	{
		return;
	}
	M_ShellType = EWeaponShellType(Launch.ShellType);
	M_ProjectileOwner = LocalWeapon;
	M_ProjectileSpawn = Launch.Position;
	bM_NetMaySplit = Launch.Kind == ERTSNetShellKind::Arced;
	ResetGroundFireForLaunch(IsValid(LocalWeapon) ? LocalWeapon->GetRawWeaponData().GroundFire : FRTSGroundFireSettings());
	bM_AlreadyNotified = false;
	M_ImpactVfx.Reset();
	M_BounceSound = nullptr;
	M_BounceVfx = nullptr;
	M_WeaponCalibre = 0;
	M_OwningPlayer = Launch.Kind == ERTSNetShellKind::Barrage ? Launch.Extra[3] : 0;
	OnRestartProjectile(Launch.Position, Launch.Direction, Launch.Speed);
	FProjectileVfxSettings Settings;
	Settings.ShellType = M_ShellType;
	Settings.ProjectileNiagaraSystem = EProjectileNiagaraSystem::TankShell;
	if (IsValid(LocalWeapon))
	{
		M_OwningPlayer = LocalWeapon->GetOwningPlayer();
		M_WeaponCalibre = FMath::RoundToInt(LocalWeapon->GetRawWeaponData().WeaponCalibre);
		Settings.WeaponCaliber = M_WeaponCalibre;
		Settings.ProjectileNiagaraSystem = LocalWeapon->GetProjectileNiagaraSystem();
		if (const auto* Vfx = LocalWeapon->GetWeaponVfx())
		{
			M_ImpactVfx = Vfx->SurfaceImpactEffects;
			M_BounceSound = Vfx->BounceSound;
			M_BounceVfx = Vfx->BounceEffect;
			M_BounceScale = Vfx->BounceScale;
			M_ImpactScale = Vfx->ImpactScale;
			M_ImpactAttenuation = Vfx->ImpactAttenuation;
			M_ImpactConcurrency = Vfx->ImpactConcurrency;
			if (auto* Arch = Cast<UWeaponStateArchProjectile>(LocalWeapon))
			{
				ScheduleDescentSound(Launch.FlightMs * 0.001f - Late, Arch->M_ArchSettings,
				                     Vfx->LaunchAttenuation, Vfx->LaunchConcurrency);
			}
		}
	}
	SetupNiagaraWithPrjVfxSettings(Settings);
	if (auto* Rocket = Cast<UWeaponStateRocketProjectile>(LocalWeapon))
	{
		SetupAttachedRocketMesh(Rocket->M_RocketSettings.RocketMesh);
	}
	if (const auto* ArchWithMesh = Cast<UWeaponStateArchProjectile>(LocalWeapon);
		ArchWithMesh && IsValid(ArchWithMesh->M_ArchSettings.ProjectileMesh))
	{
		SetupAttachedRocketMesh(ArchWithMesh->M_ArchSettings.ProjectileMesh);
	}
	if (auto* Vertical = Cast<UVerticalRocketWeaponState>(LocalWeapon))
	{
		SetupAttachedRocketMesh(Vertical->M_VerticalRocketSettings.RocketMesh);
	}
	NetCopy_Course(Launch, FMath::Min(double(Late), RTSWeaponReplay::StopTime(0, Launch.FlightMs)));
	if (const auto* const Arched = Cast<UWeaponStateArchProjectile>(LocalWeapon))
	{
		Arched->OnShellLaunched.ExecuteIfBound(*this);
	}
}

void AProjectile::NetCopy_Barrage(const FWeaponData& Data, const FWeaponVFX& Vfx, const FProjectileVfxSettings& Settings)
{
	ResetGroundFireForLaunch(Data.GroundFire);
	M_WeaponCalibre = FMath::RoundToInt(Data.WeaponCalibre);
	M_ImpactVfx = Vfx.SurfaceImpactEffects;
	M_ImpactScale = Vfx.ImpactScale;
	M_BounceSound = Vfx.BounceSound;
	M_BounceVfx = Vfx.BounceEffect;
	M_BounceScale = Vfx.BounceScale;
	M_ImpactAttenuation = Vfx.ImpactAttenuation;
	M_ImpactConcurrency = Vfx.ImpactConcurrency;
	SetupNiagaraWithPrjVfxSettings(Settings);
	SpawnBarrageLaunchEffects(Vfx, M_ProjectileSpawn, GetActorRotation());
}

void AProjectile::NetCopy_Course(const FRTSNetShellLaunch& Launch, const float Late)
{
	if (not GetIsValidProjectileMovement())
	{
		return;
	}
	if (Launch.Weapon == RTSWeaponReplay::CourseFlag)
	{
		M_HomingMissileRuntimeState.bM_UseDirectHoming = true;
	}
	FFloat16 Gravity;
	Gravity.Encoded = Launch.Extra[0] | (uint16(Launch.Extra[1]) << 8);
	const float Scale = Launch.Kind == ERTSNetShellKind::Straight ? M_DefaultGravityScale :
		Launch.Kind == ERTSNetShellKind::Homing ? 0.f : Gravity.GetFloat();
	M_ProjectileMovement->Deactivate();
	M_ProjectileMovement->ProjectileGravityScale = FMath::IsFinite(Scale) ? Scale : 0.f;
	M_ProjectileMovement->Velocity = Launch.Direction.Vector() * Launch.Speed;
	SetActorLocationAndRotation(Launch.Position, Launch.Direction);
	NetCopy_Advance(Late);
}

void AProjectile::NetCopy_Advance(const float Seconds)
{
	if (Seconds <= 0.f || not GetIsValidProjectileMovement())
	{
		return;
	}
	const double Gravity = GetWorld()->GetGravityZ() * M_ProjectileMovement->ProjectileGravityScale;
	FVector& Velocity = M_ProjectileMovement->Velocity;
	const FVector Location = RTSWeaponReplay::Position(GetActorLocation(), Velocity, Gravity, Seconds);
	Velocity.Z += Gravity * Seconds;
	SetActorLocationAndRotation(Location, Velocity.Rotation());
}

void AProjectile::NetCopy_Home(AActor* Target, const uint8 Motion)
{
	if (not IsValid(Target) || not GetIsValidProjectileMovement())
	{
		return;
	}
	auto& State = M_HomingMissileRuntimeState;
	State.M_Settings = FHomingMissileWeaponSettings();
	if (const auto* Gun = Cast<UWeaponStateHomingMissile>(M_ProjectileOwner))
	{
		State.M_Settings = Gun->M_HomingMissileSettings;
	}
	State.M_MotionType = EHomingMissileMotionType(Motion);
	State.M_Target = Target;
	State.M_LaunchLocation = M_ProjectileSpawn;
	State.M_FallbackTargetLocation = Target->GetActorLocation();
	State.M_Speed = FMath::Max(float(M_ProjectileMovement->Velocity.Size()), KINDA_SMALL_NUMBER);
	State.M_ElapsedSeconds = 0.f;
	State.bM_UseDirectHoming = false;
	const FVector Offset = State.M_FallbackTargetLocation - M_ProjectileSpawn;
	State.M_ExpectedFlightSeconds = Offset.Size() / State.M_Speed;
	const FVector Forward = Offset.GetSafeNormal();
	const auto& Bezier = State.M_Settings.BezierSettings;
	State.M_BezierControlPoint = M_ProjectileSpawn + Forward * Bezier.ControlPointForwardDistance
		+ FVector::CrossProduct(Forward, FVector::UpVector).GetSafeNormal() * Bezier.ControlPointSideOffset
		+ FVector::UpVector * Bezier.ControlPointUpOffset;
	GetWorldTimerManager().SetTimer(M_HomingMissileTimerHandle, this, &AProjectile::UpdateHomingMissileCourse,
	                                GetHomingMissileTimerIntervalSeconds(), true);
}

void AProjectile::NetCopy_Feedback(const FRTSNetShellImpact& Impact)
{
	using enum ERTSNetShellResult;
	if (Impact.Result == PassedWall || Impact.Result == AirBurst || Impact.Result == Faded)
	{
		return;
	}
	if (Impact.Flags >= RTSWeaponReplay::ChipOffset && GetIsValidWidgetPoolManager())
	{
		CreateHeHeatBounceDamageText(Impact.Position, EArmorPlateDamageType(Impact.Flags - RTSWeaponReplay::ChipOffset));
		return;
	}
	// The texts are for everybody, like on the host. The crew only hears about its own shells.
	const bool bIsOwnShell = FRTSPlayerStates::IsLocalPlayer(this, M_OwningPlayer);
	if (bIsOwnShell && (Impact.Result == Bounced || Impact.Result == Penetrated || Impact.Result == OverPenetrated
		|| Impact.Result == ShieldAbsorbed || Impact.Result == ExplodedActor || Impact.Result == ExplodedGround))
	{
		ProjectileHitPropagateNotification(Impact.Result == Bounced);
	}
	if (Impact.Result == Shattered && GetIsValidWidgetPoolManager())
	{
		ShowShellShatteredText(Impact.Position);
	}
	if (Impact.Result == Penetrated || Impact.Result == OverPenetrated)
	{
		if (Impact.Flags >= RTSWeaponReplay::Overmatch)
		{
			OnArmorDestroyed_DisplayText(Impact.Position);
		}
		else
		{
			OnArmorPen_DisplayText(Impact.Position, EArmorPlate(Impact.Flags % RTSWeaponReplay::AmmoOffset));
		}
	}
	if (Impact.Result == OverPenetrated)
	{
		OnArmorOverPen_DisplayText(Impact.Position);
	}
}

void AProjectile::NetCopy_Impact(const FRTSNetShellImpact& Impact, const float Late)
{
	using enum ERTSNetShellResult;
	if (not FRTSNetRole::GetIsConnectedClient(*this) || not GetIsValidProjectileMovement())
	{
		return;
	}
	SetActorLocation(Impact.Position);
	const FRotator Rotation = FRotationMatrix::MakeFromZ(Impact.Normal).Rotator();
	const auto* OptionalOwner = M_ProjectileOwner;
	if (not IsValid(OptionalOwner))
	{
		M_ProjectileOwner = nullptr;
	}
	NetCopy_Feedback(Impact);
	if (const auto* Splitter = Impact.Result == Faded && bM_NetMaySplit
		? Cast<UWeaponStateSplitterArchProjectile>(M_ProjectileOwner) : nullptr)
	{
		// The main shell of a splitter ends in the air, where its small shells take over.
		Splitter->SpawnSplitEffects(Impact.Position);
		FRTSNetCues::ProofSome(this, TEXT("splitter_burst"));
	}
	if (Impact.Result == Bounced || Impact.Result == Shattered)
	{
		SpawnBounce(Impact.Position, Impact.Result == Bounced ? Impact.NewDirection : Rotation);
	}
	else if (Impact.Result == ShieldAbsorbed)
	{
		SpawnShieldAbsorbedImpact(Impact.Position, Rotation);
	}
	else if (Impact.Result == PassedWall)
	{
		if (M_ProjectileOwner)
		{
			M_ProjectileOwner->CreateWeaponImpact(Impact.Position, ERTSSurfaceType(Impact.Surface), Rotation);
		}
	}
	else if (Impact.Result != Faded && not M_ImpactVfx.IsEmpty())
	{
		NetCopy_GroundFire(Impact, Late);
		if (Impact.Result == AirBurst)
		{
			// An arcing shell is timed to end just above the ground, and marks it like one that touched it.
			ULandscapeImpactDecalSubsystem::RequestImpactDecalBelowExplosion(this, float(M_WeaponCalibre), Impact.Position);
		}
		SpawnExplosionHandleAOE(Impact.Position, Rotation, ERTSSurfaceType(Impact.Surface), M_NetHitActor.Get());
	}
	if (not RTSWeaponReplay::Continues(Impact.Result))
	{
		OnProjectileDormant();
		return;
	}
	M_ProjectileMovement->Velocity = Impact.NewDirection.Vector() * M_ProjectileMovement->Velocity.Size();
	SetActorRotation(Impact.NewDirection);
	NetCopy_Advance(Late);
}

void AProjectile::NetCopy_GroundFire(const FRTSNetShellImpact& Impact, const float Late)
{
	if (bM_HasRequestedGroundFire || not M_GroundFireSettings.GetIsEnabled())
	{
		return;
	}
	bM_HasRequestedGroundFire = true;
	const auto* Tile = RTSWeaponReplay::LandscapeAt(GetWorld(), Impact.Position);
	const auto Height = Tile ? Tile->GetHeightAtLocation(Impact.Position) : TOptional<float>();
	constexpr double MaxGap = 1500.0;
	const bool bNearGround = Height && FMath::Abs(Impact.Position.Z - *Height) <= MaxGap;
	if (not bNearGround && Impact.Result == ERTSNetShellResult::AirBurst)
	{
		return;
	}
	FVector Point = Impact.Position;
	if (bNearGround)
	{
		Point.Z = *Height;
	}
	RTSWeaponReplay::GroundFire(GetWorld(), M_GroundFireSettings, Point, Late, M_OwningPlayer);
}
