// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDBurster.h"

#include "Components/SkeletalMeshComponent.h"
#include "Kismet/GameplayStatics.h"
#include "PDUnitNumbers.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathTarget.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Navigation/RTSNavAgents/ERTSNavAgents.h"
#include "RTS_Survival/Player/Abilities.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/PurpleDeath/Legs/PDVehicleLegsAnimInstance.h"
#include "RTS_Survival/Units/RTSDeathType/RTSDeathType.h"
#include "RTS_Survival/Utils/AOE/FRTS_AOE.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"

namespace PDBursterStatics
{
	constexpr float TargetCheckSeconds = 0.1f;
	// Size of the bone "swell" at the moment it bursts.
	constexpr float FullSwelling = 1.22f;
	// The body is gone at once; the actor stays for the damage that lands a moment later.
	constexpr float SecondsAfterBurst = 1.f;
}

APDBurster::APDBurster(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	NavAgentType = ERTSNavAgents::LightTank;
}

FPDHull APDBurster::GetHull() const
{
	using namespace PDUnitNumbers::Burster;
	return {ETankSubtype::Tank_PD_Burster, Armor, Armor, Armor};
}

FPDContact APDBurster::GetContact() const
{
	using namespace PDUnitNumbers::Burster;
	static const FName BurstName(TEXT("PD_BursterBurst"));
	constexpr float AllAround = 180.f;
	return {BurstName, BurstReachCm, AllAround, SwellSeconds, HuntRangeCm};
}

FPDCorpse APDBurster::GetCorpse() const
{
	constexpr float NoSinking = 0.f;
	return {PDBursterStatics::SecondsAfterBurst, NoSinking};
}

void APDBurster::SetupWeapons(const int32 OwningPlayer)
{
	Super::SetupWeapons(OwningPlayer);
	if (IsValid(ContactWeapon))
	{
		// It finds and holds the target like any weapon, but this creature does nothing but burst.
		ContactWeapon->SetIsHoldingStab(true);
	}
}

void APDBurster::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (not IsUnitAlive() || not IsValid(ContactWeapon))
	{
		return;
	}
	if (GetIsSwelling())
	{
		UpdateSwelling(DeltaSeconds);
		return;
	}
	M_SecondsToTargetCheck -= DeltaSeconds;
	if (M_SecondsToTargetCheck > 0.f || FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	M_SecondsToTargetCheck = PDBursterStatics::TargetCheckSeconds;
	const AActor* const Target = ContactWeapon->GetCurrentTargetActor();
	const EAbilityID Order = GetActiveCommandID();
	// The growth is hostile to a player who has bursters. By itself it does not burst for a spine that grows beside it.
	const bool bMayBurst = Order == EAbilityID::IdAttack
		|| (Order == EAbilityID::IdIdle && IsValid(Target) && not Target->IsA<APurpleDeathTarget>());
	if (bMayBurst && IsValid(Target) && ContactWeapon->GetIsBeside(*Target))
	{
		StartSwelling();
	}
}

void APDBurster::StartSwelling()
{
	constexpr float NoMovement = 0.f;
	SetMobilityRestriction(this, NoMovement, NoMovement, NoMovement);
	SetDeployedPart(DeployedPartChannels::External, true);
}

void APDBurster::UpdateSwelling(const float DeltaSeconds)
{
	if (M_SecondsSwelling <= 0.f && IsValid(SwellSound))
	{
		UGameplayStatics::PlaySoundAtLocation(this, SwellSound, GetActorLocation(), 1.f, 1.f, 0.f, CreatureAttenuation);
	}
	M_SecondsSwelling += DeltaSeconds;
	const float Share = FMath::Min(M_SecondsSwelling / PDUnitNumbers::Burster::SwellSeconds, 1.f);
	if (UPDVehicleLegsAnimInstance* const Legs = GetLegs())
	{
		// Slow at first, then ever faster.
		Legs->SetSwelling(FMath::Lerp(1.f, PDBursterStatics::FullSwelling, FMath::Square(Share)));
	}
	if (Share < 1.f || FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	constexpr float FullDamage = 1.f;
	Burst(FullDamage);
	UnitDies(ERTSDeathType::Kinetic);
}

void APDBurster::UnitDies(const ERTSDeathType DeathType)
{
	if (IsUnitAlive() && not GetIsSwallowed() && not FRTSNetRole::GetIsConnectedClient(*this))
	{
		Burst(PDUnitNumbers::Burster::KilledDamageMlt);
	}
	Super::UnitDies(DeathType);
}

void APDBurster::Burst(const float Scale)
{
	if (bM_HasBurst || not GetIsValidRTSComponent())
	{
		return;
	}
	// First: what it hurts may come back to this creature.
	bM_HasBurst = true;
	using namespace PDUnitNumbers::Burster;
	TArray<TWeakObjectPtr<AActor>> Ignored = {this};
	AActor* const Target = IsValid(ContactWeapon) ? ContactWeapon->GetCurrentTargetActor() : nullptr;
	if (IsValid(Target) && ContactWeapon->GetIsBeside(*Target))
	{
		Ignored.Add(Target);
		ContactWeapon->HurtThroughArmor(*Target, DirectDamage * Scale);
	}
	FRTS_AOE::DealDamageVsRearArmorInRadiusAsync(
		this, GetActorLocation(), AreaRadiusCm, AreaDamage * Scale, AreaFalloffExponent, AreaFullArmorPen,
		AreaArmorPenFalloff, AreaMaxArmorPen, ERTSDamageType::Kinetic,
		FAoeInstigator::HostilesOf(GetRTSComponent()->GetOwningPlayer()), EShieldDamageSource::Mine, Ignored,
		EVehicleModuleSplashPolicy::DamageExternalModules);
}

void APDBurster::PlayDeathPose(const FVector& /*Push*/)
{
	if (IsValid(ChassisMesh))
	{
		ChassisMesh->SetVisibility(false);
	}
	BurstFx.CreateFX(this);
}
