// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSNetStateChannel.h"

#include "Engine/ActorChannel.h"
#include "Engine/NetConnection.h"
#include "Engine/NetDriver.h"
#include "Engine/PackageMapClient.h"
#include "Misc/CommandLine.h"
#include "RTSNetHostRuntimeActors.h"
#include "RTSNetStateChannelPrivate.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventPlayers.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Players/RTSPlayerStatesSubsystem.h"
#include "RTS_Survival/Player/CPPController.h"

void ARTSNetStateChannel::BeginPlay_InitEvents()
{
	bM_EventsEnabled = FRTSNetHostEvents::Enabled(GetWorld());
	if (not bM_EventsEnabled)
	{
		return;
	}
	M_EventSmoke.Init();
	if (auto* const Host = FRTSNetHostEvents::Find(GetWorld()))
	{
		Host->Attach(*this);
		FParse::Value(FCommandLine::Get(), TEXT("RTSNetEventCopies="), M_EventFrame.Copies);
		M_EventFrame.Copies = FMath::Clamp(M_EventFrame.Copies, 1, 3);
	}
}

FRTSNetAddress ARTSNetStateChannel::EventAddress(const AActor& Actor) const
{
	FRTSNetAddress Address;
	if (not bM_EventsEnabled || not FRTSNetRole::GetIsNetworkedMatch(GetWorld()) || not bM_IsHostSide)
	{
		return Address;
	}
	FRTSNetSquadSlotId Slot;
	bool bSent = false;
	if (M_HostSquads.FindSlotOfSoldier(&Actor, Slot, bSent))
	{
		Address.Kind = ERTSNetAddressKind::Soldier;
		Address.Id = M_HostSquads.GetRoster().GetIsSlotSent(Slot.SquadId, Slot.Slot) ? Slot.ToUnitId().Value : 0;
		return Address;
	}
	const auto* const Runtime = FRTSNetHostRuntimeActors::Find(GetWorld());
	if (Runtime && (Address.Id = Runtime->FindId(Actor)) != 0)
	{
		Address.Kind = ERTSNetAddressKind::Runtime;
		return Address;
	}
	if ((Address.Id = FRTSNetMapIds::Find(Actor)) != 0)
	{
		Address.Kind = ERTSNetAddressKind::Map;
		return Address;
	}
	const UNetConnection* const Connection = GetNetConnection();
	Address.Id = Connection ? FRTSNetHostUnits::GetUnitIdOfActor(*Connection, Actor).Value : 0;
	return Address;
}

void ARTSNetStateChannel::CollectEvent(FRTSNetEvent Event, const AActor* Actor, const FRTSNetAudibility& Sound,
                                       const uint8 OwnerIndex)
{
	if (not bM_EventsEnabled || not bM_IsHostSide || not FRTSNetRole::GetIsNetworkedMatch(GetWorld()))
	{
		return;
	}
	if (OwnerIndex)
	{
		const auto* const Players = GetWorld()->GetSubsystem<URTSPlayerStatesSubsystem>();
		if (not Players || Players->GetControllerOfPlayer(OwnerIndex) != GetOwner())
		{
			return;
		}
	}
	if (IsValid(Actor))
	{
		Event.Address = EventAddress(*Actor);
	}
	FVector Ear = M_ClientView.Location;
	Ear.Z = M_ClientViewGroundZ;
	if (not M_EventFilter.Relevant(Event, Sound, bM_HasClientView ? &Ear : nullptr))
	{
		return;
	}
	Event.Generation = FRTSNetRosterGeneration::ToWire(M_HostSquads.GetRoster().GetGeneration());
	// Hooks after this frame's channel tick already know the stamp. Earlier hooks are stamped by RunEventPasses.
	Event.StampMs = M_LastEventFrame == GFrameCounter ? M_EventFrame.StampMs : 0;
	M_Collected.Add(Event);
}

