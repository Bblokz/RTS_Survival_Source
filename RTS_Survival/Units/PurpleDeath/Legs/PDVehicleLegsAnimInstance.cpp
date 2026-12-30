// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDVehicleLegsAnimInstance.h"

#include "Components/SkeletalMeshComponent.h"
#include "PDLegsAnimProxy.h"

namespace PDVehicleLegsPrivate
{
	// The base class divides by it. There is no clip to play here, so only "not zero" matters.
	constexpr float UnusedAnimationSpeedDivider = 100.f;
}

void UPDVehicleLegsAnimInstance::PlayLunge(const FVector WorldTarget, const float Seconds)
{
	GetProxyOnGameThread<FPDLegsAnimProxy>().GetSolver().PlayLunge(WorldTarget, Seconds);
}

void UPDVehicleLegsAnimInstance::SetBraced(const bool bBraced)
{
	GetProxyOnGameThread<FPDLegsAnimProxy>().GetSolver().SetBraced(bBraced);
}

bool UPDVehicleLegsAnimInstance::GetIsBraceSettled() const
{
	return GetProxyOnGameThread<FPDLegsAnimProxy>().GetSolver().GetIsBraceSettled();
}

void UPDVehicleLegsAnimInstance::PlayRecoil(const float Strength, const FVector WorldDirection)
{
	GetProxyOnGameThread<FPDLegsAnimProxy>().GetSolver().PlayRecoil(Strength, WorldDirection);
}

void UPDVehicleLegsAnimInstance::StartDeath(const FVector WorldPush)
{
	GetProxyOnGameThread<FPDLegsAnimProxy>().StartDeath(GetSkelMeshComponent(), false, WorldPush);
}

float UPDVehicleLegsAnimInstance::GetLungeHitFraction()
{
	return FPDLegsSolver::LungeHitFraction;
}

bool UPDVehicleLegsAnimInstance::StartGrab(AActor* Target)
{
	return GetProxyOnGameThread<FPDLegsAnimProxy>().StartGrab(GetSkelMeshComponent(), Target);
}

void UPDVehicleLegsAnimInstance::StopGrab(const bool bDead)
{
	GetProxyOnGameThread<FPDLegsAnimProxy>().StopGrab(GetSkelMeshComponent(), bDead, false);
}

float UPDVehicleLegsAnimInstance::GetGrabFraction() const
{
	return GetProxyOnGameThread<FPDLegsAnimProxy>().GetSolver().GetGrab().GetFraction();
}

float UPDVehicleLegsAnimInstance::GetGrabStingDepth() const
{
	return GetProxyOnGameThread<FPDLegsAnimProxy>().GetSolver().GetGrab().GetStingDepth();
}

bool UPDVehicleLegsAnimInstance::GetIsOnGrabTarget() const
{
	return GetProxyOnGameThread<FPDLegsAnimProxy>().GetSolver().GetGrab().GetIsOnVehicle();
}

bool UPDVehicleLegsAnimInstance::GetIsGrabbing() const
{
	return GetProxyOnGameThread<FPDLegsAnimProxy>().GetSolver().GetIsGrabbing();
}

FTransform UPDVehicleLegsAnimInstance::GetGrabPlace() const
{
	return GetProxyOnGameThread<FPDLegsAnimProxy>().GetSolver().GetGrabSeat();
}

void UPDVehicleLegsAnimInstance::SetCarriedWeight(const float Weight)
{
	GetProxyOnGameThread<FPDLegsAnimProxy>().GetSolver().SetCarriedWeight(Weight);
}

void UPDVehicleLegsAnimInstance::SetSwelling(const float Scale)
{
	GetProxyOnGameThread<FPDLegsAnimProxy>().SetSwelling(Scale);
}

void UPDVehicleLegsAnimInstance::PlayThrow(const FVector WorldDirection, const float Seconds)
{
	GetProxyOnGameThread<FPDLegsAnimProxy>().GetSolver().PlayThrow(WorldDirection, Seconds);
}

float UPDVehicleLegsAnimInstance::GetThrowReleaseFraction()
{
	return FPDLegsThrow::ReleaseShare;
}

FAnimInstanceProxy* UPDVehicleLegsAnimInstance::CreateAnimInstanceProxy()
{
	return new FPDLegsAnimProxy(this);
}

void UPDVehicleLegsAnimInstance::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();
	AnimationSpeedDivider = PDVehicleLegsPrivate::UnusedAnimationSpeedDivider;
	GetProxyOnGameThread<FPDLegsAnimProxy>().InitLegs(GetSkelMeshComponent());
}
