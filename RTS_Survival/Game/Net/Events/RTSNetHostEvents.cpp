// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSNetHostEvents.h"
#include "Engine/GameInstance.h"
#include "Misc/CommandLine.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Net/State/RTSNetMatchBootstrap.h"
#include "RTS_Survival/Game/Net/State/RTSNetStateChannel.h"

bool FRTSNetHostEvents::Enabled(const UWorld* World)
{
	if (not FRTSNetRole::GetIsNetworkedMatch(World))
	{
		return false;
	}
	static const bool bEnabled = not FParse::Param(FCommandLine::Get(), TEXT("RTSNetEventsOff"))
		&& (FParse::Param(FCommandLine::Get(), TEXT("RTSNetEventsOn"))
			|| FParse::Param(FCommandLine::Get(), TEXT("NetSmokeDriveEvents")));
	return bEnabled;
}

FRTSNetHostEvents* FRTSNetHostEvents::Find(const UWorld* World)
{
	if (not Enabled(World) || FRTSNetRole::GetIsConnectedClient(World))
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
		if (Channel && Channel->GetWorld() == Actor.GetWorld())
		{
			return Channel->EventAddress(Actor);
		}
	}
	return FRTSNetAddress();
}

void FRTSNetHostEvents::Collect(const FRTSNetEvent& Event, const AActor* Actor, const FRTSNetAudibility& Sound,
                                const uint8 Owner)
{
	if (Actor != nullptr && not IsValid(Actor))
	{
		return;
	}
	for (const auto& Weak : M_Channels)
	{
		auto* const Channel = Weak.Get();
		if (Channel && Channel->GetHasClientAnswered() && (not Actor || Channel->GetWorld() == Actor->GetWorld()))
		{
			Channel->CollectEvent(Event, Actor, Sound, Owner);
		}
	}
}

bool FRTSNetEventFilter::Relevant(const FRTSNetEvent& Event, const FRTSNetAudibility& Sound, const FVector* Ear)
{
	if (Ear == nullptr || Event.IsAssured() || Event.Priority() == ERTSNetPriority::State)
	{
		return true;
	}
	const uint64 Key = Event.Address.Key();
	constexpr double ExitScale = 1.2;
	const double Radius = Sound.RadiusCm * (M_Audible.Contains(Key) ? ExitScale : 1.0);
	if (FMath::Min(FVector::DistSquared(*Ear, Sound.Origin), FVector::DistSquared(*Ear, Sound.Aim)) > Radius * Radius)
	{
		M_Audible.Remove(Key);
		return false;
	}
	M_Audible.Add(Key);
	return true;
}
