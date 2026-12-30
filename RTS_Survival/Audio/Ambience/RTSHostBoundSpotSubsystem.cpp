// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSHostBoundSpotSubsystem.h"
#include "RTS_Survival/Game/Net/Start/RTSStartGate.h"
#include "RTS_Survival/Game/Net/Events/RTSNetCues.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"

#include "Components/AudioComponent.h"
#include "Components/LightComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Particles/ParticleSystemComponent.h"
#include "RTS_Survival/Environment/DestructableEnvActor/DestructableEnvActor.h"
#include "RTS_Survival/Environment/DestructableEnvActor/RuinSections/RuinFallSubsystem.h"
#include "RTS_Survival/RTSComponents/HealthInterface/HealthBarOwner.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "TimerManager.h"

namespace RTSHostBoundSpot
{
	const FString HostTagPrefix = TEXT("SpotHost_");
	const FString SpotTagPrefix = TEXT("SpotOf_");

	// Seconds the spot's audio takes to fade out after the host died.
	constexpr float AudioFadeOutSeconds = 2.5f;

	// Seconds after the host died that the spot actors are destroyed: the fade is done and live particles have ended.
	constexpr float DestroySpotAfterSeconds = 8.f;

	// Only these spots end in parts. Other things on a ruin (banners, curtains) are let down by the ruin itself.
	const FString HouseFireKeyPrefix = TEXT("PARATMO_");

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
	const UWorld* World = GetWorld();
	if (URuinFallSubsystem* RuinFall = World ? World->GetSubsystem<URuinFallSubsystem>() : nullptr)
	{
		RuinFall->OnSectionLoosened.RemoveAll(this);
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

void URTSHostBoundSpotSubsystem::EndSpotsOf(const AActor& Host)
{
	for (int32 SpotIndex = 0; SpotIndex < M_Spots.Num(); ++SpotIndex)
	{
		if (M_Spots[SpotIndex].M_Host.Get() == &Host)
		{
			EndSpot(SpotIndex, true);
		}
	}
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

		// A guest can be told that the house is dead before the spots are bound.
		ADestructableEnvActor* const House = Cast<ADestructableEnvActor>(M_Spots[SpotIndex].M_Host.Get());
		if (IsValid(House) && FRTSNetRole::GetIsConnectedClient(*House) && not House->IsUnitAlive())
		{
			EndSpot(SpotIndex, true);
		}
	}

	URuinFallSubsystem* RuinFall = InWorld.GetSubsystem<URuinFallSubsystem>();
	if (not IsValid(RuinFall))
	{
		return;
	}
	RuinFall->OnSectionLoosened.AddUObject(this, &URTSHostBoundSpotSubsystem::OnRuinSectionLoosened);
	for (int32 SpotIndex = 0; SpotIndex < M_Spots.Num(); ++SpotIndex)
	{
		BindSpotToSections(SpotIndex);
	}
}

void URTSHostBoundSpotSubsystem::BindSpotToSections(const int32 SpotIndex)
{
	FRTSHostBoundSpot& Spot = M_Spots[SpotIndex];
	const AActor* Host = Spot.M_Host.Get();
	const UWorld* World = GetWorld();
	const URuinFallSubsystem* RuinFall = World ? World->GetSubsystem<URuinFallSubsystem>() : nullptr;
	if (not IsValid(Host) || not IsValid(RuinFall) || not URuinFallSubsystem::GetIsSectionRuin(*Host)
		|| not Spot.M_Key.ToString().StartsWith(RTSHostBoundSpot::HouseFireKeyPrefix))
	{
		return;
	}
	for (const TWeakObjectPtr<AActor>& SpotActor : Spot.M_SpotActors)
	{
		Spot.M_ActorSections.Add(SpotActor.IsValid()
			? RuinFall->GetSectionAt(*Host, SpotActor->GetActorLocation())
			: INDEX_NONE);
	}
	// A guest who joined again can get the old falls before this runs. A copy: ending a section changes the spot.
	const TArray<int32> Sections = Spot.M_ActorSections;
	for (const int32 Section : Sections)
	{
		if (Section != INDEX_NONE && not RuinFall->GetIsSectionStanding(*Host, Section))
		{
			EndSpotOnSection(SpotIndex, Section, true);
		}
	}
}

void URTSHostBoundSpotSubsystem::OnRuinSectionLoosened(const FRuinSectionEvent& Event)
{
	const AActor* Ruin = Event.Ruin.Get();
	if (Ruin == nullptr)
	{
		return;
	}
	for (int32 SpotIndex = 0; SpotIndex < M_Spots.Num(); ++SpotIndex)
	{
		if (M_Spots[SpotIndex].M_Host.Get() != Ruin || M_Spots[SpotIndex].M_ActorSections.IsEmpty())
		{
			continue;
		}
		if (Event.bWasLast)
		{
			EndSpot(SpotIndex, Event.bSilentCopy);
			continue;
		}
		EndSpotOnSection(SpotIndex, Event.Section, Event.bSilentCopy);
	}
}

void URTSHostBoundSpotSubsystem::EndSpotOnSection(const int32 SpotIndex, const int32 Section, const bool bIsSilentCopy)
{
	FRTSHostBoundSpot& Spot = M_Spots[SpotIndex];
	if (Spot.bM_HasEnded || Section == INDEX_NONE)
	{
		return;
	}
	TArray<int32> Parts;
	for (int32 Index = 0; Index < Spot.M_ActorSections.Num(); ++Index)
	{
		AActor* SpotActor = Spot.M_SpotActors[Index].Get();
		if (Spot.M_ActorSections[Index] != Section || not IsValid(SpotActor))
		{
			continue;
		}
		if (SpotActor->FindComponentByClass<UAudioComponent>() != nullptr)
		{
			// The main fire: flames without its light and sound look wrong, so all of it ends.
			// The house stands on, so the lights would glow in the empty air until the actors go.
			for (const TWeakObjectPtr<AActor>& WeakActor : Spot.M_SpotActors)
			{
				TArray<ULightComponent*> Lights;
				if (const AActor* Actor = WeakActor.Get())
				{
					Actor->GetComponents(Lights);
				}
				for (ULightComponent* Light : Lights)
				{
					Light->SetVisibility(false);
				}
			}
			EndSpot(SpotIndex, bIsSilentCopy);
			return;
		}
		// The light inside has no effect of its own: it stays as long as the main fire.
		if (SpotActor->FindComponentByClass<UFXSystemComponent>() != nullptr)
		{
			Parts.Add(Index);
		}
	}
	for (const int32 Index : Parts)
	{
		EndSpotActor(*Spot.M_SpotActors[Index].Get(), bIsSilentCopy);
		Spot.M_SpotActors[Index].Reset();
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

void URTSHostBoundSpotSubsystem::EndSpot(const int32 SpotIndex, const bool bIsSilentCopy)
{
	if (not M_Spots.IsValidIndex(SpotIndex) || M_Spots[SpotIndex].bM_HasEnded)
	{
		return;
	}
	FRTSHostBoundSpot& Spot = M_Spots[SpotIndex];
	Spot.bM_HasEnded = true;

	for (const TWeakObjectPtr<AActor>& WeakSpotActor : Spot.M_SpotActors)
	{
		if (AActor* SpotActor = WeakSpotActor.Get())
		{
			EndSpotActor(*SpotActor, bIsSilentCopy);
		}
	}
}

void URTSHostBoundSpotSubsystem::EndSpotActor(AActor& SpotActor, const bool bIsSilentCopy)
{
	if (bIsSilentCopy)
	{
		SpotActor.Destroy();
		return;
	}
	TArray<UAudioComponent*> AudioComponents;
	SpotActor.GetComponents(AudioComponents);
	for (UAudioComponent* Audio : AudioComponents)
	{
		// Also stops a looping sound that is virtualised right now: it never restarts.
		Audio->FadeOut(RTSHostBoundSpot::AudioFadeOutSeconds, 0.f);
	}
	TArray<UFXSystemComponent*> EffectComponents;
	SpotActor.GetComponents(EffectComponents);
	for (UFXSystemComponent* Effect : EffectComponents)
	{
		// Stops spawning; particles already in the air finish their life.
		Effect->Deactivate();
	}
	if (SpotActor.GetLocalRole() == ROLE_Authority)
	{
		SpotActor.SetLifeSpan(RTSHostBoundSpot::DestroySpotAfterSeconds);
		return;
	}
	// On a guest a map actor has no authority, and SetLifeSpan starts no timer there: its light would glow for ever.
	FTimerHandle UnusedHandle;
	SpotActor.GetWorldTimerManager().SetTimer(UnusedHandle, FTimerDelegate::CreateWeakLambda(&SpotActor, [&SpotActor]()
	{
		// Hidden first: the engine refuses to destroy a replicated actor here.
		SpotActor.SetActorHiddenInGame(true);
		SpotActor.Destroy();
	}), RTSHostBoundSpot::DestroySpotAfterSeconds, false);
}
