// Copyright (C) Bas Blokzijl - All rights reserved.

#include "FoldingWingsComponent.h"

#include "Components/SceneComponent.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/TrackedTankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

UFoldingWingsComponent::UFoldingWingsComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	// Only ticks while the wings move.
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

void UFoldingWingsComponent::BeginPlay()
{
	Super::BeginPlay();
	ATrackedTankMaster* const Tank = Cast<ATrackedTankMaster>(GetOwner());
	if (not IsValid(Tank))
	{
		RTSFunctionLibrary::ReportError("UFoldingWingsComponent needs a tracked tank as owner: " + GetName());
		return;
	}
	M_LeftWing = Tank->FindComponentByTag<USceneComponent>(M_LeftWingTag);
	M_RightWing = Tank->FindComponentByTag<USceneComponent>(M_RightWingTag);
	if (not GetAreWingsValid())
	{
		return;
	}
	Tank->OnDigInPhaseChanged.AddUObject(this, &UFoldingWingsComponent::OnDigInPhaseChanged);
	// A copy that joins late may already be dug in.
	OnDigInPhaseChanged(Tank->NetCopy_ReadDigIn());
}

bool UFoldingWingsComponent::GetAreWingsValid() const
{
	if (IsValid(M_LeftWing) && IsValid(M_RightWing))
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised(
		GetOwner(), TEXT("M_LeftWing / M_RightWing"), TEXT("UFoldingWingsComponent::GetAreWingsValid"), GetOwner());
	return false;
}

void UFoldingWingsComponent::OnDigInPhaseChanged(const uint8 NewPhase)
{
	constexpr uint8 MovablePhase = 0;
	M_TargetAlpha = NewPhase == MovablePhase ? 0.f : 1.f;
	SetComponentTickEnabled(not FMath::IsNearlyEqual(M_DeployAlpha, M_TargetAlpha));
}

void UFoldingWingsComponent::TickComponent(const float DeltaTime, const ELevelTick TickType,
                                           FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const float SwingSeconds = M_TargetAlpha > M_DeployAlpha ? M_SwingOutSeconds : M_SwingInSeconds;
	M_DeployAlpha = FMath::FInterpConstantTo(M_DeployAlpha, M_TargetAlpha, DeltaTime, 1.f / SwingSeconds);
	ApplyWingYaw();
	if (FMath::IsNearlyEqual(M_DeployAlpha, M_TargetAlpha))
	{
		SetComponentTickEnabled(false);
	}
}

void UFoldingWingsComponent::ApplyWingYaw() const
{
	if (not GetAreWingsValid())
	{
		return;
	}
	const float Yaw = M_DeployedYaw * FMath::SmoothStep(0.f, 1.f, M_DeployAlpha);
	M_LeftWing->SetRelativeRotation(FRotator(0.f, Yaw, 0.f));
	M_RightWing->SetRelativeRotation(FRotator(0.f, -Yaw, 0.f));
}
