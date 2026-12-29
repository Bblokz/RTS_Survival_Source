// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDQuillTurret.h"

#include "Components/SkeletalMeshComponent.h"
#include "PDUnitNumbers.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/TargetPreference/TargetPreference.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"

namespace PDQuillTurretStatics
{
	constexpr float MaxPitch = 35.f;
	// The muzzle is more than seven metres up, so near targets lie far below it.
	constexpr float MinPitch = -40.f;
	// The path of a projectile is checked every ProjectileTraceInterval: 15 m of flight. Its end must lie further on than
	// that, or a quill that went through the target is gone before the check.
	constexpr float BehindTargetCm = 3000.f;
}

APDQuillTurret::APDQuillTurret()
{
	// The turret code turns the root; the mesh below it only takes the pitch.
	USceneComponent* const TurretRoot = CreateDefaultSubobject<USceneComponent>(TEXT("TurretRoot"));
	SetRootComponent(TurretRoot);
	QuillMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("QuillMesh"));
	QuillMesh->SetupAttachment(TurretRoot);
	QuillMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	QuillMesh->SetCanEverAffectNavigation(false);
	TargetPreference = ETargetPreference::Tank;
}

bool APDQuillTurret::GetIsValidQuillMesh() const
{
	if (IsValid(QuillMesh))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(
		this, TEXT("QuillMesh"), TEXT("APDQuillTurret::GetIsValidQuillMesh"), this);
	return false;
}

void APDQuillTurret::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	if (not GetIsValidQuillMesh())
	{
		return;
	}
	InitTurretsMaster(QuillMesh);
	InitChildTurret(PDUnitNumbers::QuillWalker::TurretTurnRate, PDQuillTurretStatics::MaxPitch,
	                PDQuillTurretStatics::MinPitch, Idle_Base);
}

void APDQuillTurret::BeginPlay()
{
	Super::BeginPlay();
	BeginPlay_SetupQuill();
}

void APDQuillTurret::BeginPlay_SetupQuill()
{
	if (not GetIsValidQuillMesh())
	{
		return;
	}
	static const FName QuillName(TEXT("PD_Quill"));
	FInitWeaponStateRocketProjectile Quill;
	Quill.OwningPlayer = GetOwningPlayerForWeaponInit();
	Quill.WeaponName = QuillName;
	Quill.WeaponBurstMode = EWeaponFireMode::Single;
	Quill.WeaponOwner = TScriptInterface<IWeaponOwner>(this);
	Quill.MeshComponent = QuillMesh;
	Quill.FireSocketName = MuzzleSocket;
	Quill.WeaponVFX = QuillVfx;
	Quill.ProjectileSystem = EProjectileNiagaraSystem::AttachedRocket;
	Quill.RocketSettings.RocketMesh = FlyingQuill;
	SetupRocketProjectileWeapon(Quill);
}

float APDQuillTurret::GetMinimumTargetRange() const
{
	return PDUnitNumbers::QuillWalker::QuillMinimumRangeCm;
}

void APDQuillTurret::GrowNextQuill()
{
	for (UWeaponState* const Quill : GetWeapons())
	{
		if (IsValid(Quill))
		{
			Quill->StartReloadWhenNotFull();
		}
	}
}

FVector& APDQuillTurret::GetTargetLocation(const int32 WeaponIndex)
{
	const FVector Target = Super::GetTargetLocation(WeaponIndex);
	const FVector Muzzle = IsValid(QuillMesh) ? QuillMesh->GetSocketLocation(MuzzleSocket) : GetActorLocation();
	M_PointBehindTarget = Target + (Target - Muzzle).GetSafeNormal() * PDQuillTurretStatics::BehindTargetCm;
	return M_PointBehindTarget;
}

FVector APDQuillTurret::GetQuillDirection() const
{
	return IsValid(QuillMesh) ? QuillMesh->GetForwardVector() : GetActorForwardVector();
}

void APDQuillTurret::PlayWeaponAnimation(const int32 WeaponIndex, const EWeaponFireMode FireMode,
                                         const int32 WeaponCalibre)
{
	Super::PlayWeaponAnimation(WeaponIndex, FireMode, WeaponCalibre);
	OnQuillShot.ExecuteIfBound();
}

void APDQuillTurret::UpdateTargetPitchCPP(const float NewPitch)
{
	Super::UpdateTargetPitchCPP(NewPitch);
	if (IsValid(QuillMesh))
	{
		QuillMesh->SetRelativeRotation(FRotator(TargetPitch, 0.f, 0.f));
	}
}
