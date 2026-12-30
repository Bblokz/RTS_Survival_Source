// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDCloud.h"

#include "Components/SkeletalMeshComponent.h"
#include "RTS_Survival/Navigation/RTSNavAgents/ERTSNavAgents.h"
#include "RTS_Survival/RTSComponents/ArmorCalculationComponent/VehicleModules/VehicleModuleDamageEvent.h"
#include "RTS_Survival/RTSComponents/HealthComponent.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"

namespace PDCloudUnitStatics
{
	// The last bodies fade in this time.
	constexpr float FadeSeconds = 2.f;
	constexpr float GoneSeconds = 0.1f;
}

float PDClouds::GetShareFelt(const FPDCloudWeakness& Weakness, const FDamageEvent& DamageEvent,
                             const AActor* const DamageCauser)
{
	if (FRTSWeaponHelpers::GetRTSDamageType(DamageEvent) == ERTSDamageType::Fire)
	{
		return Weakness.Fire;
	}
	if (DamageEvent.IsOfType(FVehicleModuleDamageEvent::ClassID))
	{
		const FVehicleModuleDamageEvent& Hit = static_cast<const FVehicleModuleDamageEvent&>(DamageEvent);
		return Hit.HitContext.DeliveryType == EVehicleModuleDelivery::Ballistic ? Weakness.Direct : Weakness.Blast;
	}
	return IsValid(DamageCauser) ? Weakness.Blast : Weakness.Direct;
}

APDCloud::APDCloud(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	NavAgentType = ERTSNavAgents::MediumTank;
	Cloud = CreateDefaultSubobject<UPDCloudComponent>(TEXT("Cloud"));
	Cloud->SetupAttachment(RootComponent);
}

FPDCorpse APDCloud::GetCorpse() const
{
	FPDCorpse Corpse;
	Corpse.LieSeconds = PDCloudUnitStatics::FadeSeconds;
	Corpse.SinkSeconds = PDCloudUnitStatics::GoneSeconds;
	Corpse.SinkDepthCm = 0.f;
	return Corpse;
}

void APDCloud::BeginPlay_SetupNativeVehicle()
{
	Super::BeginPlay_SetupNativeVehicle();
	if (IsValid(ChassisMesh))
	{
		// The ball is only there to be hit. Without its children: the cloud may hang on it.
		ChassisMesh->SetVisibility(false, false);
	}
	if (IsValid(Cloud))
	{
		// Each has another number for a long while; the shader only takes small ones.
		constexpr int32 Numbers = 500;
		Cloud->StartCloud(GetLook(), static_cast<int32>(GetUniqueID() % Numbers));
	}
}

void APDCloud::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (not IsValid(Cloud))
	{
		return;
	}
	if (not GetIsLyingDead() && GetIsValidHealthComponent())
	{
		Cloud->SetHealthShare(HealthComponent->GetHealthPercentage());
		Cloud->SetVictim(FindVictim());
	}
	Cloud->UpdateCloud(DeltaSeconds);
}

float APDCloud::TakeDamage(const float DamageAmount, FDamageEvent const& DamageEvent, AController* const EventInstigator,
                           AActor* const DamageCauser)
{
	return Super::TakeDamage(DamageAmount * PDClouds::GetShareFelt(GetWeakness(), DamageEvent, DamageCauser), DamageEvent,
	                         EventInstigator, DamageCauser);
}

void APDCloud::PlayDeathPose(const FVector& /*Push*/)
{
	if (IsValid(Cloud))
	{
		Cloud->SetHealthShare(0.f);
		Cloud->SetVictim({});
	}
}
