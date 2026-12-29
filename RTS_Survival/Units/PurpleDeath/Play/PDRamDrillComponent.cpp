// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDRamDrillComponent.h"

#include "Components/SkeletalMeshComponent.h"
#include "PDReach.h"
#include "PDUnitNumbers.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Utils/CollisionSetup/RTSPlayerCollision.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace PDRamDrillStatics
{
	// The stab starts this far behind the bow, so that it also hits something the bow is pressed into.
	constexpr float StartBehindBowCm = 100.f;
}

void UPDRamDrillComponent::InitDrill(USkeletalMeshComponent& Chassis, UMeshComponent& DrillPoint,
                                     const int32 OwningPlayer)
{
	M_Chassis = &Chassis;
	M_Footprint = RTSVehicleFootprint::BuildFromChassisMesh(&Chassis);
	if (not M_Footprint.GetIsValid())
	{
		RTSFunctionLibrary::ReportError("The Ram's mesh has no collision body, so its drill has no place: "
			+ GetNameSafe(GetOwner()));
	}
	PlaceDrillPoint(DrillPoint);
	// No limits: whether the target is in front of the bow is part of the range check.
	InitHullWeaponComponent(&DrillPoint, FHullWeaponSettings());

	static const FName DrillName(TEXT("PD_RamDrill"));
	FInitWeaponStatTrace Drill;
	Drill.OwningPlayer = OwningPlayer;
	Drill.WeaponName = DrillName;
	Drill.WeaponBurstMode = EWeaponFireMode::Single;
	Drill.WeaponOwner = TScriptInterface<IWeaponOwner>(this);
	Drill.MeshComponent = &DrillPoint;
	Drill.WeaponVFX = DrillVfx;
	SetupTraceWeapon(Drill);
}

void UPDRamDrillComponent::PlaceDrillPoint(UMeshComponent& DrillPoint) const
{
	const FVector Bow = GetBowLocation();
	const FVector Backwards = -M_Chassis->GetForwardVector().GetSafeNormal2D();
	DrillPoint.SetWorldLocation(Bow + Backwards * PDRamDrillStatics::StartBehindBowCm);
}

FVector UPDRamDrillComponent::GetBowLocation() const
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

UWeaponStateTrace* UPDRamDrillComponent::CreateTraceState()
{
	UWeaponStateSting* const Drill = NewObject<UWeaponStateSting>(this);
	Drill->OnStab.BindUObject(this, &UPDRamDrillComponent::OnDrillStab);
	return Drill;
}

void UPDRamDrillComponent::OnDrillStab(const FVector& WorldTarget)
{
	OnStab.ExecuteIfBound(WorldTarget);
}

bool UPDRamDrillComponent::GetIsTargetInRange(const FVector& TargetLocation, const FVector& /*WeaponLocation*/) const
{
	const FVector Bow = GetBowLocation();
	const AActor* const Target = GetCurrentTargetActor();
	if (not IsValid(Target))
	{
		// Ordered to attack the ground.
		return FVector::DistSquared2D(Bow, TargetLocation) <= FMath::Square(PDUnitNumbers::Ram::DrillReachCm);
	}
	const AActor* const Vehicle = GetOwner();
	const URTSComponent* const RTS = IsValid(Vehicle) ? Vehicle->FindComponentByClass<URTSComponent>() : nullptr;
	if (not IsValid(RTS))
	{
		return false;
	}
	FVector Surface = TargetLocation;
	const float Gap = PDReach::FindNearestSurface(
		*Target, Bow, FRTSPlayerCollision::GetWeaponTraceChannel(RTS->GetOwningPlayer()), Surface);
	return Gap <= PDUnitNumbers::Ram::DrillReachCm;
}
