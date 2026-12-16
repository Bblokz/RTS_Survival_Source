// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.

#include "EmbeddedGrenadeLauncherTurret.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/AimAbilityComponent/RifleGrenadeVolley/RifleGrenadeVolleyAimAbilityComponent.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace EmbeddedGrenadeLauncherTurretConstants
{
	// The muzzle socket of the rifle grenade launcher mesh (SM_Ger_InfantryWeapon_GrenadeRifle).
	const FName DefaultFireSocketName = TEXT("L_0");
	const FName DefaultWeaponName = TEXT("RoofGrenadeLauncher_30MM_Incendiary");
}

AEmbeddedGrenadeLauncherTurret::AEmbeddedGrenadeLauncherTurret()
{
	GrenadeWeapon.WeaponName = EmbeddedGrenadeLauncherTurretConstants::DefaultWeaponName;
	GrenadeWeapon.FireSocketName = EmbeddedGrenadeLauncherTurretConstants::DefaultFireSocketName;
	GrenadeWeapon.WeaponBurstMode = EWeaponFireMode::Single;
	GrenadeWeapon.ProjectileSystem = EProjectileNiagaraSystem::TankShell;
	// A close-defence gunner: infantry only, on his own, never on the host's attack orders.
	InfantryTurretSettings.bEngageInfantryOnly = true;
	InfantryTurretSettings.bIgnoreHostAttackOrders = true;
}

void AEmbeddedGrenadeLauncherTurret::BeginPlay()
{
	// The Blueprint BeginPlay (no weapon setup of its own) runs in Super.
	Super::BeginPlay();
	BeginPlay_SetupGrenadeWeapon();
}

void AEmbeddedGrenadeLauncherTurret::UpdateTargetPitchCPP(const float NewPitch)
{
	if (HighAngleAimPitch <= 0.f)
	{
		Super::UpdateTargetPitchCPP(NewPitch);
		return;
	}
	// Only called while aiming at a target: hold the lob pose and lower the weapon once the aiming stops.
	Super::UpdateTargetPitchCPP(HighAngleAimPitch);
	const UWorld* World = GetWorld();
	if (not World)
	{
		return;
	}
	World->GetTimerManager().SetTimer(M_LowerWeaponTimer, this, &AEmbeddedGrenadeLauncherTurret::LowerRaisedWeapon,
	                                  LowerWeaponDelaySeconds, false);
}

void AEmbeddedGrenadeLauncherTurret::OnMountedOnHost(AActor& Host)
{
	PlaceHostSandbags();
	if (not bGivesHostRifleGrenadeVolley)
	{
		return;
	}
	URifleGrenadeVolleyAimAbilityComponent::AddToHost(Host, *this);
}

void AEmbeddedGrenadeLauncherTurret::PlaceHostSandbags()
{
	if (not IsValid(HostSandbagsMesh) || IsValid(M_HostSandbags))
	{
		return;
	}
	// The gunner hangs under the mount's child actor component, which sits on the host mesh's socket: climb to the
	// first parent that has the sandbag socket.
	const USceneComponent* Root = GetRootComponent();
	USceneComponent* MountComponent = IsValid(Root) ? Root->GetAttachParent() : nullptr;
	while (IsValid(MountComponent) && not MountComponent->DoesSocketExist(HostSandbagsSocketName))
	{
		MountComponent = MountComponent->GetAttachParent();
	}
	if (not IsValid(MountComponent))
	{
		// Only hosts whose mesh carries the sandbag socket get the ring (the Marder and Wespe crews stand inside).
		return;
	}
	// Owned by the gunner so it goes with him, attached to the host's mesh so it does not turn with him.
	M_HostSandbags = NewObject<UStaticMeshComponent>(this, TEXT("HostSandbags"));
	M_HostSandbags->SetStaticMesh(HostSandbagsMesh);
	M_HostSandbags->SetupAttachment(MountComponent, HostSandbagsSocketName);
	M_HostSandbags->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	M_HostSandbags->SetGenerateOverlapEvents(false);
	M_HostSandbags->SetCanEverAffectNavigation(false);
	M_HostSandbags->SetReceivesDecals(false);
	M_HostSandbags->RegisterComponent();
	AddInstanceComponent(M_HostSandbags);
}

void AEmbeddedGrenadeLauncherTurret::AimVolleyAt(const FVector& AimLocation, const float HoldSeconds)
{
	constexpr float FacingRefreshSeconds = 0.05f;
	UWorld* World = GetWorld();
	if (not World)
	{
		return;
	}
	M_VolleyAimLocation = AimLocation;
	M_VolleyFacingEndSeconds = World->GetTimeSeconds() + HoldSeconds;
	SteerTowardLocationWithoutTarget(AimLocation);
	World->GetTimerManager().SetTimer(M_VolleyFacingTimer, this, &AEmbeddedGrenadeLauncherTurret::HoldVolleyFacing,
	                                  FacingRefreshSeconds, true);
	if (HighAngleAimPitch > 0.f)
	{
		UpdateTargetPitchCPP(HighAngleAimPitch);
	}
}

void AEmbeddedGrenadeLauncherTurret::HoldVolleyFacing()
{
	UWorld* World = GetWorld();
	if (not World || World->GetTimeSeconds() >= M_VolleyFacingEndSeconds)
	{
		if (World)
		{
			World->GetTimerManager().ClearTimer(M_VolleyFacingTimer);
		}
		return;
	}
	SteerTowardLocationWithoutTarget(M_VolleyAimLocation);
	if (HighAngleAimPitch > 0.f)
	{
		// Keeps the rifle raised: his own targeting may set another pitch in between.
		UpdateTargetPitchCPP(HighAngleAimPitch);
	}
}

bool AEmbeddedGrenadeLauncherTurret::GetMuzzleTransform(FVector& OutLocation, FRotator& OutRotation) const
{
	if (not IsValid(WeaponMesh) || not WeaponMesh->DoesSocketExist(GrenadeWeapon.FireSocketName))
	{
		return false;
	}
	OutLocation = WeaponMesh->GetSocketLocation(GrenadeWeapon.FireSocketName);
	OutRotation = WeaponMesh->GetSocketRotation(GrenadeWeapon.FireSocketName);
	return true;
}

void AEmbeddedGrenadeLauncherTurret::LowerRaisedWeapon()
{
	Super::UpdateTargetPitchCPP(0.f);
}

void AEmbeddedGrenadeLauncherTurret::BeginPlay_SetupGrenadeWeapon()
{
	if (not IsValid(WeaponMesh))
	{
		RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "WeaponMesh", "BeginPlay_SetupGrenadeWeapon", this);
		return;
	}
	if (GetWeaponCount() > 0)
	{
		RTSFunctionLibrary::ReportError(GetName() + " already has a weapon at BeginPlay; its Blueprint must not set "
			"one up too. The grenade launcher is not added.");
		return;
	}
	FInitWeaponStateArchProjectile WeaponSetup = GrenadeWeapon;
	WeaponSetup.OwningPlayer = GetOwningPlayerForWeaponInit();
	WeaponSetup.WeaponOwner = this;
	WeaponSetup.MeshComponent = WeaponMesh;
	SetupPooledArchProjectileWeapon(WeaponSetup);
}
