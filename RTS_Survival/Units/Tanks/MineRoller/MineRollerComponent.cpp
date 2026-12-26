// Copyright (C) Bas Blokzijl - All rights reserved.

#include "MineRollerComponent.h"

#include "Components/SceneComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/FieldConstructionAbilityComponent/FieldConstructionActor/FieldConstruction.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/FieldConstructionAbilityComponent/FieldConstructionActor/FieldMine.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"

namespace MineRollerStatics
{
	constexpr float GroundTraceInterval = 0.1f;
	constexpr double SweepHalfHeight = 100.0;
}

UMineRollerComponent::UMineRollerComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
	M_Rollers.AddDefaulted();
}

void UMineRollerComponent::BeginPlay()
{
	Super::BeginPlay();
	M_Tank = Cast<ATankMaster>(GetOwner());
	if (not GetIsValidTank())
	{
		SetComponentTickEnabled(false);
		return;
	}
	M_Travel.Start(*M_Tank);
	BeginPlay_FindParts();
	M_SweepBoxes = BuildSweepBoxes(M_Rollers, bM_ClearsBetweenRollers);
	BeginPlay_StartSweep();
}

void UMineRollerComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_SweepTimer);
	}
	Super::EndPlay(EndPlayReason);
}

void UMineRollerComponent::BeginPlay_FindParts()
{
	const FTransform VehicleSpace = RTSFrontParts::GetVehicleSpace(*M_Tank);
	FString Missing;
	M_States.Reset(M_Rollers.Num());
	for (const FMineRollerSet& Roller : M_Rollers)
	{
		FMineRollerState& State = M_States.AddDefaulted_GetRef();
		State.Arms = RTSFrontParts::FindPart(*M_Tank, Roller.Parts.ArmsTag, Missing);
		State.Drum = RTSFrontParts::FindPart(*M_Tank, Roller.Parts.DrumTag, Missing);
		State.RamBarrel = RTSFrontParts::FindPart(*M_Tank, Roller.Parts.RamBarrelTag, Missing);
		State.RamRod = RTSFrontParts::FindPart(*M_Tank, Roller.Parts.RamRodTag, Missing);
		State.PreviousAxleLocation = VehicleSpace.TransformPosition(Roller.Shape.AxleLocation);
		if (IsValid(State.Drum))
		{
			State.DrumRestRotation = State.Drum->GetRelativeRotation().Quaternion();
		}
		if (IsValid(State.Arms))
		{
			State.ArmsRestRotation = State.Arms->GetRelativeRotation().Quaternion();
			const FVector HingeToAxle = Roller.Shape.AxleLocation
				- VehicleSpace.InverseTransformPosition(State.Arms->GetComponentLocation());
			State.HingeToAxle = FVector2D(HingeToAxle.X, HingeToAxle.Z);
		}
	}
	BeginPlay_FindChain(Missing);
	if (not Missing.IsEmpty())
	{
		// The roller still clears; only the missing parts do not move.
		RTSFunctionLibrary::ReportError(
			"UMineRollerComponent: " + GetNameSafe(GetOwner()) + " has no components with these tags:" + Missing);
	}
}

void UMineRollerComponent::BeginPlay_FindChain(FString& InOutMissing)
{
	M_ChainMesh = RTSFrontParts::FindPart(*M_Tank, M_Chain.ChainTag, InOutMissing);
	M_ChainFarEnd = RTSFrontParts::FindPart(*M_Tank, M_Chain.FarEndTag, InOutMissing);
	// Most rollers have no chain, so no error report.
	if (not IsValid(M_ChainMesh) || not IsValid(M_ChainFarEnd))
	{
		return;
	}
	M_ChainRestScale = M_ChainMesh->GetRelativeScale3D();
	M_ChainRestLength = FMath::Max(
		FVector::Dist(M_ChainMesh->GetComponentLocation(), M_ChainFarEnd->GetComponentLocation()), 1.0);
}

TArray<FBox> UMineRollerComponent::BuildSweepBoxes(const TArray<FMineRollerSet>& Rollers, const bool bClearsBetween)
{
	TArray<FBox> Boxes;
	FBox WholeWidth(ForceInit);
	for (const FMineRollerSet& Roller : Rollers)
	{
		const FMineRollerShape& Shape = Roller.Shape;
		const FVector Side(0.0, Shape.HalfWidth, MineRollerStatics::SweepHalfHeight);
		const FVector Ahead(Shape.DrumRadius + Shape.SweepLead, 0.0, 0.0);
		const FBox RollerBox(Shape.AxleLocation - Side, Shape.AxleLocation + Side + Ahead);
		Boxes.Add(RollerBox);
		WholeWidth += RollerBox;
	}
	if (bClearsBetween && Boxes.Num() > 1)
	{
		Boxes.Reset();
		Boxes.Add(WholeWidth);
	}
	return Boxes;
}

