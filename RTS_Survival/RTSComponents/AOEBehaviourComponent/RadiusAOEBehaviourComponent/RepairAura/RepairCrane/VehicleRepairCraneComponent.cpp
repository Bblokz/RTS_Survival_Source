// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VehicleRepairCraneComponent.h"

#include "Components/StaticMeshComponent.h"
#include "RTS_Survival/Behaviours/BehaviourComp.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BxpCraneRig/BxpCraneRigComponent.h"
#include "RTS_Survival/Game/GameState/GameUnitManager/GameUnitManager.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"

namespace VehicleRepairCraneConstants
{
	constexpr float StandStillInterval = 0.25f;
	// cm/s; a parked truck rocks a little.
	constexpr float StandingSpeed = 25.f;
	// The rope mesh is modelled this long.
	constexpr float RopeMeshLengthCm = 100.f;
	const FName JacksTag(TEXT("CraneJacks"));
}

UVehicleRepairCraneComponent::UVehicleRepairCraneComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

void UVehicleRepairCraneComponent::BeginPlay()
{
	Super::BeginPlay();
	M_Truck = Cast<ATankMaster>(GetOwner());
	if (not GetIsValidTruck())
	{
		return;
	}
	bM_IsConnectedClient = FRTSNetRole::GetIsConnectedClient(*M_Truck);
	M_StandStill.Update(*M_Truck, VehicleRepairCraneConstants::StandStillInterval,
	                    VehicleRepairCraneConstants::StandingSpeed);
	if (BeginPlay_FindParts())
	{
		M_SlewAngle = FRotator::ClampAxis(M_ParkedYaw);
		ApplyPose();
	}
	// Also without a crane to show: standing still decides whether the truck repairs.
	SetComponentTickEnabled(true);
}

bool UVehicleRepairCraneComponent::BeginPlay_FindParts()
{
	M_SlewMesh = M_Truck->FindComponentByTag<UStaticMeshComponent>(BxpCraneRigTags::Slew);
	M_RopeMesh = M_Truck->FindComponentByTag<UStaticMeshComponent>(BxpCraneRigTags::Rope);
	M_LoadMesh = M_Truck->FindComponentByTag<UStaticMeshComponent>(BxpCraneRigTags::Grab);
	M_JackMesh = M_Truck->FindComponentByTag<UStaticMeshComponent>(VehicleRepairCraneConstants::JacksTag);
	if (not GetHasParts())
	{
		RTSFunctionLibrary::ReportError("Repair crane: needs static mesh components tagged CraneSlew, CraneRope and "
			"CraneGrab on " + GetNameSafe(GetOwner()) + ". It repairs, but no crane moves.");
		return false;
	}
	M_RopeTop = M_RopeMesh->GetRelativeLocation();
	M_RestRopeLengthCm = static_cast<float>(FVector::Dist(M_RopeTop, M_LoadMesh->GetRelativeLocation()));
	M_LoadRestRotation = M_LoadMesh->GetRelativeRotation().Quaternion();
	if (M_JackMesh.IsValid())
	{
		M_JackRestLocation = M_JackMesh->GetRelativeLocation();
	}
	return true;
}

bool UVehicleRepairCraneComponent::GetHasParts() const
{
	return M_SlewMesh.IsValid() && M_RopeMesh.IsValid() && M_LoadMesh.IsValid();
}

bool UVehicleRepairCraneComponent::GetIsValidTruck() const
{
	if (M_Truck.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this, "M_Truck (the owner must be a vehicle)", "UVehicleRepairCraneComponent::GetIsValidTruck", GetOwner());
	return false;
}

bool UVehicleRepairCraneComponent::IsValidTarget(AActor* ValidActor) const
{
	// Driving off leaves no valid target, so the parent takes the repair away again.
	return bM_IsStanding && M_Truck.IsValid() && M_Truck->IsUnitAlive() && ValidActor != GetOwner()
		&& Super::IsValidTarget(ValidActor);
}

void UVehicleRepairCraneComponent::OnTickComponentsInRange(const TArray<UBehaviourComp*>& BehaviourComponentsInRange)
{
	Super::OnTickComponentsInRange(BehaviourComponentsInRange);
	TArray<AActor*> Candidates;
	for (const UBehaviourComp* const InRange : BehaviourComponentsInRange)
	{
		if (IsValid(InRange) && IsValid(InRange->GetOwner()))
		{
			Candidates.Add(InRange->GetOwner());
		}
	}
	PickTarget(Candidates);
}

