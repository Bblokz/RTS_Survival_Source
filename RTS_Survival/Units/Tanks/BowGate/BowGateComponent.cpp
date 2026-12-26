// Copyright (C) Bas Blokzijl - All rights reserved.

#include "BowGateComponent.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "RTS_Survival/Behaviours/Behaviour.h"
#include "RTS_Survival/Behaviours/BehaviourComp.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/AssaultTank/AssaultTank.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace BowGateConstants
{
	constexpr float StateCheckIntervalSeconds = 0.2f;
}

UBowGateComponent::UBowGateComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	// Only ticks while the gate moves.
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

void UBowGateComponent::BeginPlay()
{
	Super::BeginPlay();
	UWorld* const World = GetWorld();
	if (not BeginPlay_FindParts() || not IsValid(World))
	{
		return;
	}
	M_Tank->SetBowGate(this);
	ApplyPose();
	UpdateGateCollision();
	// A check instead of a delegate: it works the same for the host's behaviours and the copies a client shows.
	World->GetTimerManager().SetTimer(M_StateTimer, this, &UBowGateComponent::CheckState,
	                                  BowGateConstants::StateCheckIntervalSeconds, true);
}

bool UBowGateComponent::BeginPlay_FindParts()
{
	M_Tank = Cast<AAssaultTank>(GetOwner());
	if (not GetIsValidTank())
	{
		return false;
	}
	M_BehaviourComponent = M_Tank->FindComponentByClass<UBehaviourComp>();
	M_Gate = M_Tank->FindComponentByTag<UStaticMeshComponent>(M_Settings.GateTag);
	M_RamBarrels = M_Tank->FindComponentByTag<UStaticMeshComponent>(M_Settings.RamBarrelsTag);
	M_RamRods = M_Tank->FindComponentByTag<UStaticMeshComponent>(M_Settings.RamRodsTag);
	return GetIsValidGate() && GetIsValidBehaviourComponent() && GetIsRaisingBehaviourSet();
}

void UBowGateComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_StateTimer);
	}
	// Only the gate was taken off a living vehicle; its waiting order must go on.
	const bool bIsVehicleStaying = M_Tank.IsValid() && not M_Tank->IsActorBeingDestroyed();
	if (EndPlayReason == EEndPlayReason::Destroyed && bIsVehicleStaying && M_Tank->IsUnitAlive())
	{
		M_Motion = FBowGateMotion();
		SetHoldingOrders(false);
	}
	Super::EndPlay(EndPlayReason);
}

bool UBowGateComponent::GetIsValidTank() const
{
	if (M_Tank.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this, "M_Tank (the owner must be an AAssaultTank)", "UBowGateComponent::GetIsValidTank", GetOwner());
	return false;
}

bool UBowGateComponent::GetIsValidBehaviourComponent() const
{
	if (M_BehaviourComponent.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this, "M_BehaviourComponent", "UBowGateComponent::GetIsValidBehaviourComponent", GetOwner());
	return false;
}

bool UBowGateComponent::GetIsValidGate() const
{
	if (M_Gate.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this, "M_Gate (static mesh component tagged " + M_Settings.GateTag.ToString() + ")",
		"UBowGateComponent::GetIsValidGate", GetOwner());
	return false;
}

bool UBowGateComponent::GetIsRaisingBehaviourSet() const
{
	if (M_Settings.RaisingBehaviour != nullptr)
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this, "M_Settings.RaisingBehaviour", "UBowGateComponent::GetIsRaisingBehaviourSet", GetOwner());
	return false;
}

void UBowGateComponent::CheckState()
{
	if (not M_Tank.IsValid() || not M_Tank->IsUnitAlive())
	{
		StopForGood();
		return;
	}
	// Always asked, so that the place it compares with is never an old one.
	const bool bIsDriving = UpdateIsDriving();
	SetWantsUp(not bIsDriving && not M_OrderHold.GetIsHolding() && GetIsRaisingBehaviourActive());
	// Repeated on purpose: registering the armour switches the gate's collision on, at a moment the Blueprint picks.
	UpdateGateCollision();
}

