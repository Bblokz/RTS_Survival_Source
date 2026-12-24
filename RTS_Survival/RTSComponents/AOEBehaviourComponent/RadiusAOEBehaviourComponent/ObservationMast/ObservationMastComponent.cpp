// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ObservationMastComponent.h"

#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "RTS_Survival/FOWSystem/FowComponent/FowComp.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "TimerManager.h"

namespace ObservationMastConstants
{
	constexpr float CheckMovementInterval = 0.25f;
	constexpr float NoVisionBonus = 1.f;
}

void UObservationMastComponent::InitObservationMast(USkeletalMeshComponent* MastMesh)
{
	M_MastMesh = MastMesh;
	const AActor* const Owner = GetOwner();
	UWorld* const World = GetWorld();
	if (not IsValid(Owner) || not IsValid(World))
	{
		return;
	}
	M_FowComponent = Owner->FindComponentByClass<UFowComp>();
	(void)GetIsValidFowComponent();
	PlayMastAnimation(ObservationMastSettings.LoweredAnimation, true);
	OnMastStateChanged.Broadcast(M_MastState);
	World->GetTimerManager().SetTimer(M_CheckMovementTimerHandle, this, &UObservationMastComponent::CheckMovement,
	                                  ObservationMastConstants::CheckMovementInterval, true);
}

void UObservationMastComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopTimers();
	// The component can go while its vehicle lives on, with another loadout for example.
	if (M_FowComponent.IsValid())
	{
		M_FowComponent->SetTemporaryVisionMultiplier(ObservationMastConstants::NoVisionBonus);
	}
	Super::EndPlay(EndPlayReason);
}

bool UObservationMastComponent::IsValidTarget(AActor* ValidActor) const
{
	return GetIsObserving() && ValidActor != GetOwner() && Super::IsValidTarget(ValidActor);
}

void UObservationMastComponent::CheckMovement()
{
	AActor* const Owner = GetOwner();
	if (not IsValid(Owner))
	{
		return;
	}
	ATankMaster* const Vehicle = Cast<ATankMaster>(Owner);
	if (IsValid(Vehicle) && not Vehicle->IsUnitAlive())
	{
		StopOnDeath();
		return;
	}
	const float SecondsStill = M_StandStill.Update(
		*Owner, ObservationMastConstants::CheckMovementInterval, ObservationMastSettings.StandingStillSpeed);
	if (SecondsStill <= 0.f)
	{
		StartLowering();
		return;
	}
	if (SecondsStill >= ObservationMastSettings.SecondsStillBeforeRaising)
	{
		StartRaising();
	}
}

void UObservationMastComponent::SetMastState(const EObservationMastState NewState)
{
	M_MastState = NewState;
	OnMastStateChanged.Broadcast(NewState);
}

void UObservationMastComponent::StartRaising()
{
	if (M_MastState != EObservationMastState::Lowered)
	{
		return;
	}
	SetMastState(EObservationMastState::Raising);
	PlayMastAnimation(ObservationMastSettings.RaiseAnimation, false);
	StartMastTravelTimer(ObservationMastSettings.RaiseAnimation, &UObservationMastComponent::OnMastRaised);
}

void UObservationMastComponent::OnMastRaised()
{
	SetMastState(EObservationMastState::Observing);
	PlayMastAnimation(ObservationMastSettings.ScanAnimation, true);
	SetVisionMultiplier(ObservationMastSettings.ObservingVisionMultiplier);
}

void UObservationMastComponent::StartLowering()
{
	// A mast that is still going up finishes first; the next movement check then brings it down.
	if (M_MastState != EObservationMastState::Observing)
	{
		return;
	}
	SetMastState(EObservationMastState::Lowering);
	SetVisionMultiplier(ObservationMastConstants::NoVisionBonus);
	PlayMastAnimation(ObservationMastSettings.LowerAnimation, false);
	StartMastTravelTimer(ObservationMastSettings.LowerAnimation, &UObservationMastComponent::OnMastLowered);
}

void UObservationMastComponent::OnMastLowered()
{
	SetMastState(EObservationMastState::Lowered);
	PlayMastAnimation(ObservationMastSettings.LoweredAnimation, true);
}

void UObservationMastComponent::StopOnDeath()
{
	StopTimers();
	SetVisionMultiplier(ObservationMastConstants::NoVisionBonus);
	// The next sweep of the parent takes the behaviours back.
	M_MastState = EObservationMastState::Lowering;
}

void UObservationMastComponent::StopTimers()
{
	if (UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_CheckMovementTimerHandle);
		World->GetTimerManager().ClearTimer(M_MastTravelTimerHandle);
	}
}

void UObservationMastComponent::PlayMastAnimation(UAnimSequence* Animation, const bool bLoop) const
{
	if (M_MastMesh.IsValid() && IsValid(Animation))
	{
		M_MastMesh->PlayAnimation(Animation, bLoop);
	}
}

void UObservationMastComponent::StartMastTravelTimer(const UAnimSequence* TravelAnimation,
                                                     void (UObservationMastComponent::*OnArrived)())
{
	UWorld* const World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	const float TravelSeconds = IsValid(TravelAnimation)
		                            ? TravelAnimation->GetPlayLength()
		                            : ObservationMastSettings.TravelSecondsWithoutAnimation;
	World->GetTimerManager().SetTimer(M_MastTravelTimerHandle, this, OnArrived, TravelSeconds, false);
}

void UObservationMastComponent::SetVisionMultiplier(const float Multiplier) const
{
	if (GetIsValidFowComponent())
	{
		M_FowComponent->SetTemporaryVisionMultiplier(Multiplier);
	}
}

bool UObservationMastComponent::GetIsValidFowComponent() const
{
	if (M_FowComponent.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(
		this, "M_FowComponent", "GetIsValidFowComponent", GetOwner());
	return false;
}