void UVehicleRepairCraneComponent::PickTarget(const TArray<AActor*>& Candidates)
{
	if (Candidates.IsEmpty() || not M_Truck.IsValid())
	{
		return;
	}
	M_SecondsSinceTargetSeen = 0.f;
	if (M_RepairTarget.IsValid() && Candidates.Contains(M_RepairTarget.Get()))
	{
		return;
	}
	const FVector TruckLocation = M_Truck->GetActorLocation();
	double ClosestDistanceSquared = TNumericLimits<double>::Max();
	for (AActor* const Candidate : Candidates)
	{
		const double DistanceSquared = FVector::DistSquared2D(Candidate->GetActorLocation(), TruckLocation);
		if (DistanceSquared < ClosestDistanceSquared)
		{
			ClosestDistanceSquared = DistanceSquared;
			M_RepairTarget = Candidate;
		}
	}
}

TArray<AActor*> UVehicleRepairCraneComponent::NetCopy_FindDamagedVehicles() const
{
	TArray<AActor*> Damaged;
	const UGameUnitManager* const UnitManager = FRTS_Statics::GetGameUnitManager(this);
	const URTSComponent* const RTSComponent = M_Truck->GetRTSComponent();
	if (not IsValid(UnitManager) || not IsValid(RTSComponent))
	{
		return Damaged;
	}
	const FVector TruckLocation = M_Truck->GetActorLocation();
	const double RadiusSquared = FMath::Square(static_cast<double>(GetAOERadius()));
	const uint8 FriendlyMask = FRTSPlayers::GetFriendlyMask(RTSComponent->GetOwningPlayer());
	for (int32 Player = RTSPlayers::HumanPlayer; Player <= RTSPlayers::MaxPlayers; ++Player)
	{
		if (not FRTSPlayers::IsPlayerInMask(Player, FriendlyMask))
		{
			continue;
		}
		for (ATankMaster* const Vehicle : UnitManager->GetTanksOfPlayerView(static_cast<uint8>(Player)))
		{
			const bool bIsNear = IsValid(Vehicle)
				&& FVector::DistSquared2D(Vehicle->GetActorLocation(), TruckLocation) <= RadiusSquared;
			if (bIsNear && IsValidTarget(Vehicle))
			{
				Damaged.Add(Vehicle);
			}
		}
	}
	return Damaged;
}

void UVehicleRepairCraneComponent::TickComponent(const float DeltaTime, const ELevelTick TickType,
                                                 FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (not M_Truck.IsValid() || not M_Truck->IsUnitAlive())
	{
		SetComponentTickEnabled(false);
		return;
	}
	UpdateStanding(DeltaTime);
	UpdateTarget(DeltaTime);
	if (not GetHasParts())
	{
		return;
	}
	MoveParts(DeltaTime);
	UpdateSwing(DeltaTime);
	ApplyPose();
	UpdateTickRate();
}

void UVehicleRepairCraneComponent::UpdateStanding(const float DeltaTime)
{
	using namespace VehicleRepairCraneConstants;
	M_SecondsSinceStandingCheck += DeltaTime;
	if (M_SecondsSinceStandingCheck < StandStillInterval)
	{
		return;
	}
	const float SecondsStill = M_StandStill.Update(*M_Truck, M_SecondsSinceStandingCheck, StandingSpeed);
	M_SecondsSinceStandingCheck = 0.f;
	bM_IsStanding = bM_IsStanding ? SecondsStill > 0.f : SecondsStill > 0.f && SecondsStill >= M_SecondsStillBeforeRepair;
	if (bM_IsConnectedClient && bM_IsStanding)
	{
		PickTarget(NetCopy_FindDamagedVehicles());
	}
}

void UVehicleRepairCraneComponent::UpdateTarget(const float DeltaTime)
{
	// Only vehicles that still need repairs are reported, so silence means that this one is done.
	constexpr float MissedSweeps = 2.5f;
	M_SecondsSinceTargetSeen += DeltaTime;
	if (not bM_IsStanding || M_SecondsSinceTargetSeen > GetAoeBehaviourSettings().IntervalSeconds * MissedSweeps)
	{
		M_RepairTarget = nullptr;
	}
}

