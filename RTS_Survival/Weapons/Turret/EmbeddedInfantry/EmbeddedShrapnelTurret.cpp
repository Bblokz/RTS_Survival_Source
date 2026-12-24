// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.
#include "RTS_Survival/Weapons/Turret/EmbeddedInfantry/EmbeddedShrapnelTurret.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"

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

// Twin station (concept RH_B): base on the roof 55 cm above the gunner's feet, 0.55 scale.
namespace Twin
{
constexpr double Scale = .55;
constexpr double HatchDepth = 55.;
constexpr double SwivelWidening = 1.3;
// Each slide sits half its width plus 4 cm out from the centre line (actor-space cm).
constexpr double BarrelOffset = 28. * Scale + 4.;
const FVector Pivot(0., 0., HatchDepth + 142. * Scale);
// Cradle plate in barrel-mesh units (the barrel is scaled by Scale): 62 forward, 22 under the bore.
const FVector CradleOffset(62., BarrelOffset / Scale, -22.);
// Ready canisters on the roof behind the breech, actor space.
constexpr double CaseX = -55.;
constexpr double CaseSpacing = 7.8;
constexpr double CaseScale = .6;
const FVector CaseHeight(0., 0., HatchDepth + 29. * CaseScale);
}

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
	M_Pivot = Pivot;
	InfantryTurretSettings.bEngageInfantryOnly = true;
	InfantryTurretSettings.bIgnoreHostAttackOrders = true;
	WeaponMesh->SetupAttachment(TurretRoot);
	WeaponMesh->SetRelativeTransform(FTransform(FRotator::ZeroRotator, Pivot, FVector(Scale)));
	M_Shield = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RoofShield"));
	M_Shield->SetupAttachment(TurretRoot);
	M_Shield->SetRelativeTransform(WeaponMesh->GetRelativeTransform());
	M_Shield->SetStaticMesh(Load<UStaticMesh>(TEXT("SM_Shrapnel_Swivel")));
	M_Ring = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RoofRing"));
	M_Ring->SetupAttachment(M_Shield);
	M_Ring->SetRelativeLocation(FVector(0., 0., -Pivot.Z));
	M_Ring->SetStaticMesh(Load<UStaticMesh>(TEXT("SM_Shrapnel_Base")));
	auto* Frame = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RoofFrame"));
	Frame->SetupAttachment(WeaponMesh);
	Frame->SetStaticMesh(Load<UStaticMesh>(TEXT("SM_Shrapnel_Yoke")));
	M_Trails = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("RoofTracers"));
	M_Trails->SetupAttachment(TurretRoot);
	M_Trails->SetStaticMesh(Load<UStaticMesh>(TEXT("SM_Shrapnel_Streak")));
	M_Trails->SetMaterial(0, Load<UMaterialInterface>(TEXT("M_Shrapnel_Trail")));
	M_Trails->SetCastShadow(false);
	M_Trails->bDisallowNanite = true;
	UPointLightComponent* Flash = nullptr;
	UNiagaraComponent* Puff = nullptr;
	CreateMuzzleEffects(*WeaponMesh, TEXT("RoofFlash"), TEXT("RoofSmoke"), Flash, Puff);
	M_Flash = Flash;
	M_Smoke = Puff;
}

