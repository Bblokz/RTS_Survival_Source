// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDContactWeaponComponent.h"

#include "Components/SkeletalMeshComponent.h"
#include "PDReach.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Utils/CollisionSetup/RTSPlayerCollision.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace PDContactWeaponStatics
{
	// The stab starts this far behind the bow, so that it also hits something the bow is pressed into.
	constexpr float StartBehindBowCm = 100.f;
	// Further round than anything can be; limits of 0 would mean that there are none.
	const FVector2D ClosedYaw(1000.0, 1001.0);
}

void UPDContactWeaponComponent::InitContactWeapon(const FPDContact& Contact, USkeletalMeshComponent& Chassis,
                                                  UMeshComponent& StabPoint, const int32 OwningPlayer)
{
	M_Contact = Contact;
	M_Chassis = &Chassis;
	M_Footprint = RTSVehicleFootprint::BuildFromChassisMesh(&Chassis);
	if (not M_Footprint.GetIsValid())
	{
		RTSFunctionLibrary::ReportError("The mesh has no collision body, so its contact weapon has no place: "
			+ GetNameSafe(GetOwner()));
	}
	PlaceStabPoint(StabPoint);
	FHullWeaponSettings Settings;
	Settings.MinMaxYaw = FVector2D(-Contact.YawDegrees, Contact.YawDegrees);
	InitHullWeaponComponent(&StabPoint, Settings);

	FInitWeaponStatTrace Weapon;
	Weapon.OwningPlayer = OwningPlayer;
	Weapon.WeaponName = Contact.WeaponName;
	Weapon.WeaponBurstMode = EWeaponFireMode::Single;
	Weapon.WeaponOwner = TScriptInterface<IWeaponOwner>(this);
	Weapon.MeshComponent = &StabPoint;
	Weapon.WeaponVFX = ContactVfx;
	SetupTraceWeapon(Weapon);
}

void UPDContactWeaponComponent::PlaceStabPoint(UMeshComponent& StabPoint) const
{
	const FVector Backwards = -M_Chassis->GetForwardVector().GetSafeNormal2D();
	StabPoint.SetWorldLocation(GetBowLocation() + Backwards * PDContactWeaponStatics::StartBehindBowCm);
}

FVector UPDContactWeaponComponent::GetBowLocation() const
{
	const AActor* const Vehicle = GetOwner();
	if (not IsValid(Vehicle) || not M_Chassis.IsValid())
	{
		return FVector::ZeroVector;
	}
	const FVector2D Forward = FVector2D(Vehicle->GetActorForwardVector()).GetSafeNormal();
	const FVector2D Bow = M_Footprint.GetWorldCenter(FVector2D(Vehicle->GetActorLocation()), Forward)
		+ Forward * M_Footprint.HalfLength;
	return FVector(Bow, M_Chassis->Bounds.Origin.Z);
}

UWeaponStateTrace* UPDContactWeaponComponent::CreateTraceState()
{
	M_Sting = NewObject<UWeaponStateSting>(this);
	M_Sting->OnStab.BindUObject(this, &UPDContactWeaponComponent::OnWeaponStab);
	return M_Sting;
}

void UPDContactWeaponComponent::OnWeaponStab(const FVector& WorldTarget)
{
	OnStab.ExecuteIfBound(WorldTarget);
}

void UPDContactWeaponComponent::SetIsHoldingStab(const bool bIsHolding)
{
	if (bM_IsHoldingStab == bIsHolding)
	{
		return;
	}
	bM_IsHoldingStab = bIsHolding;
	FHullWeaponSettings Settings;
	Settings.MinMaxYaw = bIsHolding ? PDContactWeaponStatics::ClosedYaw
		                     : FVector2D(-M_Contact.YawDegrees, M_Contact.YawDegrees);
	SetHullWeaponLimits(Settings);
}

void UPDContactWeaponComponent::HurtThroughArmor(AActor& Target, const float Damage)
{
	if (IsValid(M_Sting))
	{
		M_Sting->HurtThroughArmor(Target, Damage);
	}
}

bool UPDContactWeaponComponent::GetIsTargetInRange(const FVector& TargetLocation, const FVector& /*WeaponLocation*/) const
{
	const AActor* const Target = GetCurrentTargetActor();
	if (not IsValid(Target))
	{
		// Ordered to attack the ground.
		return FVector::DistSquared2D(GetBowLocation(), TargetLocation) <= FMath::Square(M_Contact.ReachCm);
	}
	const TOptional<bool> Answer = OnAskIsInReach.IsBound() ? OnAskIsInReach.Execute(*Target) : TOptional<bool>();
	return Answer.IsSet() ? Answer.GetValue() : GetIsBeside(*Target);
}

bool UPDContactWeaponComponent::GetIsBeside(const AActor& Target) const
{
	return GetGapTo(Target) <= M_Contact.ReachCm;
}

float UPDContactWeaponComponent::GetGapTo(const AActor& Target) const
{
	const AActor* const Vehicle = GetOwner();
	const URTSComponent* const RTS = IsValid(Vehicle) ? Vehicle->FindComponentByClass<URTSComponent>() : nullptr;
	if (not IsValid(RTS))
	{
		return TNumericLimits<float>::Max();
	}
	// From the middle and not from the bow: steering keeps hulls apart, and a creature that passed its target with the
	// bow pointing elsewhere would circle round it.
	const FVector Middle = GetBowLocation() - Vehicle->GetActorForwardVector().GetSafeNormal2D() * M_Footprint.HalfLength;
	FVector Surface;
	return PDReach::FindNearestSurface(Target, Middle,
	                                   FRTSPlayerCollision::GetWeaponTraceChannel(RTS->GetOwningPlayer()), Surface)
		- M_Footprint.HalfLength;
}
