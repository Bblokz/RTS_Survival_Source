// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.
#include "EmbeddedShrapnelTurret.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/StaticMesh.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Weapons/Turret/StandaloneTurret/SovietShrapnelTurret.h"
#include "TimerManager.h"

namespace RoofStation
{
constexpr double Scale = .38;
const FVector Pivot(0., 0., 142.);
const FName Outlet(TEXT("RoofOutlet"));
constexpr float FlashSeconds = .095f;
constexpr double Kick = 8.;
constexpr double TracerWidth = 2.6;

template<typename Asset>
Asset* Load(const TCHAR* Name)
{
	const FString Path = FString(TEXT("/Game/RTS_Survival/Blueprints/Turrets/StandaloneTurrets/RusShrapnel/")) + Name;
	ConstructorHelpers::FObjectFinder<Asset> Finder(*Path);
	return Finder.Object;
}
}

AEmbeddedShrapnelTurret::AEmbeddedShrapnelTurret()
{
	using namespace RoofStation;
	InfantryTurretSettings.bEngageInfantryOnly = true;
	InfantryTurretSettings.bIgnoreHostAttackOrders = true;
	WeaponMesh->SetupAttachment(TurretRoot);
	WeaponMesh->SetRelativeTransform(FTransform(FRotator::ZeroRotator, Pivot, FVector(Scale)));
	auto* Shield = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RoofShield"));
	Shield->SetupAttachment(TurretRoot);
	Shield->SetRelativeTransform(WeaponMesh->GetRelativeTransform());
	Shield->SetStaticMesh(Load<UStaticMesh>(TEXT("SM_Shrapnel_Swivel")));
	auto* Base = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RoofRing"));
	Base->SetupAttachment(Shield);
	Base->SetRelativeLocation(FVector(0., 0., -Pivot.Z));
	Base->SetStaticMesh(Load<UStaticMesh>(TEXT("SM_Shrapnel_Base")));
	auto* Frame = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RoofFrame"));
	Frame->SetupAttachment(WeaponMesh);
	Frame->SetStaticMesh(Load<UStaticMesh>(TEXT("SM_Shrapnel_Yoke")));
	M_Trails = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("RoofTracers"));
	M_Trails->SetupAttachment(TurretRoot);
	M_Trails->SetStaticMesh(Load<UStaticMesh>(TEXT("SM_Shrapnel_Streak")));
	M_Trails->SetMaterial(0, Load<UMaterialInterface>(TEXT("M_Shrapnel_Trail")));
	M_Trails->SetCastShadow(false);
	M_Trails->bDisallowNanite = true;
	auto* Flash = CreateDefaultSubobject<UPointLightComponent>(TEXT("RoofFlash"));
	Flash->SetupAttachment(WeaponMesh, Outlet);
	Flash->SetVisibility(false);
	Flash->SetCastShadows(false);
	Flash->SetLightColor(FLinearColor(1.f, .28f, .04f));
	Flash->SetAttenuationRadius(380.f);
	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> Smoke(
		TEXT("/Game/RTS_Survival/SpecialEffects/Smoke/SmokeVol1/Niagara/NS_SmokePuff4c"));
	auto* Puff = CreateDefaultSubobject<UNiagaraComponent>(TEXT("RoofSmoke"));
	Puff->SetupAttachment(WeaponMesh, Outlet);
	Puff->SetAutoActivate(false);
	Puff->SetAsset(Smoke.Object);
	Puff->SetRelativeScale3D(FVector(.55));
}

bool AEmbeddedShrapnelTurret::GetIsValidStation() const
{
	if (IsValid(WeaponMesh) && IsValid(M_Trails) && WeaponMesh->DoesSocketExist(RoofStation::Outlet))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "WeaponMesh, RoofOutlet or M_Trails", "GetIsValidStation", this);
	return false;
}

void AEmbeddedShrapnelTurret::BeginPlay()
{
	Super::BeginPlay();
	if (not GetIsValidStation() || GetWeaponCount() != 0)
	{
		return;
	}
	for (UStaticMeshComponent* Part : TInlineComponentArray<UStaticMeshComponent*>(this))
	{
		if (IsValid(Part) && Part != M_Trails)
		{
			Part->SetMaterial(0, WeaponMesh->GetMaterial(0));
		}
	}
	const int32 Player = GetOwningPlayerForWeaponInit();
	auto* Gun = NewObject<UShrapnelWeaponState>(this);
	Gun->InitializeRoof(*this, *WeaponMesh, Player);
	RegisterNativePassengerWeapon(*Gun, Player);
}

FTransform AEmbeddedShrapnelTurret::GetTurretTransform() const
{
	FTransform Pose = GetActorTransform();
	Pose.SetLocation(Pose.TransformPosition(RoofStation::Pivot));
	return Pose;
}

void AEmbeddedShrapnelTurret::UpdateTargetPitchCPP(const float NewPitch)
{
	Super::UpdateTargetPitchCPP(NewPitch);
	if (not GetIsValidStation())
	{
		return;
	}
	WeaponMesh->SetRelativeRotation(FRotator(TargetPitch, 0., 0.));
}

void AEmbeddedShrapnelTurret::Launch(UShrapnelWeaponState& State)
{
	using namespace RoofStation;
	if (not GetIsValidStation())
	{
		return;
	}
	M_Start = WeaponMesh->GetSocketLocation(Outlet);
	FShrapnelVolley Shot;
	Shot.Target = GetActiveTargetLocation();
	Shot.Origin = Shot.Muzzle = M_Start;
	Shot.Reach = State.GetRawWeaponData().Range;
	M_Trails->ClearInstances();
	WeaponMesh->SetRelativeLocation(Pivot - WeaponMesh->GetRelativeRotation().Vector() * Kick);
	if (auto* Light = FindComponentByClass<UPointLightComponent>())
	{
		Light->SetVisibility(true);
	}
	if (auto* Smoke = FindComponentByClass<UNiagaraComponent>())
	{
		Smoke->Activate(true);
	}
	GetWorldTimerManager().SetTimer(M_FlashTimer, this, &AEmbeddedShrapnelTurret::FinishFlash, FlashSeconds);
	State.ResolveFan(*this, Shot);
}

void AEmbeddedShrapnelTurret::RecordImpact(const FVector& End, const bool bHit, const bool bMetal)
{
	if (not GetIsValidStation())
	{
		return;
	}
	const FVector Segment = End - M_Start;
	constexpr double MeshLength = 100.;
	const double Width = RoofStation::TracerWidth;
	M_Trails->AddInstance(FTransform(Segment.Rotation(), (M_Start + End) * .5,
		FVector(Segment.Size(), Width, Width) / MeshLength), true);
}

void AEmbeddedShrapnelTurret::FinishFlash()
{
	if (not GetIsValidStation())
	{
		return;
	}
	M_Trails->ClearInstances();
	WeaponMesh->SetRelativeLocation(RoofStation::Pivot);
	if (auto* Light = FindComponentByClass<UPointLightComponent>())
	{
		Light->SetVisibility(false);
	}
}
