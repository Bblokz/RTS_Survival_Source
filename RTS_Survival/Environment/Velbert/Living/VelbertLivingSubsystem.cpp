// Copyright (C) Bas Blokzijl - All rights reserved.

#include "VelbertLivingSubsystem.h"

#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "TimerManager.h"
#include "RTS_Survival/Missions/Velbert/State/VelbertStateful.h"
#include "VelbertDecoyTrain.h"
#include "VelbertLivingProp.h"

namespace VelbertLivingBeat
{
	constexpr float IntervalSeconds = 0.5f;
	constexpr float FirstBeatSeconds = 0.1f;
	constexpr int32 BeatsBetweenSearches = 10;
	// The hosts stand on the map from the start; the later tries are for one that begins a little later.
	constexpr int32 SearchesPerHost = 4;
	// From the ring's centre: the ring itself is 62 m long, the widest picture reaches 122 m from the camera.
	constexpr float TrainWatchDistance = 20000.f;
}

void UVelbertLivingSubsystem::Deinitialize()
{
	if (const UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(M_BeatTimer);
	}
	Super::Deinitialize();
}

void UVelbertLivingSubsystem::RegisterProp(AVelbertLivingProp* Prop)
{
	if (not IsValid(Prop))
	{
		return;
	}
	M_Props.AddUnique(Prop);
	StartBeating();
	if (Prop->GetFollowTag().IsNone())
	{
		return;
	}
	FVelbertLivingHost& Host = M_Hosts.FindOrAdd(Prop->GetFollowTag());
	if (Host.bHasLastState)
	{
		Prop->ApplyHostState(Host.LastState, true);
	}
	else
	{
		Host.SearchesLeft = VelbertLivingBeat::SearchesPerHost;
		M_BeatsUntilSearch = 0;
	}
}

void UVelbertLivingSubsystem::UnregisterProp(AVelbertLivingProp* Prop)
{
	M_Props.RemoveSwap(Prop);
}

void UVelbertLivingSubsystem::RegisterTrain(AVelbertDecoyTrain* Train)
{
	if (not IsValid(Train))
	{
		return;
	}
	M_Trains.AddUnique(Train);
	StartBeating();
}

void UVelbertLivingSubsystem::OnHostStateSet(const FName Tag, AActor* Host, const bool bInstant)
{
	FVelbertLivingHost* const Entry = M_Hosts.Find(Tag);
	if (Entry == nullptr || not IsValid(Host) || not Host->Implements<UVelbertStateful>())
	{
		return;
	}
	Entry->Actor = Host;
	Entry->bWasFound = true;
	if (not bInstant)
	{
		return;
	}
	const int32 State = IVelbertStateful::Execute_GetVelbertState(Host);
	Entry->LastState = State;
	Entry->bHasLastState = true;
	TMap<FName, TPair<int32, bool>> Changed;
	Changed.Add(Tag, TPair<int32, bool>(State, true));
	TellFollowers(Changed);
}

bool UVelbertLivingSubsystem::GetIsBeating() const
{
	const UWorld* const World = GetWorld();
	return World != nullptr && World->GetTimerManager().IsTimerActive(M_BeatTimer);
}

int32 UVelbertLivingSubsystem::GetSoundingCount() const
{
	int32 Count = 0;
	for (const TWeakObjectPtr<AVelbertLivingProp>& Prop : M_Props)
	{
		Count += Prop.IsValid() && Prop->GetIsSounding() ? 1 : 0;
	}
	return Count;
}

void UVelbertLivingSubsystem::StartBeating()
{
	const UWorld* const World = GetWorld();
	if (World == nullptr || GetIsBeating())
	{
		return;
	}
	World->GetTimerManager().SetTimer(M_BeatTimer, this, &UVelbertLivingSubsystem::Beat,
	                                  VelbertLivingBeat::IntervalSeconds, true, VelbertLivingBeat::FirstBeatSeconds);
}

void UVelbertLivingSubsystem::Beat()
{
	Beat_FindMissingHosts();
	Beat_TellFollowers();
	Beat_UpdateNear();
	Beat_StopWhenEmpty();
}

