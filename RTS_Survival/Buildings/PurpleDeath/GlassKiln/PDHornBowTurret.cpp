// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDHornBowTurret.h"

#include "Components/SkeletalMeshComponent.h"
#include "PDHornBowAnimInstance.h"
#include "RTS_Survival/Buildings/PurpleDeath/PDBaseData.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/TargetPreference/TargetPreference.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace PDHornBowTurretStatics
{
	// Any higher and the end of the beam would sink into the body.
	constexpr float MaxPitch = 12.f;
	constexpr float MinPitch = -25.f;
	// The path of a projectile is checked in pieces of about 15 m. Its end must lie further on than that, or a spine that went
	// through the target is gone before the check.
	constexpr float BehindTargetCm = 3000.f;
	// The spine on the cords is full grown just after the weapon is loaded, so a drawn bow can always fire.
	constexpr float GrownAfterReloadSeconds = 0.3f;
}

APDHornBowTurret::APDHornBowTurret()
{
	// The turret code turns the root; the pitch is a bone, because the foot of the bow stays in the back of the Kiln.
	USceneComponent* const TurretRoot = CreateDefaultSubobject<USceneComponent>(TEXT("TurretRoot"));
	SetRootComponent(TurretRoot);
	BowMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("BowMesh"));
	BowMesh->SetupAttachment(TurretRoot);
	BowMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	BowMesh->SetCanEverAffectNavigation(false);
	// The spine starts at a socket of the beam, also when nobody looks.
	BowMesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	TargetPreference = ETargetPreference::Tank;
}

bool APDHornBowTurret::GetIsValidBowMesh() const
{
	if (IsValid(BowMesh))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(
		this, TEXT("BowMesh"), TEXT("APDHornBowTurret::GetIsValidBowMesh"), this);
	return false;
}

void APDHornBowTurret::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	if (not GetIsValidBowMesh())
	{
		return;
	}
	InitTurretsMaster(BowMesh);
	InitChildTurret(PDBaseNumbers::HornBow::TurnRate, PDHornBowTurretStatics::MaxPitch, PDHornBowTurretStatics::MinPitch,
	                Idle_Base);
}

void APDHornBowTurret::BeginPlay()
{
	Super::BeginPlay();
	BeginPlay_SetupSpine();
	SetIsHoldingFire(true);
}

void APDHornBowTurret::BeginPlay_SetupSpine()
{
	if (not GetIsValidBowMesh())
	{
		return;
	}
	static const FName BowName(TEXT("PD_HornBow"));
	FInitWeaponStateRocketProjectile Spine;
	Spine.OwningPlayer = GetOwningPlayerForWeaponInit();
	Spine.WeaponName = BowName;
	Spine.WeaponBurstMode = EWeaponFireMode::Single;
	Spine.WeaponOwner = TScriptInterface<IWeaponOwner>(this);
	Spine.MeshComponent = BowMesh;
	Spine.FireSocketName = MuzzleSocket;
	Spine.WeaponVFX = SpineVfx;
	Spine.ProjectileSystem = EProjectileNiagaraSystem::AttachedRocket;
	Spine.RocketSettings.RocketMesh = FlyingSpine;
	SetupRocketProjectileWeapon(Spine);
}

float APDHornBowTurret::GetMinimumTargetRange() const
{
	return PDBaseNumbers::HornBow::MinimumRangeCm;
}

FVector& APDHornBowTurret::GetTargetLocation(const int32 WeaponIndex)
{
	const FVector Target = Super::GetTargetLocation(WeaponIndex);
	const FVector Muzzle = IsValid(BowMesh) ? BowMesh->GetSocketLocation(MuzzleSocket) : GetActorLocation();
	M_PointBehindTarget = Target + (Target - Muzzle).GetSafeNormal() * PDHornBowTurretStatics::BehindTargetCm;
	return M_PointBehindTarget;
}

float APDHornBowTurret::GetRegrowSeconds()
{
	for (const UWeaponState* const Spine : GetWeapons())
	{
		if (IsValid(Spine))
		{
			return Spine->GetRawWeaponData().ReloadSpeed + PDHornBowTurretStatics::GrownAfterReloadSeconds;
		}
	}
	return PDBaseNumbers::HornBow::ReloadSeconds;
}

void APDHornBowTurret::PlayWeaponAnimation(const int32 WeaponIndex, const EWeaponFireMode FireMode,
                                           const int32 WeaponCalibre)
{
	Super::PlayWeaponAnimation(WeaponIndex, FireMode, WeaponCalibre);
	UE_LOG(LogTemp, Verbose, TEXT("PDKILN shot of %s, drawn %.2f"), *GetNameSafe(GetParentActor()), M_Motion.GetPose().Draw);
	M_Motion.Shoot(GetRegrowSeconds());
	OnShot.ExecuteIfBound();
}

void APDHornBowTurret::UpdateTargetPitchCPP(const float NewPitch)
{
	Super::UpdateTargetPitchCPP(NewPitch);
	UPDHornBowAnimInstance* const Bow = IsValid(BowMesh) ? Cast<UPDHornBowAnimInstance>(BowMesh->GetAnimInstance()) : nullptr;
	if (IsValid(Bow))
	{
		Bow->SetPitch(TargetPitch);
	}
}

void APDHornBowTurret::StartFalling()
{
	M_Motion.StartFalling();
	SetIsHoldingFire(true);
	// It stays the way it looked when it died.
	SetActorTickEnabled(false);
}

void APDHornBowTurret::KeepReloading()
{
	// Holding fire stops the short pause after a shot, and with it the reload that would have followed.
	for (UWeaponState* const Spine : GetWeapons())
	{
		if (IsValid(Spine))
		{
			Spine->StartReloadWhenNotFull();
		}
	}
}

void APDHornBowTurret::AdvanceBow(const float DeltaSeconds, const float Wither)
{
	const bool bWantsToDraw = GetHasTargetOrGroundOrder() && GetIsRotatedToEngage();
	M_Motion.Advance(DeltaSeconds, bWantsToDraw, Settings);
	const bool bDraws = bWantsToDraw && M_Motion.GetIsAwake() && M_Motion.GetHasSpine();
	if (bDraws && not bM_WasDrawing)
	{
		OnStartsToDraw.ExecuteIfBound();
	}
	bM_WasDrawing = bDraws;
	if (M_Motion.GetIsAwake())
	{
		SetIsHoldingFire(not M_Motion.GetMayShoot());
		KeepReloading();
	}
	else
	{
		SetIsHoldingFire(true);
	}
	ShowBow(Wither);
}

void APDHornBowTurret::ShowBow(const float Wither) const
{
	if (not GetIsValidBowMesh())
	{
		return;
	}
	const FPDHornBowPose Pose = M_Motion.GetPose();
	if (UPDHornBowAnimInstance* const Bow = Cast<UPDHornBowAnimInstance>(BowMesh->GetAnimInstance()))
	{
		Bow->SetPose(Pose);
	}
	BowMesh->SetRelativeScale3D(FVector(FMath::Max(Pose.Size, 0.01f)));
	BowMesh->SetCustomPrimitiveDataVector4(PDGlassKilnPrimitiveData::State, FVector4(Pose.Charge, Pose.Bud, Wither, 0.0));
}