void UBowGateComponent::StopForGood()
{
	SetComponentTickEnabled(false);
	if (UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_StateTimer);
	}
}

bool UBowGateComponent::GetIsRaisingBehaviourActive() const
{
	if (not GetIsValidBehaviourComponent())
	{
		return false;
	}
	const UClass* const RaisingClass = M_Settings.RaisingBehaviour;
	const TArray<UBehaviour*> ShownBehaviours = M_BehaviourComponent->GetShownBehaviours();
	return ShownBehaviours.ContainsByPredicate([RaisingClass](const UBehaviour* const Shown)
	{
		return IsValid(Shown) && Shown->GetClass()->IsChildOf(RaisingClass);
	});
}

bool UBowGateComponent::UpdateIsDriving()
{
	// Turning on the spot keeps the gate up, so only the place counts. Works for a client's copy too.
	constexpr bool bTurningCounts = false;
	const float SecondsStill = M_StandStill.Update(*M_Tank, BowGateConstants::StateCheckIntervalSeconds,
	                                               M_Settings.DrivingSpeedCmPerSecond, bTurningCounts);
	const EAbilityID ActiveCommand = M_Tank->GetActiveCommandID();
	const bool bHasDriveOrder = ActiveCommand == EAbilityID::IdMove
		|| ActiveCommand == EAbilityID::IdPatrol
		|| ActiveCommand == EAbilityID::IdReverseMove;
	return bHasDriveOrder || SecondsStill <= 0.f;
}

void UBowGateComponent::SetWantsUp(const bool bWantsUp)
{
	M_Motion.SetWantsUp(bWantsUp);
	if (M_Motion.GetIsMoving())
	{
		SetComponentTickEnabled(true);
	}
}

bool UBowGateComponent::LowerBeforeHullDrives()
{
	if (M_Motion.GetIsDown())
	{
		return false;
	}
	// The hold stops the order that is starting now and keeps it; ending the hold starts it again.
	SetHoldingOrders(true);
	SetWantsUp(false);
	UpdateGateCollision();
	return M_OrderHold.GetIsHolding();
}

void UBowGateComponent::TickComponent(const float DeltaTime, const ELevelTick TickType,
                                      FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (not M_Tank.IsValid() || not M_Tank->IsUnitAlive())
	{
		StopForGood();
		return;
	}
	M_Motion.Advance(DeltaTime, M_Settings.RaiseSeconds, M_Settings.LowerSeconds);
	ApplyPose();
	if (M_Motion.GetIsMoving())
	{
		return;
	}
	SetComponentTickEnabled(false);
	UpdateGateCollision();
	if (M_Motion.GetIsDown())
	{
		SetHoldingOrders(false);
	}
}

void UBowGateComponent::ApplyPose() const
{
	if (not M_Gate.IsValid())
	{
		return;
	}
	const float Pitch = M_Settings.RaisedPitch * FMath::SmoothStep(0.f, 1.f, M_Motion.GetAlpha());
	const FRotator GateRotation(Pitch, 0.f, 0.f);
	M_Gate->SetRelativeRotation(GateRotation);
	if (not M_RamBarrels.IsValid() || not M_RamRods.IsValid())
	{
		return;
	}
	const FVector Eye = M_Gate->GetRelativeLocation() + GateRotation.RotateVector(M_Settings.RamEyeOnGate);
	const FRotator RamRotation = (Eye - M_RamBarrels->GetRelativeLocation()).Rotation();
	M_RamBarrels->SetRelativeRotation(RamRotation);
	M_RamRods->SetRelativeLocationAndRotation(Eye, RamRotation);
}

void UBowGateComponent::UpdateGateCollision() const
{
	if (not M_Gate.IsValid())
	{
		return;
	}
	const ECollisionEnabled::Type Wanted =
		M_Motion.GetIsArmorUp() ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision;
	if (M_Gate->GetCollisionEnabled() != Wanted)
	{
		M_Gate->SetCollisionEnabled(Wanted);
	}
}

void UBowGateComponent::SetHoldingOrders(const bool bHold)
{
	if (M_Tank.IsValid())
	{
		M_OrderHold.Set(*M_Tank, *this, bHold);
	}
}