void UVelbertLivingSubsystem::Beat_FindMissingHosts()
{
	if (--M_BeatsUntilSearch >= 0)
	{
		return;
	}
	M_BeatsUntilSearch = VelbertLivingBeat::BeatsBetweenSearches;
	TArray<FName> Missing;
	for (TPair<FName, FVelbertLivingHost>& Host : M_Hosts)
	{
		// A host that was there and is gone was destroyed; it does not come back.
		if (not Host.Value.bWasFound && Host.Value.SearchesLeft > 0)
		{
			--Host.Value.SearchesLeft;
			Missing.Add(Host.Key);
		}
	}
	if (Missing.IsEmpty())
	{
		return;
	}
	for (TActorIterator<AActor> Iterator(GetWorld()); Iterator; ++Iterator)
	{
		if (Iterator->Tags.IsEmpty() || not Iterator->Implements<UVelbertStateful>())
		{
			continue;
		}
		for (const FName Tag : Missing)
		{
			if (Iterator->ActorHasTag(Tag))
			{
				FVelbertLivingHost& Host = M_Hosts[Tag];
				Host.Actor = *Iterator;
				Host.bWasFound = true;
			}
		}
	}
}

void UVelbertLivingSubsystem::Beat_TellFollowers()
{
	// Tag -> (state, whether it is the first one and so shown at once).
	TMap<FName, TPair<int32, bool>> Changed;
	for (TPair<FName, FVelbertLivingHost>& Entry : M_Hosts)
	{
		FVelbertLivingHost& Host = Entry.Value;
		if (not Host.bWasFound)
		{
			continue;
		}
		const int32 State = Host.Actor.IsValid()
			                    ? IVelbertStateful::Execute_GetVelbertState(Host.Actor.Get())
			                    : AVelbertLivingProp::HostIsGone;
		if (Host.bHasLastState && Host.LastState == State)
		{
			continue;
		}
		Changed.Add(Entry.Key, TPair<int32, bool>(State, not Host.bHasLastState));
		Host.LastState = State;
		Host.bHasLastState = true;
	}
	if (not Changed.IsEmpty())
	{
		TellFollowers(Changed);
	}
}

void UVelbertLivingSubsystem::TellFollowers(const TMap<FName, TPair<int32, bool>>& Changed) const
{
	// A copy: a prop that falls unregisters itself.
	const TArray<TWeakObjectPtr<AVelbertLivingProp>> Props = M_Props;
	for (const TWeakObjectPtr<AVelbertLivingProp>& Prop : Props)
	{
		const TPair<int32, bool>* const State = Prop.IsValid() ? Changed.Find(Prop->GetFollowTag()) : nullptr;
		if (State != nullptr)
		{
			Prop->ApplyHostState(State->Key, State->Value);
		}
	}
}

void UVelbertLivingSubsystem::Beat_UpdateNear()
{
	FVector Ear = FVector::ZeroVector;
	FVector Eye = FVector::ZeroVector;
	const bool bHasPlayer = GetEarAndEye(Ear, Eye);
	for (int32 Index = M_Props.Num() - 1; Index >= 0; --Index)
	{
		AVelbertLivingProp* const Prop = M_Props[Index].Get();
		if (Prop == nullptr)
		{
			M_Props.RemoveAtSwap(Index);
			continue;
		}
		Prop->UpdateSound(bHasPlayer, Ear);
	}
	for (const TWeakObjectPtr<AVelbertDecoyTrain>& Train : M_Trains)
	{
		if (Train.IsValid())
		{
			const double WatchDistanceSquared = FMath::Square(VelbertLivingBeat::TrainWatchDistance);
			const bool bIsWatched = FVector::DistSquared(Eye, Train->GetActorLocation()) < WatchDistanceSquared;
			Train->Beat(bHasPlayer && bIsWatched, Ear);
		}
	}
}

void UVelbertLivingSubsystem::Beat_StopWhenEmpty()
{
	M_Trains.RemoveAllSwap([](const TWeakObjectPtr<AVelbertDecoyTrain>& Train) { return not Train.IsValid(); });
	// Beat_UpdateNear has taken out the props that are gone. A new prop or train starts the timer again.
	if (M_Props.IsEmpty() && M_Trains.IsEmpty())
	{
		GetWorld()->GetTimerManager().ClearTimer(M_BeatTimer);
	}
}

bool UVelbertLivingSubsystem::GetEarAndEye(FVector& OutEar, FVector& OutEye) const
{
	const APlayerController* const Player = GetWorld()->GetFirstPlayerController();
	if (Player == nullptr || not Player->IsLocalController())
	{
		return false;
	}
	FRotator Rotation;
	Player->GetPlayerViewPoint(OutEye, Rotation);
	// The game hears from the ground under the camera (URTSAudioMixSubsystem).
	if (not Player->GetAudioListenerAttenuationOverridePosition(OutEar))
	{
		OutEar = OutEye;
	}
	return true;
}
