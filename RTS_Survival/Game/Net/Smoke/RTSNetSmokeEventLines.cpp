// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSNetSmokeEventLines.h"

#include "RTSNetSmokeClientTracks.h"
#include "Misc/CommandLine.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Net/State/RTSNetStateChannel.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSNetEvents, Log, All);

namespace RTSNetSmokeEventsPrivate
{
	constexpr int32 DurationSeconds = 20;
	constexpr uint32 DrainMs = 3000;
	TWeakObjectPtr<UWorld> DriveWorld;
	TArray<uint64> Units;
	int32 OwnFireCalls = 0;

	bool Active()
	{
#if RTS_WITH_MAP_TESTS
		static const bool bActive = FParse::Param(FCommandLine::Get(), TEXT("NetSmokeDriveEvents"));
		return bActive;
#else
		return false;
#endif
	}

	void Emit(const uint32 Stamp, const int32 Number, FRTSNetEventSender& Events, FRTSNetStateSender& States,
	          const ARTSNetStateChannel& Channel)
	{
		FRTSNetEvent Event;
		Event.StampMs = Stamp;
		Event.Address.Id = Units[(Number - 1) % Units.Num()];
		FRTSNetEventBytes Writer(Event);
		Writer.Put(Number, 4);
		auto* const Collector = FRTSNetHostEvents::Find(Channel.GetWorld());
		if (not Collector)
		{
			return;
		}
		Event.Type = ERTSNetEventType::ProbeA;
		Collector->Collect(Event);
		Event.Type = ERTSNetEventType::ProbeTimed;
		Collector->Collect(Event);
		Event.Type = ERTSNetEventType::ProbeU;
		// Generate an audible probe independently of how far the drive lies from the client's initial camera.
		const FVector Origin = Channel.GetHasClientView() ? Channel.GetClientView().Location : FVector::ZeroVector;
		Collector->Collect(Event, nullptr, FRTSNetAudibility{Origin, Origin});
		// A second U has already waited beyond its grace when it reaches the scheduling pass.
		Event.StampMs -= Event.LifetimeMs() + 1;
		Event.Body[3] = 1;
		const bool bOld = Events.Add(Event);
		Event.Type = ERTSNetEventType::Look;
		Event.StampMs = Stamp;
		FRTSNetEventBytes Health(Event);
		Health.Put(1);
		Health.Put(Number, 2);
		const bool bState = States.Set(Event);
		UE_LOG(LogRTSNetEvents, Display,
			TEXT("RTS_NET_SMOKE EVT_H id=%d stamp=%u unit=%llu ok=%d"), Number, Stamp, Event.Address.Id,
			bOld && bState ? 1 : 0);
	}
}

void FRTSNetSmokeEventLines::Track(UWorld& World, const uint64 Id)
{
	using namespace RTSNetSmokeEventsPrivate;
	if (not Active() || not FRTSNetRole::GetIsNetworkedMatch(&World) || FRTSNetRole::GetIsConnectedClient(&World))
	{
		return;
	}
	if (DriveWorld.Get() != &World)
	{
		DriveWorld = &World;
		Units.Reset();
	}
	Units.AddUnique(Id);
}

void FRTSNetSmokeEventLines::Init()
{
	bM_Drive = RTSNetSmokeEventsPrivate::Active();
	if (bM_Drive)
	{
		FParse::Value(FCommandLine::Get(), TEXT("NetSmokeEventsPerSecond="), M_Rate);
		M_Rate = FMath::Clamp(M_Rate, 1, 60);
	}
}