void AEmbeddedShrapnelTurret::CreateMuzzleEffects(UStaticMeshComponent& Barrel, const TCHAR* FlashName,
                                                  const TCHAR* SmokeName, UPointLightComponent*& OutFlash,
                                                  UNiagaraComponent*& OutSmoke)
{
	using namespace RoofStation;
	OutFlash = CreateDefaultSubobject<UPointLightComponent>(FlashName);
	OutFlash->SetupAttachment(&Barrel, Outlet);
	OutFlash->SetVisibility(false);
	OutFlash->SetCastShadows(false);
	OutFlash->SetLightColor(FLinearColor(1.f, .28f, .04f));
	OutFlash->SetAttenuationRadius(380.f);
	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> Smoke(
		TEXT("/Game/RTS_Survival/SpecialEffects/Smoke/SmokeVol1/Niagara/NS_SmokePuff4c"));
	OutSmoke = CreateDefaultSubobject<UNiagaraComponent>(SmokeName);
	OutSmoke->SetupAttachment(&Barrel, Outlet);
	OutSmoke->SetAutoActivate(false);
	OutSmoke->SetAsset(Smoke.Object);
	OutSmoke->SetRelativeScale3D(FVector(.55));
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
	if (IsValid(WeaponMesh))
	{
		M_WeaponRest = WeaponMesh->GetRelativeLocation();
	}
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
	Gun->InitializeRoof(*this, *WeaponMesh, Player, GetRoofWeaponName());
	RegisterNativePassengerWeapon(*Gun, Player);
}

FTransform AEmbeddedShrapnelTurret::GetTurretTransform() const
{
	FTransform Pose = GetActorTransform();
	Pose.SetLocation(Pose.TransformPosition(M_Pivot));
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

FEmbeddedRoofBarrel AEmbeddedShrapnelTurret::GetNextBarrel()
{
	return {WeaponMesh, M_Flash, M_Smoke, M_WeaponRest};
}

void AEmbeddedShrapnelTurret::Launch(UShrapnelWeaponState& State)
{
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetRole::BlockClientFire(GetWorld()))
	{
		return;
	}
	ShowLaunch(State, GetActiveTargetLocation());
}

void AEmbeddedShrapnelTurret::NetCopy_Launch(UShrapnelWeaponState& State, const FVector& Target)
{
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		ShowLaunch(State, Target);
	}
}

