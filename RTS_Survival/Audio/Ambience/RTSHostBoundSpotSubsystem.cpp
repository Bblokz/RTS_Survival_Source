// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSHostBoundSpotSubsystem.h"
#include "RTS_Survival/Game/Net/Start/RTSStartGate.h"
#include "RTS_Survival/Game/Net/Events/RTSNetCues.h"

#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Particles/ParticleSystemComponent.h"
#include "RTS_Survival/Environment/DestructableEnvActor/DestructableEnvActor.h"
#include "RTS_Survival/RTSComponents/HealthInterface/HealthBarOwner.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"

namespace RTSHostBoundSpot
{
	const FString HostTagPrefix = TEXT("SpotHost_");
	const FString SpotTagPrefix = TEXT("SpotOf_");

	// Seconds the spot's audio takes to fade out after the host died.
	constexpr float AudioFadeOutSeconds = 2.5f;

	// Seconds after the host died that the spot actors are destroyed: the fade is done and live particles have ended.
	constexpr float DestroySpotAfterSeconds = 8.f;

	/** The key of a tag with this prefix, or NAME_None. */
	FName GetKeyFromTag(const FName Tag, const FString& Prefix)
	{
		const FString TagString = Tag.ToString();
		if (not TagString.StartsWith(Prefix) || TagString.Len() <= Prefix.Len())
		{
			return NAME_None;
		}
		return FName(*TagString.RightChop(Prefix.Len()));
	}
}

bool URTSHostBoundSpotSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* OuterWorld = Cast<UWorld>(Outer);
	return IsValid(OuterWorld) && OuterWorld->IsGameWorld();
}

void URTSHostBoundSpotSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	if (FRTSStartGate::Matches && FRTSStartGate::Defer(*this))
	{
		return;
	}
	Super::OnWorldBeginPlay(InWorld);
	BindSpotsInWorld(InWorld);
}

void URTSHostBoundSpotSubsystem::Deinitialize()
{
	for (const FRTSHostBoundSpot& Spot : M_Spots)
	{
		if (Spot.M_Host.IsValid())
		{
			Spot.M_Host->OnDestroyed.RemoveDynamic(this, &URTSHostBoundSpotSubsystem::OnHostDestroyed);
		}
	}
	M_Spots.Empty();
	Super::Deinitialize();
}

bool URTSHostBoundSpotSubsystem::GetHasSpotEnded(const FName Key) const
{
	for (const FRTSHostBoundSpot& Spot : M_Spots)
	{
		if (Spot.M_Key == Key)
		{
			return Spot.bM_HasEnded;
		}
	}
	return false;
}

void URTSHostBoundSpotSubsystem::BindSpotsInWorld(UWorld& InWorld)
{
	TMap<FName, AActor*> HostsByKey;
	TMap<FName, TArray<TWeakObjectPtr<AActor>>> SpotActorsByKey;
	for (TActorIterator<AActor> It(&InWorld); It; ++It)
	{
		AActor* Actor = *It;
		for (const FName Tag : Actor->Tags)
		{
			const FName HostKey = RTSHostBoundSpot::GetKeyFromTag(Tag, RTSHostBoundSpot::HostTagPrefix);
			if (HostKey != NAME_None)
			{
				HostsByKey.Add(HostKey, Actor);
				continue;
			}
			const FName SpotKey = RTSHostBoundSpot::GetKeyFromTag(Tag, RTSHostBoundSpot::SpotTagPrefix);
			if (SpotKey != NAME_None)
			{
				SpotActorsByKey.FindOrAdd(SpotKey).Add(Actor);
			}
		}
	}

	for (TPair<FName, TArray<TWeakObjectPtr<AActor>>>& Pair : SpotActorsByKey)
	{
		AActor* const* Host = HostsByKey.Find(Pair.Key);
		if (Host == nullptr)
		{
			RTSFunctionLibrary::ReportError(TEXT("URTSHostBoundSpotSubsystem: actors are tagged SpotOf_") +
				Pair.Key.ToString() + TEXT(" but no actor is tagged SpotHost_") + Pair.Key.ToString() +
				TEXT("; that spot never ends."));
			continue;
		}
		FRTSHostBoundSpot Spot;
		Spot.M_Key = Pair.Key;
		Spot.M_Host = *Host;
		Spot.M_SpotActors = MoveTemp(Pair.Value);
		const int32 SpotIndex = M_Spots.Add(MoveTemp(Spot));
		BindHostDeath(SpotIndex);
	}
}

