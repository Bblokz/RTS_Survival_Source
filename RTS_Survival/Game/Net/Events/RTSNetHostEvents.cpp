// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Game/Net/Events/RTSNetHostEvents.h"
#include "RTS_Survival/Game/Net/Lobby/RTSLobbyService.h"
#include "RTS_Survival/Game/Net/Events/RTSNetMapIds.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeScaleDrive.h"
#include "Engine/GameInstance.h"
#include "RTS_Survival/Game/Net/Start/RTSStartGate.h"
#include "Components/ActorComponent.h"
#include "Misc/CommandLine.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Net/State/RTSNetMatchBootstrap.h"
#include "RTS_Survival/Game/Net/State/RTSNetStateChannel.h"

bool FRTSNetHostEvents::Requested(const UWorld* World)
{
	if (not FRTSNetRole::GetIsNetworkedMatch(World) || URTSLobbyService::IsLobby(World))
	{
		return false;
	}
	static const bool bEnabled = not FParse::Param(FCommandLine::Get(), TEXT("RTSNetEventsOff"));
	return bEnabled;
}

bool FRTSNetHostEvents::Enabled(const UWorld* World)
{
	if (not Requested(World))
	{
		return false;
	}
	if (not FRTSNetRole::GetIsConnectedClient(World))
	{
		return Find(World) != nullptr;
	}
	const auto* const Table = FRTSNetMapIds::Get(World);
	return Table && Table->bEventsActive;
}

FRTSNetHostEvents* FRTSNetHostEvents::Find(const UWorld* World)
{
	auto* const Host = Registry(World);
	if (not Host)
	{
		return nullptr;
	}
	// Capture the pre-join baseline. Once a guest exists respect its mode.
	bool bHasChannel = false;
	for (const auto& Weak : Host->M_Channels)
	{
		const auto* const Channel = Weak.Get();
		if (not Channel || Channel->GetWorld() != World)
		{
			continue;
		}
		bHasChannel = true;
		if (Channel->bM_EventsEnabled && not Channel->bM_HasWireMismatch)
		{
			return Host;
		}
	}
	return bHasChannel ? nullptr : Host;
}

bool FRTSNetHostEvents::HasReader(const UWorld* World) const
{
	for (const auto& Weak : M_Channels)
	{
		const auto* const Channel = Weak.Get();
		if (Channel && Channel->GetWorld() == World && Channel->CanCollectEvents())
		{
			return true;
		}
	}
	return false;
}

FRTSNetHostEvents* FRTSNetHostEvents::Registry(const UWorld* World)
{
	if (not Requested(World) || FRTSNetRole::GetIsConnectedClient(World) || FRTSStartGate::Held(World))
	{
		return nullptr;
	}
	UGameInstance* const Game = World->GetGameInstance();
	auto* const Bootstrap = Game ? Game->GetSubsystem<URTSNetMatchBootstrap>() : nullptr;
	return Bootstrap ? &Bootstrap->GetHostEvents() : nullptr;
}

void FRTSNetHostEvents::Attach(ARTSNetStateChannel& Channel)
{
	M_Channels.AddUnique(&Channel);
}

void FRTSNetHostEvents::HealthChanged(const UActorComponent& Health)
{
	const auto* const Host = Find(Health.GetWorld());
	if (not Host)
	{
		return;
	}
	const AActor* const Actor = Health.GetOwner();
	if (not IsValid(Actor))
	{
		return;
	}
	FRTSNetMapIds::PollDamagedProp(*Actor);
	for (const auto& Weak : Host->M_Channels)
	{
		if (auto* const Channel = Weak.Get(); Channel && Channel->bM_EventsEnabled && not Channel->bM_HasWireMismatch)
		{
			Channel->M_StateSender.MarkChanged(Channel->EventAddress(*Actor), true);
		}
	}
}

bool FRTSNetHostEvents::HoldPawn(AActor& Actor) const
{
	for (const auto& Weak : M_Channels)
	{
		auto* const Channel = Weak.Get();
		if (Channel && Channel->GetWorld() == Actor.GetWorld() && Channel->HoldDyingPawn(Actor))
		{
			return true;
		}
	}
	return false;
}

void FRTSNetHostEvents::Detach(ARTSNetStateChannel& Channel)
{
	M_Channels.RemoveAll([&Channel](const auto& Weak)
	{
		return not Weak.IsValid() || Weak.Get() == &Channel;
	});
}

uint16 FRTSNetHostEvents::NextShot()
{
	if (++M_Shot == 0)
	{
		++M_Shot;
	}
	return M_Shot;
}

FRTSNetAddress FRTSNetHostEvents::AddressOf(const AActor& Actor) const
{
	for (const auto& Weak : M_Channels)
	{
		const auto* const Channel = Weak.Get();
		if (Channel && Channel->bM_EventsEnabled && not Channel->bM_HasWireMismatch && Channel->GetWorld() == Actor.GetWorld())
		{
			return Channel->EventAddress(Actor);
		}
	}
	return FRTSNetAddress();
}

void FRTSNetHostEvents::Collect(const FRTSNetEvent& Event, const AActor* Actor, const FRTSNetAudibility& Sound,
                                const uint8 Owner)
{
	#if RTS_WITH_MAP_TESTS
	if (RTSNetSmoke::StandaloneFight())
	{
		UE_LOG(LogTemp, Error, TEXT("RTS_NET_SMOKE FIGHT_SP_COLLECT"));
	}
#endif
	if (Actor != nullptr && not IsValid(Actor))
	{
		return;
	}
	for (const auto& Weak : M_Channels)
	{
		auto* const Channel = Weak.Get();
		if (Channel && Channel->CanCollectEvents() && (not Actor || Channel->GetWorld() == Actor->GetWorld()))
		{
			Channel->CollectEvent(Event, Actor, Sound, Owner);
		}
	}
}

bool FRTSNetEventFilter::Relevant(const FRTSNetEvent& Event, const FRTSNetAudibility& Sound, const FVector* Ear)
{
	if (Event.Type == ERTSNetEventType::BehaviourFeedback || Ear == nullptr || Event.IsAssured() || Event.Priority() == ERTSNetPriority::State)
	{
		return true;
	}
	const uint64 Key = Event.Address.Key();
	const double Radius = Sound.RadiusCm * (M_Audible.Contains(Key) ? FRTSNetAudibility::ExitScale : 1.0);
	if (FMath::Min(FVector::DistSquared(*Ear, Sound.Origin), FVector::DistSquared(*Ear, Sound.Aim)) > Radius * Radius)
	{
		M_Audible.Remove(Key);
		return false;
	}
	M_Audible.Add(Key);
	return true;
}
