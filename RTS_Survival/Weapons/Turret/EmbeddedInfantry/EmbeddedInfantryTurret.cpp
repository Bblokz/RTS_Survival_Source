// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.

#include "EmbeddedInfantryTurret.h"

#include "EmbeddedInfantryTurretAnimInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/TargetPreference/TargetPreference.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace EmbeddedInfantryTurretConstants
{
	// The infantry master skeleton socket in the right hand that squad units hold their weapon at.
	const FName WeaponSocketName = TEXT("GunSocket");

	// Same weapon offset from the hand socket as the Weapon child actor of RTS_BP_SquadUnit.
	const FVector WeaponRelativeLocation = FVector(-16.25f, 4.16f, 2.2f);
	const FRotator WeaponRelativeRotation = FRotator(-1.81f, -179.92f, 2.0f);

	// Infantry master meshes face +Y.
	constexpr float SoldierMeshRelativeYaw = -90.f;

	// Idle yaw targets stay this far inside a limited traverse arc.
	constexpr float IdleTraverseArcPaddingDegrees = 5.f;
}

AEmbeddedInfantryTurret::AEmbeddedInfantryTurret()
{
	TurretRoot = CreateDefaultSubobject<USceneComponent>(TEXT("TurretRoot"));
	SetRootComponent(TurretRoot);

	SoldierMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("SoldierMesh"));
	SoldierMesh->SetupAttachment(TurretRoot);
	SoldierMesh->SetRelativeRotation(FRotator(0.f, EmbeddedInfantryTurretConstants::SoldierMeshRelativeYaw, 0.f));
	SoldierMesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickMontagesWhenNotRendered;
	DisableCollisionNavigationAndDecals(SoldierMesh);

	WeaponMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("WeaponMesh"));
	WeaponMesh->SetupAttachment(SoldierMesh, EmbeddedInfantryTurretConstants::WeaponSocketName);
	WeaponMesh->SetRelativeLocation(EmbeddedInfantryTurretConstants::WeaponRelativeLocation);
	WeaponMesh->SetRelativeRotation(EmbeddedInfantryTurretConstants::WeaponRelativeRotation);
	DisableCollisionNavigationAndDecals(WeaponMesh);

	// The turret master reads its mesh unchecked in GetTurretTransform; never leave it to a Blueprint.
	SceneSkeletalMesh = SoldierMesh;
}

void AEmbeddedInfantryTurret::PlayWeaponAnimation(const int32 WeaponIndex, const EWeaponFireMode FireMode,
                                                  const int32 WeaponCalibre)
{
	Super::PlayWeaponAnimation(WeaponIndex, FireMode, WeaponCalibre);
	if (not GetIsValidInfantryAnimInstance())
	{
		return;
	}
	M_InfantryAnimInstance->PlayFireMontage(FireMode);
}

bool AEmbeddedInfantryTurret::GetCanTraverseToLocation(const FVector& TargetLocation) const
{
	if (not GetHasFixedTraverseArc())
	{
		return true;
	}
	float MountWorldYaw = 0.f;
	if (not GetMountWorldYaw(MountWorldYaw))
	{
		return true;
	}
	const FVector ToTarget = TargetLocation - GetTurretTransform().GetLocation();
	const float YawFromMount = FMath::FindDeltaAngleDegrees(MountWorldYaw, ToTarget.Rotation().Yaw);
	return YawFromMount >= InfantryTurretSettings.MinTraverseYaw
		&& YawFromMount <= InfantryTurretSettings.MaxTraverseYaw;
}

void AEmbeddedInfantryTurret::SetTargetPreference(const ETargetPreference NewTargetPreference)
{
	Super::SetTargetPreference(InfantryTurretSettings.bEngageInfantryOnly
		                           ? ETargetPreference::Infantry
		                           : NewTargetPreference);
}

bool AEmbeddedInfantryTurret::GetCanEngageTargetActor(const AActor* Target) const
{
	if (not InfantryTurretSettings.bEngageInfantryOnly)
	{
		return true;
	}
	return IsValid(Target) && Target->IsA<ASquadUnit>();
}

bool AEmbeddedInfantryTurret::GetHasFixedTraverseArc() const
{
	return InfantryTurretSettings.bLimitTraverseArc;
}

float AEmbeddedInfantryTurret::GetIdleAnimationYawTarget() const
{
	float MountWorldYaw = 0.f;
	if (not GetHasFixedTraverseArc() || not GetMountWorldYaw(MountWorldYaw))
	{
		// As the turret master: near the front of the mount.
		return Super::GetIdleAnimationYawTarget();
	}
	using EmbeddedInfantryTurretConstants::IdleTraverseArcPaddingDegrees;
	const float MinIdleYaw = InfantryTurretSettings.MinTraverseYaw + IdleTraverseArcPaddingDegrees;
	const float MaxIdleYaw = InfantryTurretSettings.MaxTraverseYaw - IdleTraverseArcPaddingDegrees;
	if (MinIdleYaw > MaxIdleYaw)
	{
		constexpr float Half = 0.5f;
		return MountWorldYaw + (InfantryTurretSettings.MinTraverseYaw + InfantryTurretSettings.MaxTraverseYaw) * Half;
	}
	// The traverse arc is relative to the mount, whose front is yaw 0.
	constexpr float MountFrontYaw = 0.f;
	return FRotator::NormalizeAxis(MountWorldYaw + PickIdleYawNearFront(MountFrontYaw, MinIdleYaw, MaxIdleYaw));
}