bool ARTSNetStateChannel::SendEventBatches(UNetConnection& Connection, const ERTSNetPriority Priority,
                                            const ERTSNetBatchEntryKind Kind)
{
	const bool bState = Priority == ERTSNetPriority::State;
	while (true)
	{
		const uint16 Number = M_SentBatches.GetNextBatchNumber();
		M_BatchWriter.Begin(M_ClockEpoch, M_EventFrame.StampMs, Number, Kind);
		if (FRTSNetEventWire::HasGeneration(Kind))
		{
			M_BatchWriter.TryAppendRosterGeneration(M_EventFrame.Generation);
		}
		const bool bStaged = bState ? M_StateSender.Stage(Kind, M_BatchWriter) : M_EventSender.Stage(Priority, M_BatchWriter);
		if (not bStaged)
		{
			return true;
		}
		if (not TrySendBatch(Connection, ERTSNetSendClass::Events, M_MovePassNowSeconds))
		{
			return false;
		}
		M_EventSender.Stats.BudgetBytes += M_BatchWriter.GetPayload().Num() + RTSNetStateChannelPrivate::AssumedRpcOverheadBytes;
		if (bState)
		{
			M_StateSender.Commit(Number, M_EventSender.Stats);
			continue;
		}
		M_EventSender.Commit(Number);
	}
}

bool ARTSNetStateChannel::SendPresentationStates(UNetConnection& Connection)
{
	if ((M_EventFrame.Frame & 1) != 0)
	{
		return true;
	}
	M_StateSender.Prepare(M_EventFrame);
	return SendEventBatches(Connection, ERTSNetPriority::State, ERTSNetBatchEntryKind::SoldierState)
		&& SendEventBatches(Connection, ERTSNetPriority::State, ERTSNetBatchEntryKind::Look)
		&& SendEventBatches(Connection, ERTSNetPriority::State, ERTSNetBatchEntryKind::MountAim);
}

void ARTSNetStateChannel::RunEventPasses(UNetConnection& Connection, const double NowSeconds, const bool bHasRoom)
{
	const double Start = FPlatformTime::Seconds();
	M_MovePassNowSeconds = NowSeconds;
	M_LastEventFrame = GFrameCounter;
	M_EventFrame.Frame = GFrameCounter;
	M_EventFrame.StampMs = FRTSNetMoveBatch::MakeHostStampMs(NowSeconds - M_HostClockStartSeconds);
	M_EventFrame.Generation = FRTSNetRosterGeneration::ToWire(M_HostSquads.GetRoster().GetGeneration());
	M_EventFrame.ResendMs = FRTSNetEventFrame::RetryMs(M_SentBatches.GetMeanRoundTripSeconds());
	M_EventSmoke.Drive(*this, M_EventFrame, M_EventSender, M_StateSender);
	for (FRTSNetEvent& Event : M_Collected)
	{
		Event.StampMs = Event.StampMs ? Event.StampMs : M_EventFrame.StampMs;
		M_EventSender.Add(Event);
	}
	M_Collected.Reset();
	M_EventSender.BeginFrame(M_EventFrame);
	if (M_EventSender.NeedsReset() && not bM_WaitsForEventReset)
	{
		TryResetEvents(Connection);
	}
	const bool bActive = not bM_WaitsForEventReset && not M_EventSender.NeedsReset();
	const bool bMove = bHasRoom && (not bActive
		|| SendEventBatches(Connection, ERTSNetPriority::Assured, ERTSNetBatchEntryKind::Events));
	const double BeforeMove = FPlatformTime::Seconds();
	if (bMove)
	{
		RunSenderPasses(Connection, NowSeconds);
		M_HostCost.SendPasses.Add(NowSeconds, FPlatformTime::Seconds() - BeforeMove);
	}
	const double AfterMove = FPlatformTime::Seconds();
	M_MovePassNowSeconds = NowSeconds;
	if (bMove && bActive && M_MoveSender.GetStats().UnitsLeftInLastPass == 0
		&& M_SoldierSender.GetStats().UnitsLeftInLastPass == 0 && SendPresentationStates(Connection)
		&& SendEventBatches(Connection, ERTSNetPriority::Burst, ERTSNetBatchEntryKind::Events))
	{
		SendEventBatches(Connection, ERTSNetPriority::Cosmetic, ERTSNetBatchEntryKind::Events);
	}
	M_HostCost.Events.Add(NowSeconds, BeforeMove - Start + FPlatformTime::Seconds() - AfterMove);
}