void URTSHostBoundSpotSubsystem::BindHostDeath(const int32 SpotIndex)
{
	AActor* Host = M_Spots[SpotIndex].M_Host.Get();
	if (not IsValid(Host))
	{
		return;
	}
	Host->OnDestroyed.AddUniqueDynamic(this, &URTSHostBoundSpotSubsystem::OnHostDestroyed);

	BindHostDeath_UnitDies(Host, SpotIndex);

	ADestructableEnvActor* DestructibleHost = Cast<ADestructableEnvActor>(Host);
	if (not IsValid(DestructibleHost))
	{
		return;
	}
	// The presentation delegate also fires on a client, where the rules of the death do not run.
	// Weak: the lambda is skipped once this subsystem is gone.
	DestructibleHost->GetWallPresentationDelegate().AddWeakLambda(this, [this, SpotIndex]()
	{
		FRTSNetCues::ProofSome(M_Spots[SpotIndex].M_Host.Get(), TEXT("ambience_ended"));
		EndSpot(SpotIndex);
	});
}

void URTSHostBoundSpotSubsystem::BindHostDeath_UnitDies(AActor* Host, const int32 SpotIndex)
{
	// Buildings and units die through the shared health-owner event; a building expansion's ruin can stay in the
	// world after it, so its OnDestroyed may never come.
	IHealthBarOwner* const HealthOwner = Cast<IHealthBarOwner>(Host);
	if (HealthOwner == nullptr)
	{
		return;
	}
	FOnUnitDies* const OnUnitDies = HealthOwner->GetOnUnitDiesDelegate();
	if (OnUnitDies == nullptr)
	{
		return;
	}
	// Weak: the lambda is skipped once this subsystem is gone.
	OnUnitDies->AddWeakLambda(this, [this, SpotIndex]()
	{
		EndSpot(SpotIndex);
	});
}

void URTSHostBoundSpotSubsystem::OnHostDestroyed(AActor* DestroyedActor)
{
	for (int32 SpotIndex = 0; SpotIndex < M_Spots.Num(); ++SpotIndex)
	{
		if (M_Spots[SpotIndex].M_Host.Get() == DestroyedActor)
		{
			EndSpot(SpotIndex);
		}
	}
}

void URTSHostBoundSpotSubsystem::EndSpot(const int32 SpotIndex)
{
	if (not M_Spots.IsValidIndex(SpotIndex) || M_Spots[SpotIndex].bM_HasEnded)
	{
		return;
	}
	FRTSHostBoundSpot& Spot = M_Spots[SpotIndex];
	Spot.bM_HasEnded = true;

	for (const TWeakObjectPtr<AActor>& WeakSpotActor : Spot.M_SpotActors)
	{
		AActor* SpotActor = WeakSpotActor.Get();
		if (not IsValid(SpotActor))
		{
			continue;
		}
		TArray<UAudioComponent*> AudioComponents;
		SpotActor->GetComponents(AudioComponents);
		for (UAudioComponent* Audio : AudioComponents)
		{
			// Also stops a looping sound that is virtualised right now: it never restarts.
			Audio->FadeOut(RTSHostBoundSpot::AudioFadeOutSeconds, 0.f);
		}
		TArray<UFXSystemComponent*> EffectComponents;
		SpotActor->GetComponents(EffectComponents);
		for (UFXSystemComponent* Effect : EffectComponents)
		{
			// Stops spawning; particles already in the air finish their life.
			Effect->Deactivate();
		}
		SpotActor->SetLifeSpan(RTSHostBoundSpot::DestroySpotAfterSeconds);
	}
}