float AEmbeddedInfantryTurret::GetIdleFrontYaw() const
{
	float MountWorldYaw = 0.f;
	if (not GetHasFixedTraverseArc() || not GetMountWorldYaw(MountWorldYaw))
	{
		return Super::GetIdleFrontYaw();
	}
	// The traverse arc is relative to the mount, whose front is yaw 0; a post facing elsewhere looks at the arc's nearest edge.
	constexpr float MountFrontYaw = 0.f;
	const float FrontYawFromMount = FMath::Clamp(
		MountFrontYaw, InfantryTurretSettings.MinTraverseYaw, InfantryTurretSettings.MaxTraverseYaw);
	return FRotator::NormalizeAxis(MountWorldYaw + FrontYawFromMount);
}

bool AEmbeddedInfantryTurret::GetMountWorldYaw(float& OutMountWorldYaw) const
{
	const USceneComponent* Root = GetRootComponent();
	const USceneComponent* MountComponent = IsValid(Root) ? Root->GetAttachParent() : nullptr;
	if (not IsValid(MountComponent))
	{
		return false;
	}
	OutMountWorldYaw = MountComponent->GetComponentRotation().Yaw;
	return true;
}

void AEmbeddedInfantryTurret::PostInitializeComponents()
{
	InitTurretsMaster(SoldierMesh);
	InitChildTurret(
		InfantryTurretSettings.RotationSpeed,
		InfantryTurretSettings.MaxPitch,
		InfantryTurretSettings.MinPitch,
		InfantryTurretSettings.IdleRotationType);

	// Calls BP_PostInit, which may still adjust the turret.
	Super::PostInitializeComponents();
}

void AEmbeddedInfantryTurret::BeginPlay()
{
	// The Blueprint BeginPlay sets up the weapon.
	Super::BeginPlay();

	// Also covers meshes a derived Blueprint added.
	BeginPlay_DisableCollisionNavigationAndDecals();
	BeginPlay_CacheInfantryAnimInstance();
	BeginPlay_InitInfantryOnlyTargetPreference();
}

void AEmbeddedInfantryTurret::BeginPlay_InitInfantryOnlyTargetPreference()
{
	if (not InfantryTurretSettings.bEngageInfantryOnly)
	{
		return;
	}
	// The target search then lists infantry before any other kind it also returns.
	SetTargetPreference(ETargetPreference::Infantry);
}

FTransform AEmbeddedInfantryTurret::GetTurretTransform() const
{
	FTransform TurretTransform = GetActorTransform();
	if (not GetIsValidSoldierMesh())
	{
		return TurretTransform;
	}
	TurretTransform.SetLocation(SoldierMesh->GetSocketLocation(EmbeddedInfantryTurretConstants::WeaponSocketName));
	return TurretTransform;
}

void AEmbeddedInfantryTurret::UpdateTargetPitchCPP(const float NewPitch)
{
	Super::UpdateTargetPitchCPP(NewPitch);
	if (not GetIsValidInfantryAnimInstance())
	{
		return;
	}
	M_InfantryAnimInstance->SetTargetAimPitch(TargetPitch);
}

void AEmbeddedInfantryTurret::BeginPlay_DisableCollisionNavigationAndDecals() const
{
	TArray<UPrimitiveComponent*> PrimitiveComponents;
	GetComponents<UPrimitiveComponent>(PrimitiveComponents);
	for (UPrimitiveComponent* PrimitiveComponent : PrimitiveComponents)
	{
		DisableCollisionNavigationAndDecals(PrimitiveComponent);
	}
}

void AEmbeddedInfantryTurret::BeginPlay_CacheInfantryAnimInstance()
{
	if (not GetIsValidSoldierMesh())
	{
		return;
	}
	M_InfantryAnimInstance = Cast<UEmbeddedInfantryTurretAnimInstance>(SoldierMesh->GetAnimInstance());
	// Reports a soldier without an infantry turret anim blueprint once at spawn.
	(void)GetIsValidInfantryAnimInstance();
}

void AEmbeddedInfantryTurret::DisableCollisionNavigationAndDecals(UPrimitiveComponent* PrimitiveComponent)
{
	if (not IsValid(PrimitiveComponent))
	{
		return;
	}
	PrimitiveComponent->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	PrimitiveComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PrimitiveComponent->SetGenerateOverlapEvents(false);
	PrimitiveComponent->SetCanEverAffectNavigation(false);
	PrimitiveComponent->SetReceivesDecals(false);
	PrimitiveComponent->CanCharacterStepUpOn = ECB_No;
}

bool AEmbeddedInfantryTurret::GetIsValidSoldierMesh() const
{
	if (IsValid(SoldierMesh))
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised(
		this,
		"SoldierMesh",
		"GetIsValidSoldierMesh",
		this
	);
	return false;
}

bool AEmbeddedInfantryTurret::GetIsValidInfantryAnimInstance() const
{
	if (M_InfantryAnimInstance.IsValid())
	{
		return true;
	}

	RTSFunctionLibrary::ReportErrorVariableNotInitialised(
		this,
		"M_InfantryAnimInstance",
		"GetIsValidInfantryAnimInstance",
		this
	);
	return false;
}
