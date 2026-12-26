// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PurpleDeathTarget.h"

#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "PurpleDeathMeshes.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/GameUI/Healthbar/W_HealthBar.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Utils/CollisionSetup/FRTS_CollisionSetup.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"
#include "UObject/ConstructorHelpers.h"

namespace PurpleDeathTarget
{
	const TCHAR* const HealthBarWidgetPath =
		TEXT("/Game/RTS_Survival/Blueprints/GameUI/InLevelAttachmentWidgets/W_BpHealthBar");
	constexpr float HealthBarClearance = 120.f;
	// Aim heights as a share of the target's height.
	constexpr float AimHeightShares[] = {0.2f, 0.4f, 0.6f, 0.8f};
	constexpr float BoilGrowSeconds = 3.f;
	constexpr float BoilStartScale = 0.1f;
}

UPurpleDeathRTSComponent::UPurpleDeathRTSComponent()
{
	UnitType = EAllUnitType::UNType_GarrisonBuilding;
	bAddToGameState = true;
	FormationUnitInnerRadius = 0.f;
}

UPurpleDeathHealthComponent::UPurpleDeathHealthComponent()
{
	static ConstructorHelpers::FClassFinder<UW_HealthBar> HealthBarFinder(PurpleDeathTarget::HealthBarWidgetPath);
	if (HealthBarFinder.Succeeded())
	{
		HealthBarWidgetClass = HealthBarFinder.Class;
	}
}

void UPurpleDeathHealthComponent::SetHealthBarHeight(const float HeightAboveOrigin)
{
	RelativeWidgetOffset = FVector(0.f, 0.f, HeightAboveOrigin);
}

APurpleDeathTarget::APurpleDeathTarget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	M_HitBox = CreateDefaultSubobject<UBoxComponent>(TEXT("HitBox"));
	M_HitBox->SetCanEverAffectNavigation(false);
	SetRootComponent(M_HitBox);

	M_BoilMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BoilMesh"));
	M_BoilMesh->SetupAttachment(M_HitBox);
	M_BoilMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	M_BoilMesh->SetCanEverAffectNavigation(false);
	M_BoilMesh->SetCastShadow(false);
	M_BoilMesh->bReceivesDecals = false;

	M_TargetRTSComponent = CreateDefaultSubobject<UPurpleDeathRTSComponent>(TEXT("RTSComponent"));
	M_TargetHealthComponent = CreateDefaultSubobject<UPurpleDeathHealthComponent>(TEXT("HealthComponent"));
}

UClass* APurpleDeathTarget::GetClassOfKind(const EPurpleDeathTargetKind Kind)
{
	switch (Kind)
	{
	case EPurpleDeathTargetKind::ArteryWeakSpot: return APurpleDeathWeakSpotTarget::StaticClass();
	case EPurpleDeathTargetKind::Heart: return APurpleDeathHeartTarget::StaticClass();
	case EPurpleDeathTargetKind::Boil: return APurpleDeathBoilTarget::StaticClass();
	default: return APurpleDeathNestTarget::StaticClass();
	}
}

void APurpleDeathTarget::BeginPlay()
{
	// Before Super: the components read the bar height and the collision when they begin play.
	BeginPlay_SetupHitBox();
	BeginPlay_SetupBoil();
	Super::BeginPlay();
}

void APurpleDeathTarget::BeginPlay_SetupHitBox()
{
	M_HitBox->SetBoxExtent(M_HalfSize);
	if (GetIsValidRTSComponent())
	{
		FRTS_CollisionSetup::SetupArmorMeshCollision(M_HitBox, RTSComponent->GetOwningPlayer());
	}
	M_TargetHealthComponent->SetHealthBarHeight(M_HalfSize.Z + PurpleDeathTarget::HealthBarClearance);
}

void APurpleDeathTarget::BeginPlay_SetupBoil()
{
	if (M_Kind != EPurpleDeathTargetKind::Boil)
	{
		return;
	}
	FPurpleDeathMeshes::Apply(*M_BoilMesh, TEXT("SM_PD_Boil"), M_HalfSize);
	M_BoilMesh->SetRelativeLocation(FVector(0.f, 0.f, -M_HalfSize.Z));
	M_BoilMesh->SetRelativeScale3D(M_BoilMesh->GetRelativeScale3D() * PurpleDeathTarget::BoilStartScale);
	SetActorTickEnabled(true);
}