void UMineRollerComponent::BeginPlay_StartSweep()
{
	UWorld* const World = GetWorld();
	if (not IsValid(World) || FRTSNetRole::GetIsConnectedClient(World))
	{
		return;
	}
	World->GetTimerManager().SetTimer(
		M_SweepTimer, this, &UMineRollerComponent::SweepUnderRollers, M_SweepIntervalSeconds, true);
}

void UMineRollerComponent::TickComponent(const float DeltaTime, const ELevelTick TickType,
                                         FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (DeltaTime <= UE_KINDA_SMALL_NUMBER || not GetIsValidTank() || not M_Tank->IsUnitAlive())
	{
		return;
	}
	M_Travel.Update(*M_Tank, DeltaTime);
	bM_IsRaised = bM_RaisesItself
		&& RTSFrontParts::GetIsForcedUp(bM_IsRaised, M_Travel.ForwardSpeed, M_Travel.YawPerSecond);

	M_SecondsToNextGroundTrace -= DeltaTime;
	const bool bTraceGround = M_SecondsToNextGroundTrace <= 0.f;
	if (bTraceGround)
	{
		M_SecondsToNextGroundTrace = MineRollerStatics::GroundTraceInterval;
	}
	const FTransform VehicleSpace = RTSFrontParts::GetVehicleSpace(*M_Tank);
	for (int32 RollerIndex = 0; RollerIndex < M_States.Num(); ++RollerIndex)
	{
		FMineRollerState& State = M_States[RollerIndex];
		TurnDrum(M_Rollers[RollerIndex].Shape, State, VehicleSpace);
		UpdateArms(M_Rollers[RollerIndex], State, bTraceGround, DeltaTime);
		RTSFrontParts::AimCylinder(*M_Tank, State.RamBarrel, State.RamRod);
	}
	AimChain();
}

void UMineRollerComponent::TurnDrum(const FMineRollerShape& Shape, FMineRollerState& State,
                                    const FTransform& VehicleSpace) const
{
	// Measured at the axle, so in a turn the outer roller turns faster and on the spot the two turn against each other.
	const FVector AxleLocation = VehicleSpace.TransformPosition(Shape.AxleLocation);
	const float Travel = static_cast<float>(
		FVector::DotProduct(AxleLocation - State.PreviousAxleLocation, VehicleSpace.GetUnitAxis(EAxis::X)));
	State.PreviousAxleLocation = AxleLocation;
	// A roller without a drum is a plough, so no error report.
	if (bM_IsRaised || not IsValid(State.Drum))
	{
		return;
	}
	constexpr float FullTurn = 360.f;
	State.DrumDegrees = FMath::Fmod(
		State.DrumDegrees + FMath::RadiansToDegrees(Travel / FMath::Max(Shape.DrumRadius, 1.f)), FullTurn);
	// Driving forward turns the top of the drum forward: negative pitch in Unreal.
	State.Drum->SetRelativeRotation(
		State.DrumRestRotation * FRotator(-State.DrumDegrees, 0.f, 0.f).Quaternion());
}

void UMineRollerComponent::UpdateArms(const FMineRollerSet& Roller, FMineRollerState& State, const bool bTraceGround,
                                      const float DeltaTime) const
{
	// Fixed arms are allowed, so no error report.
	if (not IsValid(State.Arms))
	{
		return;
	}
	if (bM_IsRaised)
	{
		State.WantedArmDegrees = Roller.Parts.MaxRaise;
	}
	else if (bTraceGround)
	{
		State.WantedArmDegrees = GetGroundArmDegrees(Roller, State);
	}
	State.ArmDegrees = FMath::FInterpConstantTo(
		State.ArmDegrees, State.WantedArmDegrees, DeltaTime, Roller.Parts.DegreesPerSecond);
	State.Arms->SetRelativeRotation(
		State.ArmsRestRotation * FRotator(State.ArmDegrees, 0.f, 0.f).Quaternion());
}

void UMineRollerComponent::AimChain() const
{
	// The chain is optional, so no error report.
	if (not IsValid(M_ChainMesh) || not IsValid(M_ChainFarEnd))
	{
		return;
	}
	const FVector ToFarEnd = M_ChainFarEnd->GetComponentLocation() - M_ChainMesh->GetComponentLocation();
	// Keeps the sag hanging down; the few percent of stretch along its length do not show.
	M_ChainMesh->SetWorldRotation(FRotationMatrix::MakeFromXZ(ToFarEnd, FVector::UpVector).ToQuat());
	M_ChainMesh->SetRelativeScale3D(
		M_ChainRestScale * FVector(ToFarEnd.Size() / M_ChainRestLength, 1.0, 1.0));
}

