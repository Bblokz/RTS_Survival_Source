// Copyright (C) Bas Blokzijl - All rights reserved.
#include "RTS_Survival/Weapons/Turret/StandaloneTurret/SovietFlameTurret.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"

#include "Animation/AnimSequence.h"
#include "Components/BoxComponent.h"
#include "Components/DecalComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "RTS_Survival/FOWSystem/FowComponent/FowComp.h"
#include "RTS_Survival/GameUI/Healthbar/W_HealthBar.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Utils/CollisionSetup/RTSPlayerCollision.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "UObject/ConstructorHelpers.h"

namespace SovietFlame
{
	const FName Muzzle(TEXT("FlameOutlet"));
	const FName Pivot(TEXT("FlamePivot"));
	const FVector Axis(0., 0., 155.5);
	constexpr double Trunnion = 63.;
	constexpr double BarrelLength = 90.;
	constexpr float PlacementSeconds = 3.f;

	template<typename TAsset>
	TAsset* FindAsset(const TCHAR* Path)
	{
		ConstructorHelpers::FObjectFinder<TAsset> Asset(Path);
		return Asset.Object;
	}
}

bool USovietFlameMesh::DoesSocketExist(const FName SocketName) const
{
	return SocketName == SovietFlame::Muzzle || SocketName == SovietFlame::Pivot || Super::DoesSocketExist(SocketName);
}

FTransform USovietFlameMesh::GetSocketTransform(const FName SocketName, const ERelativeTransformSpace Space) const
{
	if (SocketName != SovietFlame::Muzzle && SocketName != SovietFlame::Pivot)
	{
		return Super::GetSocketTransform(SocketName, Space);
	}

	const FVector Swivel = FRotator(0., Aim.Yaw, 0.).Vector() * SovietFlame::Trunnion;
	const FVector Outlet = SovietFlame::Axis + Swivel + Aim.Vector() * SovietFlame::BarrelLength;
	const FTransform Local(Aim, SocketName == SovietFlame::Muzzle ? Outlet : SovietFlame::Axis + Swivel);
	return Space == RTS_World ? Local * GetComponentTransform() : Local;
}

void USovietFlameMesh::FinalizeBoneTransform()
{
	if (bTracking)
	{
		ApplyTrackingPose();
	}
	Super::FinalizeBoneTransform();
}

void USovietFlameMesh::ApplyTrackingPose()
{
	auto& Pose = GetEditableComponentSpaceTransforms();
	const int32 Yaw = GetBoneIndex(TEXT("turret_yaw"));
	const int32 Pitch = GetBoneIndex(TEXT("turret_pitch"));
	const int32 Trim = GetBoneIndex(TEXT("front_trim"));
	if (not Pose.IsValidIndex(Yaw) || not Pose.IsValidIndex(Pitch) || not Pose.IsValidIndex(Trim))
	{
		return;
	}

	// Keep the authored roll of the fire clip. Replace the idle sweep with absolute steering.
	const FTransform TrimLocal = Pose[Trim].GetRelativeTransform(Pose[Pitch]);
	const auto& Reference = GetSkeletalMeshAsset()->GetRefSkeleton().GetRefBonePose();
	const FTransform YawRest = Reference[Yaw] * Pose[GetSkeletalMeshAsset()->GetRefSkeleton().GetParentIndex(Yaw)];
	Pose[Yaw] = YawRest;
	Pose[Yaw].SetRotation(FRotator(0., Aim.Yaw, 0.).Quaternion() * YawRest.GetRotation());
	Pose[Pitch] = Reference[Pitch] * Pose[Yaw];
	Pose[Pitch].SetRotation(Aim.Quaternion() * (Reference[Pitch] * YawRest).GetRotation());
	Pose[Trim] = TrimLocal * Pose[Pitch];
}

USovietFlameUnit::USovietFlameUnit()
{
	bAddToGameState = true;
	FormationUnitInnerRadius = 110.f;
	UnitType = EAllUnitType::UNType_StandaloneTurret;
}

USovietFlameHealth::USovietFlameHealth()
{
	static ConstructorHelpers::FClassFinder<UW_HealthBar> Widget(
		TEXT("/Game/RTS_Survival/Blueprints/GameUI/InLevelAttachmentWidgets/W_BpHealthBar"));
	HealthBarWidgetClass = Widget.Class;
	RelativeWidgetOffset = FVector(0., 0., 235.);
}

