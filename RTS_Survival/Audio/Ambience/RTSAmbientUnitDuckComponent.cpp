// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Audio/Ambience/RTSAmbientUnitDuckComponent.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"

#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "TimerManager.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"

URTSAmbientUnitDuckComponent::URTSAmbientUnitDuckComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void URTSAmbientUnitDuckComponent::BeginPlay()
{
	Super::BeginPlay();
	BeginPlay_GatherAudioComponents();
	BeginPlay_StartCheckTimer();
}

void URTSAmbientUnitDuckComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_CheckTimerHandle);
	}
	Super::EndPlay(EndPlayReason);
}

void URTSAmbientUnitDuckComponent::BeginPlay_GatherAudioComponents()
{
	const AActor* Owner = GetOwner();
	if (not IsValid(Owner))
	{
		return;
	}
	TArray<UAudioComponent*> AudioComponents;
	Owner->GetComponents<UAudioComponent>(AudioComponents);
	for (UAudioComponent* AudioComponent : AudioComponents)
	{
		M_AudioComponents.Add(AudioComponent);
	}
}

void URTSAmbientUnitDuckComponent::BeginPlay_StartCheckTimer()
{
	UWorld* World = GetWorld();
	if (not IsValid(World) || M_AudioComponents.IsEmpty())
	{
		return;
	}
	FTimerDelegate CheckDelegate;
	CheckDelegate.BindWeakLambda(this, [this]()
	{
		CheckNearbyUnitsNow();
	});
	// Start at a random point of the interval: several ducked actors do not all check on the same frame.
	const float FirstDelay = FMath::FRandRange(0.1f, CheckIntervalSeconds + 0.1f);
	World->GetTimerManager().SetTimer(M_CheckTimerHandle, CheckDelegate, CheckIntervalSeconds, true, FirstDelay);
}

void URTSAmbientUnitDuckComponent::CheckNearbyUnitsNow()
{
	const bool bUnitNear = GetIsAnyUnitNear();
	// While ducked the target is sent again on every check: a sound that was culled out of earshot and restarts
	// comes back at full volume otherwise.
	if (bUnitNear == bM_IsDucked && not bM_IsDucked)
	{
		return;
	}
	SetIsDucked(bUnitNear);
}

bool URTSAmbientUnitDuckComponent::GetIsAnyUnitNear() const
{
	UWorld* World = GetWorld();
	if (not IsValid(World))
	{
		return false;
	}
	for (TActorIterator<ATankMaster> It(World); It; ++It)
	{
		if (FRTSNetRole::GetIsLingeringDeadPawn(*It))
		{
			continue;
		}
		if (GetIsWithinDuckRadius(*It))
		{
			return true;
		}
	}
	for (TActorIterator<ASquadUnit> It(World); It; ++It)
	{
		if (GetIsWithinDuckRadius(*It))
		{
			return true;
		}
	}
	return false;
}

bool URTSAmbientUnitDuckComponent::GetIsWithinDuckRadius(const AActor* Unit) const
{
	const AActor* Owner = GetOwner();
	if (not IsValid(Unit) || not IsValid(Owner))
	{
		return false;
	}
	return FVector::DistSquared2D(Unit->GetActorLocation(), Owner->GetActorLocation()) <= FMath::Square(DuckRadius);
}

void URTSAmbientUnitDuckComponent::SetIsDucked(const bool bDucked)
{
	bM_IsDucked = bDucked;
	const float FadeSeconds = bDucked ? DuckFadeSeconds : RecoverFadeSeconds;
	// Above zero: a zero target makes the engine treat the adjust as a fade-out and stop the sound.
	constexpr float LowestDuckedVolume = 0.01f;
	const float TargetVolume = bDucked ? FMath::Max(DuckedVolume, LowestDuckedVolume) : 1.f;
	for (const TWeakObjectPtr<UAudioComponent>& AudioComponent : M_AudioComponents)
	{
		if (not AudioComponent.IsValid())
		{
			continue;
		}
		// A sound fading out for good (its host died, URTSHostBoundSpotSubsystem) is left alone: an adjust would cancel
		// the fade and keep it playing until its actor is destroyed.
		if (AudioComponent->GetPlayState() == EAudioComponentPlayState::FadingOut)
		{
			continue;
		}
		AudioComponent->AdjustVolume(FadeSeconds, TargetVolume);
	}
}