void AEmbeddedShrapnelTurret::ShowLaunch(UShrapnelWeaponState& State, const FVector& Target)
{
	using namespace RoofStation;
	if (not GetIsValidStation())
	{
		return;
	}
	// Settle a barrel still recoiling from the previous volley before the next one fires.
	if (M_Fired.Mesh)
	{
		FinishFlash();
	}
	M_Fired = GetNextBarrel();
	if (not IsValid(M_Fired.Mesh) || not M_Fired.Mesh->DoesSocketExist(Outlet))
	{
		M_Fired = AEmbeddedShrapnelTurret::GetNextBarrel();
	}
	UStaticMeshComponent* Barrel = M_Fired.Mesh;
	M_Start = Barrel->GetSocketLocation(Outlet);
	FShrapnelVolley Shot;
	Shot.Target = Target;
	Shot.Origin = Shot.Muzzle = M_Start;
	Shot.Reach = State.GetRawWeaponData().Range;
	M_Trails->ClearInstances();
	Barrel->SetRelativeLocation(M_Fired.Rest - Barrel->GetRelativeRotation().Vector() * Kick);
	if (IsValid(M_Fired.Flash))
	{
		M_Fired.Flash->SetVisibility(true);
	}
	if (IsValid(M_Fired.Smoke))
	{
		M_Fired.Smoke->Activate(true);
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
	if (IsValid(M_Fired.Mesh))
	{
		M_Fired.Mesh->SetRelativeLocation(M_Fired.Rest);
	}
	if (IsValid(M_Fired.Flash))
	{
		M_Fired.Flash->SetVisibility(false);
	}
	M_Fired = FEmbeddedRoofBarrel();
}

// ------------------------------------------------------------------------------------------------- twin station

AEmbeddedTwinShrapnelTurret::AEmbeddedTwinShrapnelTurret()
{
	using namespace RoofStation::Twin;
	using RoofStation::Load;
	M_Pivot = Pivot;
	const FVector Left(0., -BarrelOffset, 0.);
	WeaponMesh->SetRelativeTransform(FTransform(FRotator::ZeroRotator, Pivot + Left, FVector(Scale)));
	M_Shield->SetRelativeTransform(FTransform(FRotator::ZeroRotator, Pivot,
	                                          FVector(Scale, Scale * SwivelWidening, Scale)));
	// The ring keeps its round shape under the widened swivel.
	M_Ring->SetRelativeScale3D(FVector(1., 1. / SwivelWidening, 1.));
	M_SecondBarrel = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RoofBarrelRight"));
	M_SecondBarrel->SetupAttachment(TurretRoot);
	M_SecondBarrel->SetRelativeTransform(FTransform(FRotator::ZeroRotator, Pivot - Left, FVector(Scale)));
	auto* Frame = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RoofFrameRight"));
	Frame->SetupAttachment(M_SecondBarrel);
	Frame->SetStaticMesh(Load<UStaticMesh>(TEXT("SM_Shrapnel_Yoke")));
	UPointLightComponent* Flash = nullptr;
	UNiagaraComponent* Puff = nullptr;
	CreateMuzzleEffects(*M_SecondBarrel, TEXT("RoofFlashRight"), TEXT("RoofSmokeRight"), Flash, Puff);
	M_SecondFlash = Flash;
	M_SecondSmoke = Puff;
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cradle(
		TEXT("/Game/RTS_Survival/Blueprints/Turrets/EmbInfantryTurrets/German/SM_RoofShrapnelTwin_Cradle"));
	auto* CradlePlate = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RoofCradle"));
	CradlePlate->SetupAttachment(WeaponMesh);
	CradlePlate->SetRelativeTransform(FTransform(FRotator::ZeroRotator, CradleOffset, FVector(1. / Scale)));
	CradlePlate->SetStaticMesh(Cradle.Object);
	constexpr int32 ReadyCaseCount = 2;
	for (int32 Index = 0; Index < ReadyCaseCount; ++Index)
	{
		auto* Case = CreateDefaultSubobject<UStaticMeshComponent>(Index == 0 ? TEXT("RoofCaseLeft") : TEXT("RoofCaseRight"));
		Case->SetupAttachment(TurretRoot);
		Case->SetRelativeTransform(FTransform(FRotator::ZeroRotator,
		                                      FVector(CaseX, Index == 0 ? -CaseSpacing : CaseSpacing, 0.) + CaseHeight,
		                                      FVector(CaseScale)));
		Case->SetStaticMesh(Load<UStaticMesh>(TEXT("SM_Shrapnel_Case")));
	}
}

bool AEmbeddedTwinShrapnelTurret::GetIsValidSecondBarrel() const
{
	if (IsValid(M_SecondBarrel))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "M_SecondBarrel", "GetIsValidSecondBarrel", this);
	return false;
}

void AEmbeddedTwinShrapnelTurret::CopyBarrelMesh()
{
	if (not IsValid(WeaponMesh) || not GetIsValidSecondBarrel())
	{
		return;
	}
	if (M_SecondBarrel->GetStaticMesh() != WeaponMesh->GetStaticMesh())
	{
		M_SecondBarrel->SetStaticMesh(WeaponMesh->GetStaticMesh());
	}
}

void AEmbeddedTwinShrapnelTurret::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	CopyBarrelMesh();
}

void AEmbeddedTwinShrapnelTurret::BeginPlay()
{
	CopyBarrelMesh();
	if (GetIsValidSecondBarrel())
	{
		M_SecondRest = M_SecondBarrel->GetRelativeLocation();
	}
	Super::BeginPlay();
}

void AEmbeddedTwinShrapnelTurret::UpdateTargetPitchCPP(const float NewPitch)
{
	Super::UpdateTargetPitchCPP(NewPitch);
	if (not GetIsValidSecondBarrel())
	{
		return;
	}
	M_SecondBarrel->SetRelativeRotation(FRotator(TargetPitch, 0., 0.));
}

FEmbeddedRoofBarrel AEmbeddedTwinShrapnelTurret::GetNextBarrel()
{
	bM_FireSecond = not bM_FireSecond;
	if (not bM_FireSecond || not GetIsValidSecondBarrel())
	{
		return Super::GetNextBarrel();
	}
	return {M_SecondBarrel, M_SecondFlash, M_SecondSmoke, M_SecondRest};
}
