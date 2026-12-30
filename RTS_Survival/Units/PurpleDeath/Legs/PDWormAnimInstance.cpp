// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDWormAnimInstance.h"

#include "Components/SkeletalMeshComponent.h"
#include "PDWormAnimProxy.h"

namespace PDWormAnimInstancePrivate
{
	// The base class divides by it. There is no clip to play here, so only "not zero" matters.
	constexpr float UnusedAnimationSpeedDivider = 100.f;
}

void UPDWormAnimInstance::SetShown(const bool bShown)
{
	GetProxyOnGameThread<FPDWormAnimProxy>().GetSolver().SetShown(bShown);
}

bool UPDWormAnimInstance::Surface(const FVector WorldLook)
{
	return GetProxyOnGameThread<FPDWormAnimProxy>().GetIsReady() && GetProxyOnGameThread<FPDWormAnimProxy>().GetSolver().Surface(WorldLook);
}

void UPDWormAnimInstance::LookAt(const FVector WorldLook)
{
	GetProxyOnGameThread<FPDWormAnimProxy>().GetSolver().LookAt(WorldLook);
}

bool UPDWormAnimInstance::Strike(const FVector WorldTarget, const float Seconds)
{
	return GetProxyOnGameThread<FPDWormAnimProxy>().GetSolver().Strike(WorldTarget, Seconds);
}

bool UPDWormAnimInstance::Drill(const FVector WorldTarget, const float Seconds)
{
	return GetProxyOnGameThread<FPDWormAnimProxy>().GetSolver().Drill(WorldTarget, Seconds);
}

float UPDWormAnimInstance::GetStrikeHitFraction()
{
	return FPDWormArm::HitShare;
}

void UPDWormAnimInstance::Dive()
{
	GetProxyOnGameThread<FPDWormAnimProxy>().GetSolver().Dive();
}

bool UPDWormAnimInstance::StartDrag(const FVector WorldBite)
{
	return GetProxyOnGameThread<FPDWormAnimProxy>().GetSolver().StartDrag(WorldBite);
}

void UPDWormAnimInstance::MoveDragged(const FVector WorldBite)
{
	GetProxyOnGameThread<FPDWormAnimProxy>().GetSolver().MoveDragged(WorldBite);
}

void UPDWormAnimInstance::StopDrag()
{
	GetProxyOnGameThread<FPDWormAnimProxy>().GetSolver().StopDrag();
}

bool UPDWormAnimInstance::StartCoil(AActor* Target)
{
	return GetProxyOnGameThread<FPDWormAnimProxy>().StartCoil(GetSkelMeshComponent(), Target);
}

void UPDWormAnimInstance::StopCoil()
{
	GetProxyOnGameThread<FPDWormAnimProxy>().GetSolver().StopCoil();
}

float UPDWormAnimInstance::GetCoilFraction() const
{
	return GetProxyOnGameThread<FPDWormAnimProxy>().GetSolver().GetCoilFraction();
}

bool UPDWormAnimInstance::GetIsCoiled() const
{
	return GetProxyOnGameThread<FPDWormAnimProxy>().GetSolver().GetPhase() == EPDWormPhase::Holds;
}

float UPDWormAnimInstance::GetStyletDepth() const
{
	return GetProxyOnGameThread<FPDWormAnimProxy>().GetSolver().GetStylet();
}

bool UPDWormAnimInstance::GetIsRaised() const
{
	return GetProxyOnGameThread<FPDWormAnimProxy>().GetSolver().GetPhase() == EPDWormPhase::Raised;
}

bool UPDWormAnimInstance::GetIsCrawling() const
{
	return GetProxyOnGameThread<FPDWormAnimProxy>().GetSolver().GetPhase() == EPDWormPhase::Crawls;
}

FVector UPDWormAnimInstance::GetMouthPlace() const
{
	return GetProxyOnGameThread<FPDWormAnimProxy>().GetSolver().GetMouth();
}

FVector UPDWormAnimInstance::GetNeckPlace() const
{
	const FPDWormSolver& Solver = GetProxyOnGameThread<FPDWormAnimProxy>().GetSolver();
	const TArray<FVector>& Joints = Solver.GetPose().Joints;
	return Joints.IsEmpty() ? Solver.GetMouth() : Joints.Last();
}

TArray<FVector> UPDWormAnimInstance::GetHolePlaces() const
{
	TArray<FVector> Places;
	for (const FPDWormHole& Hole : GetHoles())
	{
		Places.Add(Hole.Place);
	}
	return Places;
}

const TArray<FPDWormHole>& UPDWormAnimInstance::GetHoles() const
{
	return GetProxyOnGameThread<FPDWormAnimProxy>().GetSolver().GetHoles();
}

void UPDWormAnimInstance::StartDeath(const bool bSinksAway)
{
	GetProxyOnGameThread<FPDWormAnimProxy>().StartDeath(bSinksAway);
}

FAnimInstanceProxy* UPDWormAnimInstance::CreateAnimInstanceProxy()
{
	return new FPDWormAnimProxy(this);
}

void UPDWormAnimInstance::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();
	AnimationSpeedDivider = PDWormAnimInstancePrivate::UnusedAnimationSpeedDivider;
	GetProxyOnGameThread<FPDWormAnimProxy>().InitWorm(GetSkelMeshComponent(), M_Way);
}