void ARTSNetStateChannel::TryResetEvents(UNetConnection& Connection)
{
	using namespace RTSNetStateChannelPrivate;
	const UActorChannel* const Channel = Connection.FindActorChannelRef(TWeakObjectPtr<AActor>(this));
	if (not Channel || Channel->NumOutRec >= MaxReliableBunchesUnderWay
		|| M_SendBudget.TryTake(ERTSNetSendClass::Events, AssumedRpcOverheadBytes,
			Connection.IsNetReady(false) != 0) != ERTSNetSendBudgetResult::Taken)
	{
		return;
	}
	bM_WaitsForEventReset = true;
	M_EventSender.Reset();
	M_StateSender.MarkAllDirty();
	ClientResetEvents();
	FRTSNetObjectStates::Resync(*this);
}

void ARTSNetStateChannel::ClientResetEvents_Implementation()
{
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		DrawEvents(true);
		ServerEventsReset();
	}
}

void ARTSNetStateChannel::ServerEventsReset_Implementation()
{
	if (bM_IsHostSide && FRTSNetRole::GetIsNetworkedMatch(GetWorld()))
	{
		bM_WaitsForEventReset = false;
	}
}

AActor* ARTSNetStateChannel::ResolveSoldier(const FRTSNetEvent& Event, bool& bExpected) const
{
	const auto& Table = M_ClientSquads.GetTable();
	const uint32 Current = M_ClientSquads.GetRosterGeneration();
	const int64 Generation = FRTSNetRosterGeneration::FromWire(Event.Generation, Current);
	FRTSNetSquadSlotId Slot;
	bExpected = Generation > Current;
	if (bExpected || not FRTSNetSquadSlotId::TryFromUnitId(FRTSNetUnitId{Event.Address.Id}, Slot))
	{
		return nullptr;
	}
	const int32 Index = Table.FindIndex(Slot);
	if (Index >= 0 && Index < Table.Num() && Generation >= Table.GetSoldier(Index).SinceGeneration)
	{
		bExpected = true;
		return Cast<AActor>(Table.GetSoldier(Index).Puppet.Get());
	}
	return FRTSNetClientDeaths::FindDeparted(*GetWorld(), Event.Address, Generation);
}

FRTSNetEventTarget ARTSNetStateChannel::ResolveEvent(const FRTSNetEvent& Event) const
{
	FRTSNetEventTarget Target;
	UWorld* const World = GetWorld();
	if (Event.Address.Id == 0 || not FRTSNetRole::GetIsConnectedClient(World))
	{
		return Target;
	}
	const auto* const Driver = World->GetNetDriver();
	FNetworkGUID Guid;
	Guid.ObjectId = Event.Address.Id;
	switch (Event.Address.Kind)
	{
	case ERTSNetAddressKind::Pawn:
		Target.Actor = Driver->GuidCache.IsValid()
			? Cast<AActor>(Driver->GuidCache->GetObjectFromNetGUID(Guid, true)) : nullptr;
		break;
	case ERTSNetAddressKind::Soldier:
		Target.Actor = ResolveSoldier(Event, Target.bExpected);
		break;
	case ERTSNetAddressKind::Runtime:
		Target.Actor = M_ClientWorld.GetRuntimeActors().FindEventTarget(uint32(Event.Address.Id), Target.bGone, Target.bExpected);
		break;
	case ERTSNetAddressKind::Map:
		Target.Actor = FRTSNetMapIds::Resolve(*World, uint32(Event.Address.Id));
		Target.bGone = Target.Actor == nullptr;
		break;
	}
	Target.bWait = not Target.bGone && not IsValid(Target.Actor);
	return Target;
}

