// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDCarrierAnimInstance.h"

#include "Components/SkeletalMeshComponent.h"
#include "PDCarrierAnimProxy.h"

namespace PDCarrierAnimInstancePrivate
{
	// The base class divides by it, and has nothing to play here.
	constexpr float UnusedAnimationSpeedDivider = 1.f;
}

void UPDCarrierAnimInstance::SetNumCarried(const int32 Num)
{
	GetProxyOnGameThread<FPDCarrierAnimProxy>().GetBody().SetNumCarried(Num);
}

void UPDCarrierAnimInstance::StartDeath(const FVector Push)
{
	GetProxyOnGameThread<FPDCarrierAnimProxy>().StartDeath(GetSkelMeshComponent(), Push);
}

bool UPDCarrierAnimInstance::GetIsDead() const
{
	return GetProxyOnGameThread<FPDCarrierAnimProxy>().GetBody().GetIsDead();
}

FAnimInstanceProxy* UPDCarrierAnimInstance::CreateAnimInstanceProxy()
{
	return new FPDCarrierAnimProxy(this);
}

void UPDCarrierAnimInstance::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();
	AnimationSpeedDivider = PDCarrierAnimInstancePrivate::UnusedAnimationSpeedDivider;
	GetProxyOnGameThread<FPDCarrierAnimProxy>().InitBody(GetSkelMeshComponent());
}