USovietFlameSelection::USovietFlameSelection(const FObjectInitializer& Initializer) : Super(Initializer)
{
	SelectedMaterial = SovietFlame::FindAsset<UMaterialInterface>(
		TEXT("/Game/RTS_Survival/Materials/Selection/M_Selection_Box"));
	DeselectedMaterial = SovietFlame::FindAsset<UMaterialInterface>(
		TEXT("/Game/RTS_Survival/Materials/Selection/Deselected/M_Selection_Box_Deselected"));
}

ASovietFlameTurret::ASovietFlameTurret(const FObjectInitializer& Initializer)
	: Super(Initializer.SetDefaultSubobjectClass<USovietFlameMesh>(TEXT("StandaloneTurretMesh")))
{
	M_StandaloneTurretSubtype = EStandaloneTurretSubtype::SovietFlame;
	M_AimOriginSocketName = SovietFlame::Pivot;
	M_TargetPreference = ETargetPreference::Infantry;
	CreateDefaultSubobject<USovietFlameUnit>(TEXT("RTS"));
	CreateDefaultSubobject<USovietFlameHealth>(TEXT("Health"));
	CreateDefaultSubobject<UFowComp>(TEXT("Fog"));
	CreateDefaultSubobject<USovietFlameSelection>(TEXT("Selection"));
	SetupSelection();

	M_TurretMesh->SetSkeletalMesh(SovietFlame::FindAsset<USkeletalMesh>(
		TEXT("/Game/RTS_Survival/Blueprints/Turrets/StandaloneTurrets/RusFlame/SK_SovietFlameTurret")));
	M_TurretMesh->SetAnimationMode(EAnimationMode::AnimationSingleNode);
	M_TurretMesh->SetBoundsScale(1.6f);
	M_Placement = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Placement"));
	M_Placement->SetupAttachment(M_TurretMesh);
	M_Placement->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	M_Placement->SetCanEverAffectNavigation(false);
	M_Placement->SetStaticMesh(SovietFlame::FindAsset<UStaticMesh>(
		TEXT("/Game/RTS_Survival/Blueprints/Turrets/StandaloneTurrets/RusFlame/Placement/SM_SovietFlameTurret_Deploy")));
	M_Placement->SetBoundsScale(1.25f);
	M_Activate = SovietFlame::FindAsset<UAnimSequence>(
		TEXT("/Game/RTS_Survival/Blueprints/Turrets/StandaloneTurrets/RusFlame/Animations/AN_SovietFlameTurret_AN_Activate"));
	M_Idle = SovietFlame::FindAsset<UAnimSequence>(
		TEXT("/Game/RTS_Survival/Blueprints/Turrets/StandaloneTurrets/RusFlame/Animations/AN_SovietFlameTurret_AN_Idle"));
	M_Fire = SovietFlame::FindAsset<UAnimSequence>(
		TEXT("/Game/RTS_Survival/Blueprints/Turrets/StandaloneTurrets/RusFlame/Animations/AN_SovietFlameTurret_AN_Fire"));
	M_Flame.WeaponName = TEXT("FlammIS3");
	M_Flame.FireSocketName = SovietFlame::Muzzle;
	M_Flame.FlameSettings.FlameEffect = SovietFlame::FindAsset<UNiagaraSystem>(
		TEXT("/Game/RTS_Survival/SpecialEffects/FlameThrower/NS_RTS_FlameThrower"));
	M_Flame.FlameSettings.LoopingSound = SovietFlame::FindAsset<USoundCue>(
		TEXT("/Game/RTS_Survival/Sounds/WeaponSounds/FlameThrowers/Cue_HeavyFlameThrower"));
}

void ASovietFlameTurret::SetupSelection()
{
	auto* Body = CreateDefaultSubobject<UBoxComponent>(TEXT("TurretBody"));
	Body->SetupAttachment(M_TurretMesh);
	Body->InitBoxExtent(FVector(90., 94., 100.));
	Body->SetRelativeLocation(FVector(0., 0., 100.));
	Body->SetCanEverAffectNavigation(false);
	Body->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Body->SetCollisionObjectType(ECC_WorldStatic);
	Body->SetCollisionResponseToAllChannels(ECR_Ignore);
	Body->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	Body->SetCollisionResponseToChannel(ECC_Camera, ECR_Block);
	auto* Ring = CreateDefaultSubobject<UDecalComponent>(TEXT("Ring"));
	Ring->SetupAttachment(M_TurretMesh);
	Ring->SetRelativeRotation(FRotator(-90., 0., 0.));
	Ring->DecalSize = FVector(120., 130., 130.);
	Ring->SetVisibility(false);
}

