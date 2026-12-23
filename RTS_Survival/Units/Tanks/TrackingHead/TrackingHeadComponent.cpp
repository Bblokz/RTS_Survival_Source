// Copyright (C) Bas Blokzijl - All rights reserved.

#include "TrackingHeadComponent.h"

#include "Components/SceneComponent.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/AttachedRockets/AttachedRockets.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace TrackingHeadConstants
{
	// Degrees; closer to the front than this the head is back.
	constexpr float BackAtFrontTolerance = 0.1f;
}

UTrackingHeadComponent::UTrackingHeadComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	// Only ticks from the first launch until the head is back at the front.
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

void UTrackingHeadComponent::BeginPlay()
{
	Super::BeginPlay();
	if (not IsValid(GetOwner()))
	{
		return;
	}
	M_Head = GetOwner()->FindComponentByTag<USceneComponent>(M_HeadTag);
	M_Rockets = GetOwner()->FindComponentByClass<UAttachedRockets>();
	if (not GetIsValidHead() || not GetIsValidRockets())
	{
		return;
	}
	M_Rockets->OnRocketLaunched.AddUObject(this, &UTrackingHeadComponent::OnMissileLaunched);
}

void UTrackingHeadComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (IsValid(M_Rockets))
	{
		M_Rockets->OnRocketLaunched.RemoveAll(this);
	}
	Super::EndPlay(EndPlayReason);
}

bool UTrackingHeadComponent::GetIsValidHead() const
{
	if (IsValid(M_Head))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(
		GetOwner(), TEXT("M_Head"), TEXT("UTrackingHeadComponent::GetIsValidHead"), GetOwner());
	return false;
}

bool UTrackingHeadComponent::GetIsValidRockets() const
{
	if (IsValid(M_Rockets))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(
		GetOwner(), TEXT("M_Rockets"), TEXT("UTrackingHeadComponent::GetIsValidRockets"), GetOwner());
	return false;
}

void UTrackingHeadComponent::OnMissileLaunched(AActor* HomingTarget)
{
	if (not IsValid(HomingTarget))
	{
		// Without a target the missile flies straight ahead and the head stays at the front.
		return;
	}
	M_Target = HomingTarget;
	M_LastTargetLocation = HomingTarget->GetActorLocation();
	M_KeepTrackingTimeLeft = M_KeepTrackingSeconds;
	SetComponentTickEnabled(true);
}

float UTrackingHeadComponent::UpdateWantedYaw()
{
	if (M_KeepTrackingTimeLeft <= 0.f)
	{
		return 0.f;
	}
	if (M_Target.IsValid())
	{
		M_LastTargetLocation = M_Target->GetActorLocation();
	}
	const FVector ToTarget = M_LastTargetLocation - M_Head->GetComponentLocation();
	return GetOwner()->GetActorTransform().InverseTransformVectorNoScale(ToTarget).Rotation().Yaw;
}

void UTrackingHeadComponent::TickComponent(const float DeltaTime, const ELevelTick TickType,
                                           FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (not GetIsValidHead())
	{
		SetComponentTickEnabled(false);
		return;
	}
	M_KeepTrackingTimeLeft -= DeltaTime;
	const float WantedYaw = UpdateWantedYaw();
	M_HeadYaw = FMath::FixedTurn(M_HeadYaw, WantedYaw, M_DegreesPerSecond * DeltaTime);
	M_Head->SetRelativeRotation(FRotator(0.f, M_HeadYaw, 0.f));
	const bool bIsBackAtFront = FMath::Abs(FMath::FindDeltaAngleDegrees(M_HeadYaw, 0.f))
		< TrackingHeadConstants::BackAtFrontTolerance;
	if (M_KeepTrackingTimeLeft <= 0.f && bIsBackAtFront)
	{
		SetComponentTickEnabled(false);
	}
}