void APurpleDeathTarget::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	const bool bWasListed = IsValid(M_TargetRTSComponent) && M_TargetRTSComponent->GetAddToGameState();
	if (bWasListed && EndPlayReason == EEndPlayReason::Destroyed)
	{
		M_TargetRTSComponent->DeregisterFromGameState();
	}
	Super::EndPlay(EndPlayReason);
}

void APurpleDeathTarget::Tick(const float DeltaTime)
{
	Super::Tick(DeltaTime);
	// Only a new boil ticks, until it is full grown.
	const float ShareBefore = FMath::Lerp(PurpleDeathTarget::BoilStartScale, 1.f,
	                                      FMath::Min(M_Age / PurpleDeathTarget::BoilGrowSeconds, 1.f));
	M_Age += DeltaTime;
	const float ShareNow = FMath::Lerp(PurpleDeathTarget::BoilStartScale, 1.f,
	                                   FMath::Min(M_Age / PurpleDeathTarget::BoilGrowSeconds, 1.f));
	M_BoilMesh->SetRelativeScale3D(M_BoilMesh->GetRelativeScale3D() * (ShareNow / ShareBefore));
	if (M_Age >= PurpleDeathTarget::BoilGrowSeconds)
	{
		SetActorTickEnabled(false);
	}
}

void APurpleDeathTarget::SetHealth(const float MaxHealth, const float ShareLeft)
{
	if (not GetIsValidHealthComponent())
	{
		return;
	}
	HealthComponent->SetMaxHealth(MaxHealth);
	HealthComponent->SetCurrentHealth(MaxHealth * FMath::Clamp(ShareLeft, 0.01f, 1.f));
}

float APurpleDeathTarget::GetHealthShare() const
{
	if (not GetIsValidHealthComponent())
	{
		return 1.f;
	}
	return HealthComponent->GetCurrentHealth() / FMath::Max(HealthComponent->GetMaxHealth(), 1.f);
}

void APurpleDeathTarget::GetAimOffsetPoints(TArray<FVector>& OutLocalOffsets) const
{
	for (const float HeightShare : PurpleDeathTarget::AimHeightShares)
	{
		OutLocalOffsets.Add(FVector(0.f, 0.f, (HeightShare * 2.f - 1.f) * M_HalfSize.Z));
	}
}

float APurpleDeathTarget::TakeDamage(const float DamageAmount, FDamageEvent const& DamageEvent,
                                     AController* EventInstigator, AActor* DamageCauser)
{
	bM_HasBeenHit = true;
	const int32 Attacker = FRTSPlayers::GetOwningPlayerOfActor(DamageCauser);
	if (Attacker != INDEX_NONE)
	{
		M_LastAttacker = Attacker;
	}
	const bool bIsFlame = FRTSWeaponHelpers::GetRTSDamageType(DamageEvent) == ERTSDamageType::Fire;
	return Super::TakeDamage(bIsFlame ? DamageAmount * M_FlameDamageMultiplier : DamageAmount, DamageEvent, EventInstigator,
	                         DamageCauser);
}

APurpleDeathNestTarget::APurpleDeathNestTarget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	M_Kind = EPurpleDeathTargetKind::Nest;
	M_HalfSize = FVector(330.f, 330.f, 145.f);
}

APurpleDeathWeakSpotTarget::APurpleDeathWeakSpotTarget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	M_Kind = EPurpleDeathTargetKind::ArteryWeakSpot;
	M_HalfSize = FVector(150.f, 150.f, 100.f);
}

APurpleDeathHeartTarget::APurpleDeathHeartTarget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	M_Kind = EPurpleDeathTargetKind::Heart;
	M_HalfSize = FVector(600.f, 600.f, 400.f);
}

APurpleDeathBoilTarget::APurpleDeathBoilTarget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	M_Kind = EPurpleDeathTargetKind::Boil;
	M_HalfSize = FVector(110.f, 110.f, 90.f);
}