AActor* FRTSNetEventPlayArgs::Resolve(const FRTSNetAddress Secondary) const
{
	if (not IsValid(Channel) || not Event || not FRTSNetRole::GetIsConnectedClient(World))
	{
		return nullptr;
	}
	FRTSNetEvent Query;
	Query.Address = Secondary;
	Query.Generation = Event->Generation;
	return Channel->ResolveEvent(Query).Actor;
}

void ARTSNetStateChannel::PlayEvent(const FRTSNetEvent& Event, AActor* Target, const float Late, const bool bEndOnly)
{
	if (M_EventSmoke.Play(*this, Event, Target, Late))
	{
		return;
	}
	const FRTSNetEventPlayArgs Args{GetWorld(), Target, Event.Body, Event.Size,
		FRTSNetMoveBatch::GetHostSeconds(Event.StampMs), Late, bEndOnly, &Event, this};
	FRTSNetEventPlayers::Play(Args);
}

bool ARTSNetStateChannel::ReadEvents(const FRTSNetBatchHeader& Header, const TConstArrayView<uint8> Bytes)
{
	const auto Kind = ERTSNetBatchEntryKind(Header.EntryKind);
	const bool bEvent = Kind >= ERTSNetBatchEntryKind::Events && Kind <= ERTSNetBatchEntryKind::Look;
	if (not bM_EventsEnabled)
	{
		return not bEvent;
	}
	if (bM_HasEventEpoch && M_EventEpoch != M_HostClock.GetHostTimeEpoch())
	{
		DrawEvents(true);
	}
	M_EventEpoch = M_HostClock.GetHostTimeEpoch();
	bM_HasEventEpoch = true;
	if (not bEvent || Header.ClockEpoch != M_EventEpoch)
	{
		return not bEvent;
	}
	const auto Resolve = [this](const FRTSNetEvent& Event)
	{
		return ResolveEvent(Event);
	};
	const auto Play = [this](const FRTSNetEvent& Event, AActor* Target, const float Late, const bool bEndOnly)
	{
		PlayEvent(Event, Target, Late, bEndOnly);
	};
	const FRTSNetEventPlayout Playout{M_ClientUnits.GetRenderHostSeconds(), Resolve, Play};
	const auto Result = M_ClientEvents.Receive(Header, Bytes, Playout,
		FRTSNetRosterGeneration::ToWire(M_ClientSquads.GetRosterGeneration()));
	constexpr int32 MismatchLimit = 3;
	if (Result == ERTSNetEventRead::UnknownType && ++M_UnknownEventBatches >= MismatchLimit)
	{
		bM_HasWireMismatch = true;
		bM_HasReportedWireMismatch = true;
		ServerReportWireMismatch(FRTSNetWireSetup::CurrentProtocolVersion, uint8(ERTSNetWireVerdict::UnknownEvent));
	}
	return Result == ERTSNetEventRead::Ok;
}

void ARTSNetStateChannel::DrawEvents(const bool bReset)
{
	const auto Resolve = [this](const FRTSNetEvent& Event)
	{
		return ResolveEvent(Event);
	};
	const auto Play = [this](const FRTSNetEvent& Event, AActor* Target, const float Late, const bool bEndOnly)
	{
		PlayEvent(Event, Target, Late, bEndOnly);
	};
	const FRTSNetEventPlayout Playout{M_ClientUnits.GetRenderHostSeconds(), Resolve, Play};
	if (bReset)
	{
		M_ClientEvents.Reset(Playout);
		return;
	}
	if (M_ClientUnits.GetHasRenderTime())
	{
		M_ClientEvents.Draw(Playout);
		M_EventSmoke.ClientSummary(Playout.RenderSeconds, M_ClientEvents);
	}
}
