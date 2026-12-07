// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.

#include "BxpAnimatedCraneComponent.h"

#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "TimerManager.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace BxpAnimatedCranePrivate
{
	// Dead: only the building mesh's visibility is followed (a collapse hides it, then the actor goes).
	constexpr float FrozenCheckInterval = 0.1f;
	// A cycle shorter than this is treated as broken data and not chained (it would spin the timer).
	constexpr float MinCycleSeconds = 0.5f;
}

UBxpAnimatedCraneComponent::UBxpAnimatedCraneComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UBxpAnimatedCraneComponent::InitCrane()
{
	const AActor* Owner = GetOwner();
	if (not IsValid(Owner))
	{
		return;
	}
	TInlineComponentArray<USkeletalMeshComponent*> SkeletalMeshes(Owner);
	for (USkeletalMeshComponent* SkeletalMesh : SkeletalMeshes)
	{
		if (IsValid(SkeletalMesh) && SkeletalMesh->ComponentHasTag(BxpAnimatedCraneTags::Crane))
		{
			M_CraneMesh = SkeletalMesh;
			break;
		}
	}
	if (not GetIsValidCraneMesh())
	{
		return;
	}
	M_CraneMesh->SetAnimationMode(EAnimationMode::AnimationSingleNode);
	M_CraneMesh->SetVisibility(false);
	bM_IsShown = false;
	ApplyRestPose();
}

void UBxpAnimatedCraneComponent::ShowAtRest()
{
	if (bM_IsFrozen || not GetIsValidCraneMesh())
	{
		return;
	}
	M_CraneMesh->SetVisibility(true);
	bM_IsShown = true;
	if (bM_WantsWork && not bM_IsPlayingCycle)
	{
		StartNextCycle();
		return;
	}
	if (not bM_IsPlayingCycle)
	{
		ApplyRestPose();
	}
}

void UBxpAnimatedCraneComponent::HideAtRest()
{
	if (bM_IsFrozen || not GetIsValidCraneMesh())
	{
		return;
	}
	ClearCycleTimer();
	bM_IsPlayingCycle = false;
	bM_IsShown = false;
	M_CraneMesh->SetVisibility(false);
	ApplyRestPose();
}

void UBxpAnimatedCraneComponent::Freeze()
{
	if (bM_IsFrozen)
	{
		return;
	}
	bM_IsFrozen = true;
	bM_WantsWork = false;
	ClearCycleTimer();
	if (not M_CraneMesh.IsValid())
	{
		return;
	}
	M_CraneMesh->Stop();
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	TWeakObjectPtr<UBxpAnimatedCraneComponent> WeakThis(this);
	World->GetTimerManager().SetTimer(M_FrozenTimer, FTimerDelegate::CreateLambda([WeakThis]()
	{
		if (WeakThis.IsValid())
		{
			WeakThis->MirrorParentVisibility();
		}
	}), BxpAnimatedCranePrivate::FrozenCheckInterval, true);
}

void UBxpAnimatedCraneComponent::SetWorking(const bool bWorking)
{
	if (bM_IsFrozen || bM_WantsWork == bWorking)
	{
		return;
	}
	bM_WantsWork = bWorking;
	// Stopping work lets the running cycle end at the rest pose (OnCycleFinished); a hidden crane starts once shown.
	if (bWorking && bM_IsShown && not bM_IsPlayingCycle)
	{
		StartNextCycle();
	}
}

void UBxpAnimatedCraneComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ClearCycleTimer();
	if (const UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_FrozenTimer);
	}
	Super::EndPlay(EndPlayReason);
}

void UBxpAnimatedCraneComponent::StartNextCycle()
{
	UWorld* World = GetWorld();
	if (M_WorkCycles.IsEmpty() || not IsValid(World) || not GetIsValidCraneMesh())
	{
		bM_IsPlayingCycle = false;
		return;
	}
	M_NextCycleIndex = M_NextCycleIndex % M_WorkCycles.Num();
	UAnimSequence* Cycle = GetValidCycle(M_NextCycleIndex);
	++M_NextCycleIndex;
	if (not IsValid(Cycle) || Cycle->GetPlayLength() < BxpAnimatedCranePrivate::MinCycleSeconds)
	{
		bM_IsPlayingCycle = false;
		return;
	}
	constexpr bool bLooping = false;
	M_CraneMesh->PlayAnimation(Cycle, bLooping);
	bM_IsPlayingCycle = true;
	++M_StartedCycleCount;
	World->GetTimerManager().SetTimer(M_CycleTimer, this, &UBxpAnimatedCraneComponent::OnCycleFinished,
	                                  Cycle->GetPlayLength(), false);
}

void UBxpAnimatedCraneComponent::OnCycleFinished()
{
	bM_IsPlayingCycle = false;
	if (bM_WantsWork && bM_IsShown && not bM_IsFrozen)
	{
		StartNextCycle();
		return;
	}
	ApplyRestPose();
}

void UBxpAnimatedCraneComponent::ApplyRestPose() const
{
	UAnimSequence* RestCycle = GetValidCycle(0);
	if (not IsValid(RestCycle) || not M_CraneMesh.IsValid())
	{
		return;
	}
	// Every cycle starts at the rest pose: hold the first frame of the first one.
	constexpr bool bLooping = false;
	M_CraneMesh->PlayAnimation(RestCycle, bLooping);
	constexpr float RestPosition = 0.f;
	constexpr bool bFireNotifies = false;
	M_CraneMesh->SetPosition(RestPosition, bFireNotifies);
	M_CraneMesh->Stop();
}

void UBxpAnimatedCraneComponent::ClearCycleTimer()
{
	if (const UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_CycleTimer);
	}
}

void UBxpAnimatedCraneComponent::MirrorParentVisibility() const
{
	if (not M_CraneMesh.IsValid())
	{
		return;
	}
	const USceneComponent* Parent = M_CraneMesh->GetAttachParent();
	const bool bParentVisible = not IsValid(Parent) || Parent->IsVisible();
	M_CraneMesh->SetVisibility(bM_IsShown && bParentVisible);
}

UAnimSequence* UBxpAnimatedCraneComponent::GetValidCycle(const int32 Index) const
{
	if (not M_WorkCycles.IsValidIndex(Index))
	{
		return nullptr;
	}
	return M_WorkCycles[Index];
}

bool UBxpAnimatedCraneComponent::GetIsValidCraneMesh() const
{
	if (M_CraneMesh.IsValid())
	{
		return true;
	}
	RTSFunctionLibrary::ReportErrorVariableNotInitialised_Object(this, "M_CraneMesh", "GetIsValidCraneMesh", this);
	return false;
}
