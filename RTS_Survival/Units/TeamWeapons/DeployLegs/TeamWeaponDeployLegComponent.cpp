// Copyright (C) 2025 Bas Blokzijl - All rights reserved.

#include "TeamWeaponDeployLegComponent.h"

UTeamWeaponDeployLegComponent::UTeamWeaponDeployLegComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	// Visual only: the gun's own mesh blocks and is swept by the mover; a leg must never snag a soldier or the path.
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetCanEverAffectNavigation(false);
	SetGenerateOverlapEvents(false);
}

void UTeamWeaponDeployLegComponent::FoldTo(const bool bDeployed, const float DeployOrPackSeconds)
{
	M_TargetFoldAlpha = bDeployed ? 1.f : 0.f;
	const float FoldSeconds = DeployOrPackSeconds * FoldTimeFraction;
	if (FoldSeconds <= KINDA_SMALL_NUMBER)
	{
		M_FoldAlpha = M_TargetFoldAlpha;
		ApplyFoldAlpha();
		SetComponentTickEnabled(false);
		return;
	}
	M_FoldAlphaPerSecond = 1.f / FoldSeconds;
	SetComponentTickEnabled(true);
}

void UTeamWeaponDeployLegComponent::TickComponent(float DeltaTime, ELevelTick TickType,
                                                  FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const float MaxStep = M_FoldAlphaPerSecond * DeltaTime;
	M_FoldAlpha += FMath::Clamp(M_TargetFoldAlpha - M_FoldAlpha, -MaxStep, MaxStep);
	ApplyFoldAlpha();
	if (FMath::IsNearlyEqual(M_FoldAlpha, M_TargetFoldAlpha))
	{
		SetComponentTickEnabled(false);
	}
}

void UTeamWeaponDeployLegComponent::ApplyFoldAlpha()
{
	const float EasedAlpha = FMath::SmoothStep(0.f, 1.f, M_FoldAlpha);
	const FQuat FoldRotation = FQuat::Slerp(PackedRelativeRotation.Quaternion(), DeployedRelativeRotation.Quaternion(),
	                                        EasedAlpha);
	SetRelativeRotation(FoldRotation);
}