void ASovietFlameTurret::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	auto* Selection = FindComponentByClass<USovietFlameSelection>();
	auto* Body = FindComponentByClass<UBoxComponent>();
	auto* Ring = FindComponentByClass<UDecalComponent>();
	if (not IsValid(Selection) || not IsValid(Body) || not IsValid(Ring) || not GetIsValidRTSComponent())
	{
		RTSFunctionLibrary::ReportError(TEXT("Missing Soviet flame turret components"));
		return;
	}

	Selection->InitSelectionComponent(Body, Ring);
	FRTSPlayerCollision::SetWeaponHitResponses(Body, RTSComponent->GetOwningPlayer());
	SetupFlameThrowerWeapon(M_Flame);
}

bool ASovietFlameTurret::GetIsValidPresentation() const
{
	if (GetIsValidTurretMesh() && IsValid(M_Placement) && IsValid(M_Activate) && IsValid(M_Idle) && IsValid(M_Fire))
	{
		return true;
	}
	RTSFunctionLibrary::ReportError(TEXT("Soviet flame turret is missing a presentation asset"));
	return false;
}

void ASovietFlameTurret::BeginPlay_InitAnimationInstance()
{
	if (not GetIsValidPresentation())
	{
		return;
	}
	M_TurretMesh->SetHiddenInGame(true, false);
	M_PlacementStart = GetWorld()->GetTimeSeconds();
	GetWorldTimerManager().SetTimer(M_DeploymentTimer, this, &ASovietFlameTurret::ActivateTurret,
		SovietFlame::PlacementSeconds);
}

void ASovietFlameTurret::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (not bM_Active || not GetIsValidTurretMesh())
	{
		UpdatePlacement();
		return;
	}
	auto* Mesh = CastChecked<USovietFlameMesh>(GetTurretMesh());
	Mesh->Aim = FRotator(M_AimState.CurrentPitchDegrees, M_AimState.CurrentYawDegrees, 0.);
	Mesh->bTracking = M_TargetingData.GetMode() != ETargetMode::None || GetWorldTimerManager().IsTimerActive(M_FireTimer);
}

void ASovietFlameTurret::UpdatePlacement()
{
	if (not GetIsValidPresentation() || M_Placement->bHiddenInGame)
	{
		return;
	}
	constexpr int32 ProgressIndex = 3;
	const double Elapsed = GetWorld()->GetTimeSeconds() - M_PlacementStart;
	M_Placement->SetCustomPrimitiveDataFloat(ProgressIndex, FMath::Clamp(Elapsed / SovietFlame::PlacementSeconds, 0., 1.));
}

void ASovietFlameTurret::ActivateTurret()
{
	if (not GetIsValidPresentation())
	{
		return;
	}
	M_Placement->SetHiddenInGame(true);
	M_TurretMesh->SetHiddenInGame(false);
	M_TurretMesh->PlayAnimation(M_Activate, false);
	GetWorldTimerManager().SetTimer(M_DeploymentTimer, this, &ASovietFlameTurret::FinishActivation,
		M_Activate->GetPlayLength());
}

void ASovietFlameTurret::FinishActivation()
{
	bM_Active = true;
	ResumeIdle();
}

void ASovietFlameTurret::ResumeIdle()
{
	if (not GetIsValidPresentation())
	{
		return;
	}
	M_TurretMesh->PlayAnimation(M_Idle, true);
}

void ASovietFlameTurret::FireAllWeapons()
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	if (not bM_Active || not GetIsValidTurretMesh())
	{
		return;
	}
	auto* Mesh = CastChecked<USovietFlameMesh>(GetTurretMesh());
	Mesh->Aim = FRotator(M_AimState.CurrentPitchDegrees, M_AimState.CurrentYawDegrees, 0.);
	Mesh->bTracking = true;
	Super::FireAllWeapons();
}

void ASovietFlameTurret::PlayWeaponAnimation(const int32 WeaponIndex, const EWeaponFireMode FireMode,
	const int32 WeaponCalibre)
{
	Super::PlayWeaponAnimation(WeaponIndex, FireMode, WeaponCalibre);
	if (not GetIsValidPresentation())
	{
		return;
	}
	M_TurretMesh->PlayAnimation(M_Fire, false);
	GetWorldTimerManager().SetTimer(M_FireTimer, this, &ASovietFlameTurret::ResumeIdle, M_Fire->GetPlayLength());
}

void ASovietFlameTurret::UnitDies(const ERTSDeathType DeathType)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::GetIsConnectedClient(GetWorld()))
	{
		return;
	}
	if (not IsUnitAlive())
	{
		return;
	}
	GetWorldTimerManager().ClearTimer(M_DeploymentTimer);
	GetWorldTimerManager().ClearTimer(M_FireTimer);
	Super::UnitDies(DeathType);
	Destroy();
}