float UVehicleRepairCraneComponent::GetWantedSlewAngle() const
{
	if (not bM_IsStanding)
	{
		return FRotator::ClampAxis(M_DrivingYaw);
	}
	const USceneComponent* const Hull = M_SlewMesh->GetAttachParent();
	if (not M_RepairTarget.IsValid() || not IsValid(Hull))
	{
		return FRotator::ClampAxis(M_ParkedYaw);
	}
	const FVector TargetOnHull =
		Hull->GetComponentTransform().InverseTransformPosition(M_RepairTarget->GetActorLocation());
	const FVector Direction = TargetOnHull - M_SlewMesh->GetRelativeLocation();
	return RepairCraneMotion::GetSlewAngleTowards(FVector2D(Direction), M_MinAngleFromNose);
}

void UVehicleRepairCraneComponent::MoveParts(const float DeltaTime)
{
	constexpr float InPlaceDegrees = 3.f;
	const float WantedAngle = GetWantedSlewAngle();
	M_SlewAngle = RepairCraneMotion::StepSlew(M_SlewAngle, WantedAngle, M_SlewDegreesPerSecond, DeltaTime);
	const bool bIsOverWork = M_RepairTarget.IsValid() && FMath::Abs(WantedAngle - M_SlewAngle) < InPlaceDegrees;
	M_DropCm = FMath::FInterpConstantTo(M_DropCm, bIsOverWork ? M_WorkDropCm : 0.f, DeltaTime, M_HoistCmPerSecond);
	M_JackCm = FMath::FInterpConstantTo(M_JackCm, bM_IsStanding ? 0.f : M_JackLiftCm, DeltaTime, M_JackCmPerSecond);
}

void UVehicleRepairCraneComponent::UpdateSwing(const float DeltaTime)
{
	const FVector WorldTip = M_SlewMesh->GetComponentTransform().TransformPosition(M_RopeTop);
	M_Swing.Advance(FVector2D(WorldTip), DeltaTime, GetRopeLength(), M_SwingDamping, M_MaxSwingDeg);
}

float UVehicleRepairCraneComponent::GetRopeLength() const
{
	return FMath::Max(M_RestRopeLengthCm + M_DropCm, 1.f);
}

void UVehicleRepairCraneComponent::ApplyPose() const
{
	M_SlewMesh->SetRelativeRotation(FRotator(0.f, M_SlewAngle, 0.f));
	const float RopeLength = GetRopeLength();
	const FVector2D& Offset = M_Swing.GetOffset();
	const double Down = FMath::Sqrt(FMath::Max(FMath::Square(static_cast<double>(RopeLength)) - Offset.SizeSquared(), 1.0));
	// World space, so the load hangs plumb on a slope as well.
	const FVector WorldHang = FVector(Offset.X, Offset.Y, -Down).GetSafeNormal();
	const FVector Hang = M_SlewMesh->GetComponentTransform().InverseTransformVectorNoScale(WorldHang);
	const FQuat HangRotation = FQuat::FindBetweenNormals(FVector::DownVector, Hang);
	M_RopeMesh->SetRelativeLocationAndRotation(M_RopeTop, HangRotation);
	M_RopeMesh->SetRelativeScale3D(FVector(1.f, 1.f, RopeLength / VehicleRepairCraneConstants::RopeMeshLengthCm));
	M_LoadMesh->SetRelativeLocationAndRotation(M_RopeTop + Hang * RopeLength, HangRotation * M_LoadRestRotation);
	if (M_JackMesh.IsValid())
	{
		M_JackMesh->SetRelativeLocation(M_JackRestLocation + FVector(0.f, 0.f, M_JackCm));
	}
}

void UVehicleRepairCraneComponent::UpdateTickRate()
{
	const bool bHasArrived = FMath::IsNearlyEqual(M_SlewAngle, GetWantedSlewAngle(), 0.01f);
	const bool bHangsStill = bM_IsStanding && not M_RepairTarget.IsValid() && bHasArrived && M_DropCm <= 0.f
		&& M_JackCm <= 0.f && M_Swing.GetIsAtRest();
	SetComponentTickInterval(bHangsStill ? VehicleRepairCraneConstants::StandStillInterval : 0.f);
}