void FRTSNetSmokeEventLines::Drive(const ARTSNetStateChannel& Channel, const FRTSNetEventFrame& Frame,
                                  FRTSNetEventSender& Events, FRTSNetStateSender& States)
{
	using namespace RTSNetSmokeEventsPrivate;
	if (not bM_Drive || bM_Done || DriveWorld.Get() != Channel.GetWorld() || Units.IsEmpty())
	{
		return;
	}
	constexpr uint32 WarmupMs = 3000;
	if (M_Start == 0)
	{
		M_Start = Frame.StampMs + WarmupMs;
	}
	if (Frame.StampMs < M_Start)
	{
		return;
	}
	const uint32 Elapsed = Frame.StampMs - M_Start;
	const int32 Due = FMath::Min(M_Rate * DurationSeconds, int32(Elapsed * M_Rate / 1000) + 1);
	while (M_Count < Due)
	{
		Emit(Frame.StampMs, ++M_Count, Events, States, Channel);
	}
	if (Elapsed < DurationSeconds * 1000 + DrainMs)
	{
		return;
	}
	bM_Done = true;
	const auto& Stats = Events.Stats;
	const auto& Cost = Channel.GetHostCost().Events;
	UE_LOG(LogRTSNetEvents, Display,
		TEXT("RTS_NET_SMOKE EVT_HOST count=%d waiting=%d expired=%lld bytes=%lld resends=%lld resets=%lld ")
		TEXT("copies=%d cost_ms=%.5f assured=%lld timed=%lld u=%lld lw=%lld"),
		M_Count, Events.Waiting() + States.Waiting(), Stats.Expired, Stats.BudgetBytes, Stats.Resends, Stats.Resets,
		Frame.Copies, 1000 * Cost.GetTotalSeconds() / FMath::Max<int64>(1, Cost.GetNumTotal()),
		Stats.Bytes[uint8(ERTSNetEventType::ProbeA)], Stats.Bytes[uint8(ERTSNetEventType::ProbeTimed)],
		Stats.Bytes[uint8(ERTSNetEventType::ProbeU)], Stats.Bytes[uint8(ERTSNetEventType::Look)]);
}

bool FRTSNetSmokeEventLines::Play(const ARTSNetStateChannel& Channel, const FRTSNetEvent& Event,
                                 const AActor* Target, const float Late)
{
#if RTS_WITH_MAP_TESTS
	if (not bM_Drive || Event.Type < ERTSNetEventType::ProbeA
		|| Event.Type == ERTSNetEventType::SoldierState || Event.Type == ERTSNetEventType::MountAim)
	{
		return false;
	}
	const bool bState = Event.Type == ERTSNetEventType::Look;
	FRTSNetEventBytes Reader(Event.Body, Event.Size);
	Reader.Skip(bState ? 1 : 0);
	const uint32 Number = uint32(Reader.Take(bState ? 2 : 4));
	const auto& Units = Channel.GetClientUnits();
	const uint64 Id = IsValid(Target) ? RTSNetSmoke::GetNetIdOfActor(*Channel.GetWorld(), *Target) : 0;
	UE_LOG(LogRTSNetEvents, Display,
		TEXT("RTS_NET_SMOKE EVT_C id=%u type=%d unit=%llu stamp=%u render=%.6f late=%.6f drawn=%d"),
		Number, int32(Event.Type), Id, Event.StampMs, Units.GetRenderHostSeconds(), Late, Units.GetIsDrawn(Target) ? 1 : 0);
	return true;
#else
	return false;
#endif
}

void FRTSNetSmokeEventLines::ClientSummary(const double Render, const FRTSNetClientEvents& Queue)
{
	if (not bM_Drive || Render - M_LastSummary < 1)
	{
		return;
	}
	M_LastSummary = Render;
	UE_LOG(LogRTSNetEvents, Display,
		TEXT("RTS_NET_SMOKE EVT_CLIENT render=%.5f pending=%d duplicates=%lld unresolved=%lld expired=%lld own_fire_calls=%d"),
		Render, Queue.Pending(), Queue.Duplicates, Queue.Unresolved, Queue.Expired, RTSNetSmokeEventsPrivate::OwnFireCalls);
}

void FRTSNetSmokeEventLines::NoteOwnFire(const UWorld* World)
{
	if (FRTSNetRole::GetIsConnectedClient(World) && RTSNetSmokeEventsPrivate::Active())
	{
		++RTSNetSmokeEventsPrivate::OwnFireCalls;
		UE_LOG(LogRTSNetEvents, Display, TEXT("RTS_NET_SMOKE EVT_OWN_FIRE calls=%d"), RTSNetSmokeEventsPrivate::OwnFireCalls);
	}
}

void FRTSNetSmokeEventLines::Object(const UWorld* World, const FRTSNetAddress Address, const uint8 Facet,
                                   const uint32 Checksum)
{
	if (FRTSNetRole::GetIsNetworkedMatch(World) && RTSNetSmokeEventsPrivate::Active())
	{
		UE_LOG(LogRTSNetEvents, Display, TEXT("RTS_NET_SMOKE OBJ key=%llu facet=%d checksum=%u"),
			Address.Key(), int32(Facet), Checksum);
	}
}

void FRTSNetSmokeEventLines::Sound(const UWorld* World, const FName Name)
{
	if (FRTSNetRole::GetIsNetworkedMatch(World) && RTSNetSmokeEventsPrivate::Active())
	{
		UE_LOG(LogRTSNetEvents, Display, TEXT("RTS_NET_SMOKE SND kind=%s"), *Name.ToString());
	}
}
