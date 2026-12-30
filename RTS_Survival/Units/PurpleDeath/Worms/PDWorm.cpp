// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDWorm.h"

#include "Components/SkeletalMeshComponent.h"
#include "RTS_Survival/Navigation/RTSNavAgents/ERTSNavAgents.h"
#include "RTS_Survival/Units/PurpleDeath/Legs/PDWormAnimInstance.h"
#include "RTS_Survival/Units/Tanks/VehicleAvoidance/RTSVehicleFootprint.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"

DEFINE_LOG_CATEGORY_STATIC(LogPDWorm, Log, All);

namespace PDWormStatics
{
	// As a tank: a goal on uneven ground may lie this much higher or lower.
	constexpr float HullHalfHeightCm = 150.f;
}

APDWorm::APDWorm(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	Bite = CreateDefaultSubobject<UPDWormBiteComponent>(TEXT("Bite"));
	NavAgentType = ERTSNavAgents::MediumTank;
}

bool APDWorm::GetNeedsPoseNow() const
{
	const UPDWormAnimInstance* const Body = GetWormBody();
	return IsValid(Body) && IsValid(Bite)
		&& (IsValid(Bite->GetCurrentTargetActor()) || not Body->GetIsCrawling() || GetIsMounted());
}

UPDWormAnimInstance* APDWorm::GetWormBody() const
{
	return IsValid(ChassisMesh) ? Cast<UPDWormAnimInstance>(ChassisMesh->GetAnimInstance()) : nullptr;
}

void APDWorm::SetupWeapons(const int32 OwningPlayer)
{
	Super::SetupWeapons(OwningPlayer);
	if (not IsValid(ChassisMesh) || not IsValid(Bite))
	{
		return;
	}
	const FRTSVehicleFootprint Hull = RTSVehicleFootprint::BuildFromChassisMesh(ChassisMesh);
	M_HullRadius = Hull.GetIsValid() ? FVector2D(Hull.HalfLength, Hull.HalfWidth).Size() : 0.f;
	Bite->OnStrike.BindUObject(this, &APDWorm::OnBiteStrikes);
	Bite->InitBite(*ChassisMesh, OwningPlayer, GetBiteNumbers());
	SetupHullWeapon(Bite);
}

void APDWorm::GetSimpleCollisionCylinder(float& CollisionRadius, float& CollisionHalfHeight) const
{
	if (M_HullRadius <= 0.f)
	{
		Super::GetSimpleCollisionCylinder(CollisionRadius, CollisionHalfHeight);
		return;
	}
	CollisionRadius = M_HullRadius;
	CollisionHalfHeight = PDWormStatics::HullHalfHeightCm;
}

float APDWorm::TakeDamage(const float DamageAmount, const FDamageEvent& DamageEvent, AController* const EventInstigator,
	AActor* const DamageCauser)
{
	UE_LOG(LogPDWorm, Verbose, TEXT("PD_WORM_HURT %s by %s: %.0f, kind %d"), *GetName(), *GetNameSafe(DamageCauser), DamageAmount,
		static_cast<int32>(FRTSWeaponHelpers::GetRTSDamageType(DamageEvent)));
	return Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
}

bool APDWorm::GetMayStartFight()
{
	const EAbilityID Order = GetActiveCommandID();
	return Order == EAbilityID::IdAttack || Order == EAbilityID::IdIdle;
}

void APDWorm::RaiseBeside(const AActor& Target)
{
	UPDWormAnimInstance* const Body = GetWormBody();
	if (not IsValid(Body))
	{
		return;
	}
	if (Body->GetIsCrawling())
	{
		Body->Surface(Target.GetActorLocation());
		return;
	}
	Body->LookAt(Target.GetActorLocation());
}

void APDWorm::PlayStrike(const FVector& WorldTarget, const float Seconds)
{
	UPDWormAnimInstance* const Body = GetWormBody();
	if (not IsValid(Body))
	{
		return;
	}
	if (Body->GetIsCrawling())
	{
		Body->Surface(WorldTarget);
		return;
	}
	Body->LookAt(WorldTarget);
	Body->Strike(WorldTarget, Seconds);
}

void APDWorm::PlayDeathPose(const FVector& Push)
{
	if (IsValid(Bite))
	{
		Bite->CancelBite();
	}
	if (UPDWormAnimInstance* const Body = GetWormBody())
	{
		// The unit itself sinks into the ground and takes the body along.
		constexpr bool bSinksAway = false;
		Body->StartDeath(bSinksAway);
	}
	OnWormDied();
}
