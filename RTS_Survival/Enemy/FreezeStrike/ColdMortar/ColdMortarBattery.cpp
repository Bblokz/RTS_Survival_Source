// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ColdMortarBattery.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventNotes.h"

#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "UObject/ConstructorHelpers.h"
#include "RTS_Survival/Enemy/FreezeStrike/FreezeStrikeSettings.h"
#include "RTS_Survival/GameUI/Healthbar/W_HealthBar.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Utils/CollisionSetup/FRTS_CollisionSetup.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/WorldCampaign/FreezeChain/WorldFreezeChainSettings.h"

namespace ColdMortarBatteryConstants
{
	const TCHAR* const HealthBarWidgetPath =
		TEXT("/Game/RTS_Survival/Blueprints/GameUI/InLevelAttachmentWidgets/W_BpHealthBar");
	// The bar floats this far above the top of the mortar.
	constexpr float HealthBarClearance = 150.f;
	// Aim heights as a share of the mortar's height: base, middle and upper part.
	constexpr float AimHeightShares[] = {0.15f, 0.35f, 0.55f, 0.75f};
	// Used when the mesh could not be loaded, so the mortar can still be hit and the mission can still be won.
	const FVector FallbackHalfSize(300.f, 300.f, 400.f);
	constexpr float SmallestMeshHeight = 1.f;
}

UColdMortarRTSComponent::UColdMortarRTSComponent()
{
	UnitType = EAllUnitType::UNType_GarrisonBuilding;
	bAddToGameState = true;
	FormationUnitInnerRadius = 0.f;
}

UColdMortarHealthComponent::UColdMortarHealthComponent()
{
	static ConstructorHelpers::FClassFinder<UW_HealthBar> HealthBarFinder(
		ColdMortarBatteryConstants::HealthBarWidgetPath);
	if (HealthBarFinder.Succeeded())
	{
		HealthBarWidgetClass = HealthBarFinder.Class;
	}
}

void UColdMortarHealthComponent::SetHealthBarHeight(const float HeightAboveOrigin)
{
	RelativeWidgetOffset = FVector(0.f, 0.f, HeightAboveOrigin);
}

AColdMortarBattery::AColdMortarBattery(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	PrimaryActorTick.bCanEverTick = false;

	M_MortarMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("MortarMesh"));
	M_MortarMesh->SetMobility(EComponentMobility::Movable);
	M_MortarMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	M_MortarMesh->SetCanEverAffectNavigation(false);
	SetRootComponent(M_MortarMesh);

	M_HitBox = CreateDefaultSubobject<UBoxComponent>(TEXT("HitBox"));
	M_HitBox->SetupAttachment(M_MortarMesh);
	M_HitBox->SetUsingAbsoluteScale(true);
	M_HitBox->SetCanEverAffectNavigation(true);

	M_MortarRTSComponent = CreateDefaultSubobject<UColdMortarRTSComponent>(TEXT("RTSComponent"));
	M_MortarHealthComponent = CreateDefaultSubobject<UColdMortarHealthComponent>(TEXT("HealthComponent"));
}

void AColdMortarBattery::BeginPlay()
{
	// Before Super: the components read the bar height and the collision when they begin play.
	BeginPlay_SetupMesh();
	BeginPlay_SetupHitBox();
	Super::BeginPlay();

	if (GetIsValidHealthComponent())
	{
		HealthComponent->SetMaxHealth(GetDefault<UFreezeStrikeSettings>()->ColdMortarMaxHealth);
	}
}

void AColdMortarBattery::BeginPlay_SetupMesh()
{
	using namespace ColdMortarBatteryConstants;
	M_ScaledHalfSize = FallbackHalfSize;
	M_ScaledCentre = FVector(0.f, 0.f, FallbackHalfSize.Z);
	UStaticMesh* const MortarMesh = UWorldFreezeChainSettings::Get()->RelayMesh.LoadSynchronous();
	if (not IsValid(MortarMesh))
	{
		RTSFunctionLibrary::ReportError(TEXT("Cold Mortar: the relay mesh of the freeze chain settings could not be ")
			TEXT("loaded; the mortar stands invisible but can still be destroyed."));
		return;
	}

	// The mesh is the campaign map's small piece; in a mission it is scaled up to a building.
	const FBoxSphereBounds MeshBounds = MortarMesh->GetBounds();
	const float MeshHeight = FMath::Max(MeshBounds.BoxExtent.Z * 2.f, SmallestMeshHeight);
	const float MeshScale = GetDefault<UFreezeStrikeSettings>()->ColdMortarHeight / MeshHeight;
	M_MortarMesh->SetStaticMesh(MortarMesh);
	M_MortarMesh->SetWorldScale3D(FVector(MeshScale));
	M_ScaledHalfSize = MeshBounds.BoxExtent * MeshScale;
	M_ScaledCentre = MeshBounds.Origin * MeshScale;
}

void AColdMortarBattery::BeginPlay_SetupHitBox()
{
	M_HitBox->SetBoxExtent(M_ScaledHalfSize);
	M_HitBox->SetRelativeLocation(M_ScaledCentre / M_MortarMesh->GetRelativeScale3D());
	if (GetIsValidRTSComponent())
	{
		FRTS_CollisionSetup::SetupArmorMeshCollision(M_HitBox, RTSComponent->GetOwningPlayer());
	}
	// Like the walls: with physics collision the box cuts the navmesh, so units path around the mortar.
	M_HitBox->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);

	const float TopOfMortar = M_ScaledCentre.Z + M_ScaledHalfSize.Z;
	M_MortarHealthComponent->SetHealthBarHeight(TopOfMortar + ColdMortarBatteryConstants::HealthBarClearance);
}

void AColdMortarBattery::GetAimOffsetPoints(TArray<FVector>& OutLocalOffsets) const
{
	const float Height = M_ScaledHalfSize.Z * 2.f;
	const float BaseZ = M_ScaledCentre.Z - M_ScaledHalfSize.Z;
	// Local offsets are scaled with the actor again, so they are given in unscaled units.
	const float ActorScale = FMath::Max(GetActorScale3D().Z, UE_KINDA_SMALL_NUMBER);
	for (const float HeightShare : ColdMortarBatteryConstants::AimHeightShares)
	{
		OutLocalOffsets.Add(FVector(M_ScaledCentre.X, M_ScaledCentre.Y, BaseZ + Height * HeightShare) / ActorScale);
	}
}

void AColdMortarBattery::UnitDies(const ERTSDeathType DeathType)
{
	if (not IsUnitAlive())
	{
		return;
	}

	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	if (FRTSPlayerStates::NetworkWorlds && FRTSNetHostEvents::Enabled(GetWorld()))
	{
		FRTSNetDeathLook Look;
		Look.Flags = uint8(DeathType);
		FRTSNetEventNotes::NoteDeath(*this, Look);
	}
	SetUnitDying();
	OnUnitDies.Broadcast();
	if (GetIsValidRTSComponent())
	{
		RTSComponent->DeregisterFromGameState();
	}

	if (GetIsValidHealthComponent())
	{
		HealthComponent->HideHealthBar();
	}

	UnitDies_SwapToWreck();
}

void AColdMortarBattery::UnitDies_SwapToWreck()
{
	// The wreck stays as scenery: nothing can hit or target it any more.
	M_HitBox->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	UStaticMesh* const WreckMesh = UWorldFreezeChainSettings::Get()->RelayWreckMesh.LoadSynchronous();
	if (IsValid(WreckMesh))
	{
		M_MortarMesh->SetStaticMesh(WreckMesh);
	}
}
