// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDPodTube.h"

#include "Components/SkeletalMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "PDLandingMark.h"
#include "PDUnitNumbers.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/TargetPreference/TargetPreference.h"
#include "RTS_Survival/Units/PurpleDeath/Legs/PDThrowTubeAnimInstance.h"
#include "RTS_Survival/Units/PurpleDeath/Legs/PDVehicleLegsAnimInstance.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Weapons/Projectile/Projectile.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponOwner/WeaponOwner.h"
#include "Sound/SoundBase.h"

namespace PDPodTubeStatics
{
	// Only for aiming: the tube is shown at a lob angle whatever the target's height is.
	constexpr float MaxPitch = 60.f;
	constexpr float MinPitch = -40.f;
	// Angle of the tube for the nearest and the furthest target.
	constexpr float SteepLob = 68.f;
	constexpr float FlatLob = 48.f;
}

APDPodTube::APDPodTube()
{
	// The turret code turns the root; the tube below it tips by its own bones.
	USceneComponent* const TurretRoot = CreateDefaultSubobject<USceneComponent>(TEXT("TurretRoot"));
	SetRootComponent(TurretRoot);
	TubeMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("TubeMesh"));
	TubeMesh->SetupAttachment(TurretRoot);
	TubeMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	TubeMesh->SetCanEverAffectNavigation(false);
	// The pod leaves from a bone, also where no camera looks.
	TubeMesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	TargetPreference = ETargetPreference::Infantry;
}

bool APDPodTube::GetIsValidTubeMesh() const
{
	if (IsValid(TubeMesh))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(
		this, TEXT("TubeMesh"), TEXT("APDPodTube::GetIsValidTubeMesh"), this);
	return false;
}

void APDPodTube::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	if (not GetIsValidTubeMesh())
	{
		return;
	}
	InitTurretsMaster(TubeMesh);
	InitChildTurret(PDUnitNumbers::MortarBloom::TubeTurnRate, PDPodTubeStatics::MaxPitch, PDPodTubeStatics::MinPitch,
	                Idle_Base);
}

void APDPodTube::BeginPlay()
{
	Super::BeginPlay();
	BeginPlay_SetupPods();
}

void APDPodTube::BeginPlay_SetupPods()
{
	if (not GetIsValidTubeMesh())
	{
		return;
	}
	static const FName PodName(TEXT("PD_SporePod"));
	FInitWeaponStateArchProjectile Pod;
	Pod.OwningPlayer = GetOwningPlayerForWeaponInit();
	Pod.WeaponName = PodName;
	Pod.WeaponBurstMode = EWeaponFireMode::Single;
	Pod.WeaponOwner = TScriptInterface<IWeaponOwner>(this);
	Pod.MeshComponent = TubeMesh;
	Pod.FireSocketName = MuzzleSocket;
	Pod.WeaponVFX = PodVfx;
	Pod.ProjectileSystem = EProjectileNiagaraSystem::AttachedRocket;
	Pod.ArchSettings.ProjectileMesh = FlyingPod;
	Pod.ArchSettings.DescentSound = DescentSound;
	Pod.ArchSettings.bRaiseArcOverObstacles = true;
	Pod.ArchSettings.LaunchDelaySeconds =
		PDUnitNumbers::MortarBloom::ThrowSeconds * UPDVehicleLegsAnimInstance::GetThrowReleaseFraction();
	SetupArchProjectileWeapon(Pod);
	for (UWeaponState* const Weapon : GetWeapons())
	{
		if (UWeaponStateArchProjectile* const Lob = Cast<UWeaponStateArchProjectile>(Weapon))
		{
			Lob->OnShellLaunched.BindUObject(this, &APDPodTube::OnPodLaunched);
		}
	}
}

float APDPodTube::GetMinimumTargetRange() const
{
	return PDUnitNumbers::MortarBloom::PodMinimumRangeCm;
}

void APDPodTube::PlayWeaponAnimation(const int32 WeaponIndex, const EWeaponFireMode FireMode, const int32 WeaponCalibre)
{
	Super::PlayWeaponAnimation(WeaponIndex, FireMode, WeaponCalibre);
	if (not GetIsValidTubeMesh())
	{
		return;
	}
	if (UPDThrowTubeAnimInstance* const Tube = Cast<UPDThrowTubeAnimInstance>(TubeMesh->GetAnimInstance()))
	{
		Tube->PlayThrow(PDUnitNumbers::MortarBloom::ThrowSeconds);
	}
	OnThrow.ExecuteIfBound(GetActorForwardVector());
}

void APDPodTube::UpdateTargetPitchCPP(const float NewPitch)
{
	Super::UpdateTargetPitchCPP(NewPitch);
	UPDThrowTubeAnimInstance* const Tube =
		IsValid(TubeMesh) ? Cast<UPDThrowTubeAnimInstance>(TubeMesh->GetAnimInstance()) : nullptr;
	if (Tube == nullptr)
	{
		return;
	}
	const float Distance = FVector::Dist2D(GetTargetLocation(0), GetActorLocation());
	const float Share = FMath::Clamp(Distance / FMath::Max(GetTurretRange(), 1.f), 0.f, 1.f);
	Tube->SetPitch(FMath::Lerp(PDPodTubeStatics::SteepLob, PDPodTubeStatics::FlatLob, Share));
}

void APDPodTube::OnPodLaunched(const AProjectile& Pod)
{
	const TArray<UWeaponState*> Weapons = GetWeapons();
	if (Weapons.IsEmpty() || not IsValid(Weapons[0]))
	{
		return;
	}
	M_LastMark = APDLandingMark::MarkLandingOf(Pod, Weapons[0]->GetRawWeaponData().ShrapnelRange, MarkMaterial);
	M_NumMarks += M_LastMark.IsValid() ? 1 : 0;
}
