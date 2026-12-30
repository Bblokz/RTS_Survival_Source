// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDContactVehicle.h"

#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Player/Abilities.h"
#include "RTS_Survival/Units/PurpleDeath/Legs/PDVehicleLegsAnimInstance.h"

namespace PDContactVehicleStatics
{
	constexpr float TurnCheckSeconds = 0.2f;
	// Below the yaw that every contact weapon reaches, so that it always gets to stab.
	constexpr float TurnFromDegrees = 25.f;
}

APDContactVehicle::APDContactVehicle(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	ContactWeapon = CreateDefaultSubobject<UPDContactWeaponComponent>(TEXT("ContactWeapon"));
}

void APDContactVehicle::SetupWeapons(const int32 OwningPlayer)
{
	if (not IsValid(ChassisMesh) || not IsValid(ContactWeapon))
	{
		return;
	}
	M_StabPoint = NewObject<UStaticMeshComponent>(this, TEXT("StabPoint"));
	M_StabPoint->SetupAttachment(ChassisMesh);
	M_StabPoint->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	M_StabPoint->SetCanEverAffectNavigation(false);
	M_StabPoint->RegisterComponent();
	ContactWeapon->OnStab.BindUObject(this, &APDContactVehicle::OnStab);
	ContactWeapon->InitContactWeapon(GetContact(), *ChassisMesh, *M_StabPoint, OwningPlayer);
	SetupHullWeapon(ContactWeapon);
}

void APDContactVehicle::OnStab(const FVector& WorldTarget)
{
	if (UPDVehicleLegsAnimInstance* const Legs = GetLegs())
	{
		Legs->PlayLunge(WorldTarget, GetContact().SecondsBetween);
	}
}

void APDContactVehicle::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (FRTSNetRole::GetIsConnectedClient(*this) || not IsUnitAlive() || not IsValid(ContactWeapon))
	{
		return;
	}
	M_SecondsToTurnCheck -= DeltaSeconds;
	if (M_SecondsToTurnCheck <= 0.f)
	{
		M_SecondsToTurnCheck = PDContactVehicleStatics::TurnCheckSeconds;
		UpdateTurnToTarget();
	}
	if (not bM_TurnsBowToTarget)
	{
		return;
	}
	// The last steps are with nothing left to turn, until the hull stands still.
	bM_TurnsBowToTarget = not ApplyRotateTowardsStep(GetYawToTarget(), DeltaSeconds);
}

bool APDContactVehicle::GetMayTurnToTarget()
{
	const EAbilityID Order = GetActiveCommandID();
	return GetIsOnGround() && (Order == EAbilityID::IdAttack || Order == EAbilityID::IdIdle);
}

void APDContactVehicle::UpdateTurnToTarget()
{
	const AActor* const Target = ContactWeapon->GetCurrentTargetActor();
	if (bM_TurnsBowToTarget || not IsValid(Target))
	{
		return;
	}
	bM_TurnsBowToTarget = GetMayTurnToTarget()
		&& FMath::Abs(GetYawToTarget()) > PDContactVehicleStatics::TurnFromDegrees && ContactWeapon->GetIsBeside(*Target);
}

float APDContactVehicle::GetYawToTarget()
{
	const AActor* const Target = ContactWeapon->GetCurrentTargetActor();
	if (not IsValid(Target) || not GetMayTurnToTarget())
	{
		return 0.f;
	}
	const FVector ToTarget = Target->GetActorLocation() - GetActorLocation();
	return FMath::FindDeltaAngleDegrees(GetActorRotation().Yaw, ToTarget.Rotation().Yaw);
}