float UMineRollerComponent::GetGroundArmDegrees(const FMineRollerSet& Roller, const FMineRollerState& State) const
{
	double GroundHeight = 0.0;
	if (not RTSFrontParts::TryGetGroundHeight(*M_Tank, Roller.Shape.AxleLocation, GroundHeight))
	{
		return 0.f;
	}
	return FMath::Clamp(RTSFrontParts::GetArmDegrees(State.HingeToAxle, GroundHeight + Roller.Shape.DrumRadius),
	                    -Roller.Parts.MaxDroop, Roller.Parts.MaxRaise);
}

void UMineRollerComponent::SweepUnderRollers()
{
	if (bM_IsRaised || not bM_IsClearingAllowed || not GetIsValidTank() || not M_Tank->IsUnitAlive())
	{
		return;
	}
	const URTSComponent* const RTSComponent = M_Tank->GetRTSComponent();
	if (not IsValid(RTSComponent))
	{
		return;
	}
	// Read on every search: a captured vehicle clears for its new owner.
	const uint8 HostileMask = FRTSPlayers::GetHostileMask(RTSComponent->GetOwningPlayer());
	// A mine that goes off can end what else is in the list, so it is held weakly.
	TSet<TWeakObjectPtr<AFieldConstruction>> Pieces;
	FindFieldPieces(Pieces);
	for (const TWeakObjectPtr<AFieldConstruction>& Piece : Pieces)
	{
		if (not Piece.IsValid() || not M_Tank.IsValid() || not M_Tank->IsUnitAlive())
		{
			continue;
		}
		if (AFieldMine* const Mine = Cast<AFieldMine>(Piece.Get()))
		{
			ClearMine(*Mine, HostileMask);
			continue;
		}
		ClearObstacle(*Piece);
	}
}

void UMineRollerComponent::FindFieldPieces(TSet<TWeakObjectPtr<AFieldConstruction>>& OutPieces) const
{
	const UWorld* const World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	const FTransform VehicleSpace = RTSFrontParts::GetVehicleSpace(*M_Tank);
	for (const FBox& SweepBox : M_SweepBoxes)
	{
		TArray<FOverlapResult> Overlaps;
		World->OverlapMultiByObjectType(
			Overlaps, VehicleSpace.TransformPosition(SweepBox.GetCenter()), VehicleSpace.GetRotation(),
			FCollisionObjectQueryParams(FCollisionObjectQueryParams::AllObjects),
			FCollisionShape::MakeBox(SweepBox.GetExtent()));
		for (const FOverlapResult& Overlap : Overlaps)
		{
			if (AFieldConstruction* const Piece = Cast<AFieldConstruction>(Overlap.GetActor()))
			{
				OutPieces.Add(Piece);
			}
		}
	}
}

void UMineRollerComponent::ClearMine(AFieldMine& Mine, const uint8 HostileMask)
{
	if (not FRTSPlayers::IsPlayerInMask(FRTSPlayers::GetOwningPlayerOfActor(&Mine), HostileMask)
		|| not Mine.DetonateUnderRoller(*M_Tank))
	{
		return;
	}
	++M_ClearedMineCount;
	if (M_DamagePerMine > 0.f)
	{
		// The mine is gone by now, so nobody is named as the cause.
		const FDamageEvent Wear = FRTSWeaponHelpers::MakeBasicDamageEvent(ERTSDamageType::Kinetic);
		M_Tank->TakeDamage(M_DamagePerMine, Wear, nullptr, nullptr);
	}
}

void UMineRollerComponent::ClearObstacle(AFieldConstruction& Obstacle) const
{
	// A broken piece keeps overlapping while it collapses.
	if (Obstacle.GetCurrentHealth() <= 0.f)
	{
		return;
	}
	// Same rule as USpikedHullComponent::ClearObstacles: wire of any side, by class name.
	const FString ClassName = Obstacle.GetClass()->GetName();
	const bool bIsWire = ClassName.Contains(TEXT("Wire"));
	const bool bIsHedgehog = bM_BreaksHedgehogs && ClassName.Contains(TEXT("Hedgehog"));
	if (not bIsWire && not bIsHedgehog)
	{
		return;
	}
	constexpr float LethalDamage = 1000000.f;
	const FDamageEvent DamageEvent = FRTSWeaponHelpers::MakeBasicDamageEvent(ERTSDamageType::Kinetic);
	// Through the base class: the function is protected in the destructible's own class.
	static_cast<AActor&>(Obstacle).TakeDamage(
		LethalDamage, DamageEvent, M_Tank->GetInstigatorController(), M_Tank.Get());
}

bool UMineRollerComponent::GetIsValidTank() const
{
	if (M_Tank.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(this, "M_Tank", "GetIsValidTank", GetOwner());
	return false;
}
