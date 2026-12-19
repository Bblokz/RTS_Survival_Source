// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Weapons/Projectile/Projectile.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetLaunchTrace.h"
#include "RTS_Survival/Game/Net/Resume/RTSResumeFlights.h"
#include "RTS_Survival/Weapons/Net/WeaponPlayers.h"
#include "RTS_Survival/Weapons/WeaponData/MultiProjectileWeapon/UWeaponStateMultiProjectile.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventWire.h"
#include "RTS_Survival/Physics/FRTS_PhysicsHelper.h"
#include "GameFramework/ProjectileMovementComponent.h"

namespace RTSWeaponReplay
{
	constexpr double Milliseconds = 1000.0;

	void SetFlight(FRTSNetShellLaunch& Launch, const UProjectileMovementComponent& Movement, const float Seconds)
	{
		Launch.Speed = Movement.Velocity.Size();
		Launch.Direction = Movement.Velocity.Rotation();
		Launch.FlightMs = uint16(FMath::Clamp(FMath::RoundToInt(Seconds * Milliseconds), 0, int32(MAX_uint16)));
		const FFloat16 Gravity(Movement.ProjectileGravityScale);
		Launch.Extra[0] = uint8(Gravity.Encoded);
		Launch.Extra[1] = uint8(Gravity.Encoded >> 8);
	}
}

void AProjectile::NetNoteLaunch(const ERTSNetShellKind Kind, const AActor* Source, const uint8 Variant)
{
	if (not GetIsValidProjectileMovement())
	{
		return;
	}
	FRTSNetShellLaunch Launch;
	Launch.Kind = Kind;
	Launch.Position = GetActorLocation();
	Launch.ShellType = uint8(M_ShellType);
	RTSWeaponReplay::SetFlight(Launch, *M_ProjectileMovement, GetWorldTimerManager().GetTimerRemaining(M_ExplosionTimerHandle));
	const auto* OptionalOwner = M_ProjectileOwner;
	if (IsValid(OptionalOwner))
	{
		const auto Gun = RTSWeaponReplay::Source(*OptionalOwner);
		Source = Gun.Owner;
		Launch.Weapon = Gun.Weapon;
		const auto* Multi = Cast<UWeaponStateMultiProjectile>(OptionalOwner);
		if (Multi && Multi->NetIsExtraSocket())
		{
			Launch.Weapon |= RTSWeaponReplay::ExtraSocket;
		}
	}
	else if (Kind == ERTSNetShellKind::Barrage)
	{
		Launch.Extra[2] = Variant;
		Launch.Extra[3] = uint8(M_OwningPlayer);
		Launch.Extra[4] = uint8(FMath::Clamp(M_WeaponCalibre, 0, 255));
	}
	else
	{
		Launch.Weapon = RTSWeaponReplay::AttachedFlag;
	}
	if (IsValid(Source))
	{
		Launch.Owner = FRTSNetEventNotes::AddressOf(*Source);
	}
	if (Kind == ERTSNetShellKind::Homing)
	{
		Launch.Extra[0] = uint8(M_HomingMissileRuntimeState.M_MotionType);
		if (const auto* Target = M_HomingMissileRuntimeState.M_Target.Get())
		{
			Launch.Target = FRTSNetEventNotes::AddressOf(*Target);
		}
	}
	M_NetShot = FRTSNetEventNotes::NoteShellLaunched(*this, Launch);
	if (M_NetShot)
	{
		RTSResumeFlights::Bind(*this, M_NetShot, Source, M_HomingMissileRuntimeState.M_Target.Get());
	}
#if RTS_WITH_MAP_TESTS
	const bool bAttached = Launch.Weapon == RTSWeaponReplay::AttachedFlag;
	const UObject* CueSource = bAttached ? static_cast<const UObject*>(Source) : OptionalOwner;
	if (Kind == ERTSNetShellKind::Barrage)
	{
		CueSource = this;
	}
	if (Kind == ERTSNetShellKind::Splitter || (Launch.Weapon & RTSWeaponReplay::ExtraSocket) == RTSWeaponReplay::ExtraSocket)
	{
		CueSource = nullptr;
	}
	FRTSNetLaunchTrace::Host(CueSource, M_NetShot, bAttached);
#endif
}

void AProjectile::NetNoteCourse()
{
	auto* const Host = FRTSPlayerStates::NetworkWorlds ? FRTSNetHostEvents::Find(GetWorld()) : nullptr;
	if (not Host || not GetIsValidProjectileMovement())
	{
		return;
	}
	// A stage boundary is another initial condition, with the original shot id and no muzzle.
	FRTSNetShellLaunch Launch;
	Launch.ShotId = M_NetShot;
	Launch.Position = GetActorLocation();
	Launch.Kind = ERTSNetShellKind::Arced;
	Launch.Weapon = RTSWeaponReplay::CourseFlag;
	RTSWeaponReplay::SetFlight(Launch, *M_ProjectileMovement, GetWorldTimerManager().GetTimerRemaining(M_ExplosionTimerHandle));
	FRTSNetEvent Event;
	if (FRTSNetEventWire::Launch(Launch, Event))
	{
		Host->Collect(Event);
	}
}

void AProjectile::NetNoteContact(const ERTSNetShellResult Result, const FHitResult& Hit)
{
	NetNoteHit(Result, Hit.ImpactPoint, FRotationMatrix::MakeFromZ(Hit.ImpactNormal).Rotator(),
	           FRTS_PhysicsHelper::GetRTSSurfaceType(Hit.PhysMaterial), Hit.GetActor());
}

void AProjectile::NetNoteHit(const ERTSNetShellResult Result, const FVector& Location, const FRotator& Rotation,
                             const ERTSSurfaceType Surface, const AActor* Actor)
{
	FRTSNetShellImpact Impact;
	Impact.World = GetWorld();
	Impact.Result = Result;
	Impact.Surface = uint8(Surface);
	Impact.Normal = Rotation.Quaternion().GetUpVector();
	Impact.Position = Location;
	Impact.Flags = M_NetFlags;
	M_NetFlags = 0;
	if (IsValid(Actor))
	{
		Impact.Target = FRTSNetEventNotes::AddressOf(*Actor);
	}
	if (RTSWeaponReplay::Continues(Result) && GetIsValidProjectileMovement())
	{
		Impact.NewDirection = M_ProjectileMovement->Velocity.Rotation();
	}
	FRTSNetEventNotes::NoteShellImpact(M_NetShot, Impact);
	if (not RTSWeaponReplay::Continues(Result))
	{
		M_NetShot = 0;
	}
}
