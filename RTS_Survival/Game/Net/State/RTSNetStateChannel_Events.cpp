// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Game/Net/State/RTSNetStateChannel.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetFightPose.h"
#include "RTS_Survival/Game/Net/Events/RTSNetMapIds.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeFight.h"
#include "RTS_Survival/DeveloperSettings.h"
#include "RTS_Survival/Game/Net/Events/RTSNetHostEvents.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeGateProbes.h"
#include "RTS_Survival/Game/Players/RTSLocalViewer.h"

#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "Engine/ActorChannel.h"
#include "Engine/World.h"
#include "RTS_Survival/Game/Net/Events/RTSNetClientDeaths.h"
#include "Engine/NetConnection.h"
#include "Engine/NetDriver.h"
#include "Engine/PackageMapClient.h"
#include "Misc/CommandLine.h"
#include "RTS_Survival/Game/Net/State/RTSNetHostRuntimeActors.h"
#include "RTS_Survival/Game/Net/State/RTSNetStateChannelPrivate.h"
#include "RTS_Survival/Game/Net/Events/RTSNetEventPlayers.h"
#include "RTS_Survival/Game/Net/Events/RTSNetMountTargets.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Players/RTSPlayerStatesSubsystem.h"
#include "RTS_Survival/Player/CPPController.h"

void ARTSNetStateChannel::BeginPlay_InitEvents()
{
	bM_EventsEnabled = FRTSNetHostEvents::Requested(GetWorld());
	const uint8 LocalEventMode = static_cast<uint8>(bM_EventsEnabled);
	if (not FRTSNetRole::GetIsConnectedClient(*this))
	{
		bM_HostEvents = LocalEventMode;
	}
	else if (bM_HostEvents != LocalEventMode)
	{
		bM_EventsEnabled = false;
		ServerReportWireMismatch(FRTSNetWireSetup::CurrentProtocolVersion, uint8(ERTSNetWireVerdict::EventMode));
		UE_LOG(LogTemp, Error, TEXT("RTS_NET_SMOKE EVENT_MODE_FAILED incompatible event settings"));
	}
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		if (auto* const Table = FRTSNetMapIds::Get(GetWorld()))
		{
			Table->SetClientMode(bM_EventsEnabled);
		}
	}
	if (not bM_EventsEnabled)
	{
		return;
	}
	if (FRTSNetRole::GetIsConnectedClient(*this))
	{
		M_ClientWorld.Feedback.Initialize();
		auto* const Slots = GetWorld()->GetSubsystem<URTSPlayerStatesSubsystem>();
		auto* const Guest = Cast<ACPPController>(GetOwner());
		if (not FRTSPlayers::HasMatchRoles() && Slots && Guest && Slots->GetRegisteredSlot(Guest) == INDEX_NONE)
		{
			Slots->RegisterPlayerController(RTSLocalViewer::Guest, Guest);
		}
	}

	M_EventSmoke.Init();
	if (auto* const Host = FRTSNetHostEvents::Registry(GetWorld()))
	{
		Host->Attach(*this);
		FParse::Value(FCommandLine::Get(), TEXT("RTSNetEventCopies="), M_EventFrame.Copies);
		M_EventFrame.Copies = FMath::Clamp(M_EventFrame.Copies, 1, 3);
	}
}


FRTSNetAddress ARTSNetStateChannel::OrderAddress(const AActor& Actor) const
{
	FRTSNetAddress Address;
	if (not FRTSNetRole::GetIsNetworkedMatch(GetWorld()) || not bM_IsHostSide)
	{
		return Address;
	}
	if (const auto* const Indexed = M_HostSquads.FindEventSlot(Actor))
	{
		const auto Slot = *Indexed;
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
	if (not CanCollectEvents())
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
	if (bM_MapMismatch && Event.Address.Kind == ERTSNetAddressKind::Map)
	{
		return;
	}
	if (Event.Type == ERTSNetEventType::TraceBurst)
	{
		M_StateSender.MarkChanged(Event.Address, false);
	}
	FVector Ear = M_ClientView.Location;
	Ear.Z = M_ClientViewGroundZ;
	if (not M_EventFilter.Relevant(Event, Sound, bM_HasClientView ? &Ear : nullptr))
	{
		return;
	}
	Event.Generation = FRTSNetRosterGeneration::ToWire(M_HostSquads.GetRoster().GetGeneration());
	// Hooks after this frame's channel tick already know the stamp. Earlier hooks are stamped by RunEventPasses.
	Event.bCapturedAtStart = bM_ControlReady && not GetWorld()->HasBegunPlay();
	Event.StampMs = M_LastEventFrame == GFrameCounter ? M_EventFrame.StampMs : 0;
	if (Event.Type == ERTSNetEventType::Death && Event.Address.Id && FRTSNetEventWire::Valid(Event))
	{
		// A GUID can be allocated before the first actor bunch. An always-relevant, awake
		// spawned pawn without a channel has never supplied this client a body to play.
		if (Event.Address.Kind == ERTSNetAddressKind::Pawn && IsValid(Actor) && Actor->IsA<APawn>()
			&& Actor->bAlwaysRelevant && not Actor->IsNetStartupActor() && Actor->NetDormancy <= DORM_Awake)
		{
			UNetConnection* const Connection = GetNetConnection();
			const TWeakObjectPtr<AActor> PawnKey(const_cast<AActor*>(Actor));
			if (Connection && not Connection->FindActorChannelRef(PawnKey))
			{
				return;
			}
		}
		// Spawn and expectation share the reliable world FIFO. Unoffered copies never existed on this client.
		if (Event.Address.Kind == ERTSNetAddressKind::Runtime && not M_RuntimeActorFeed.WasTold(uint32(Event.Address.Id)))
		{
			return;
		}
		M_HostWorldRecords.ExpectDeath(Event.Address.Key());
		if (IsValid(Actor) && (Event.Address.Kind == ERTSNetAddressKind::Pawn
			|| (Actor->IsA<APawn>() && Actor->GetIsReplicated())))
		{
			auto& Wait = M_PawnDeaths.FindOrAdd(Event.Address.Key());
			Wait.Notified = Actor;
			constexpr double PlaybackGrace = 5.;
			Wait.Deadline = FPlatformTime::Seconds() + PlaybackGrace + 4. * FMath::Min(1., double(M_SentBatches.GetMeanRoundTripSeconds()));
		}
	}
	M_ObjectFeed.Track(Event);
	M_Collected.Add(Event);
}

bool ARTSNetStateChannel::SendEventBatches(UNetConnection& Connection, const ERTSNetPriority Priority,
                                            const ERTSNetBatchEntryKind Kind)
{
	const bool bState = Priority == ERTSNetPriority::State;
	while (bState ? M_StateSender.HasDue(Kind) : M_EventSender.HasDue(Priority))
	{
		const uint16 Number = M_SentBatches.GetNextBatchNumber();
		M_BatchWriter.Begin(M_ClockEpoch, M_EventFrame.StampMs, Number, Kind);
		if (FRTSNetEventWire::HasGeneration(Kind))
		{
			M_BatchWriter.TryAppendRosterGeneration(M_EventSender.BatchGeneration(Priority));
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
		if (Priority != ERTSNetPriority::Burst || not M_CopyBudget.CanCopy(M_MovePassNowSeconds, M_EventSender.Waiting()))
		{
			M_EventSender.Commit(Number);
			continue;
		}
		// Commit already accounts for each staged entry. Read its deltas without
		// walking the batch twice more or rebuilding the payload for the spare.
		const auto& Stats = M_EventSender.Stats;
		constexpr uint8 Trace = uint8(ERTSNetEventType::TraceBurst);
		constexpr uint8 Strafe = uint8(ERTSNetEventType::StrafeVolley);
		const int64 PreviousTrace = Stats.Bytes[Trace];
		const int64 PreviousStrafe = Stats.Bytes[Strafe];
		M_EventSender.Commit(Number);
		if (M_NumBurstCopies == M_BurstCopies.Num())
		{
			M_BurstCopies.AddDefaulted();
		}
		auto& Copy = M_BurstCopies[M_NumBurstCopies++];
		Copy.Payload.Reset();
		Copy.Payload.Append(M_BatchWriter.GetPayload());
		Copy.TraceBytes = int32(Stats.Bytes[Trace] - PreviousTrace);
		Copy.StrafeBytes = int32(Stats.Bytes[Strafe] - PreviousStrafe);
	}
	return true;
}

void ARTSNetStateChannel::PollPresentation(UNetConnection& Connection)
{
	M_StateSender.SetView(bM_HasClientView
		? FRTSNetMoveWatchRule::Make(M_ClientView.Location, M_ClientView.Forward, M_ClientView.CosHalfFov,
			DeveloperSettings::Optimization::DistanceAlwaysConsiderUnitInFOV)
		: FRTSNetMoveWatchRule());
	FRTSNetMountTargets MountTargets(*this);
	M_StateSender.BeginPoll(M_EventFrame.StampMs);
#if RTS_WITH_MAP_TESTS
	constexpr uint32 LastAimMs = 120000;
	const bool bFinalAim = not M_StateSender.MountSamplingClosed()
		&& ((FRTSNetSmokeFight::Enabled() && M_EventFrame.StampMs >= LastAimMs) || FRTSNetSmokeFight::bLoadCease);
	if (bFinalAim)
	{
		M_StateSender.RequestFinalAim();
	}
	const double UnitStart = FPlatformTime::Seconds();
#endif
	M_HostUnits.PollPresentation(M_StateSender);
#if RTS_WITH_MAP_TESTS
	const double SquadStart = FPlatformTime::Seconds();
	M_EventSender.Stats.UnitSeconds += SquadStart - UnitStart;
#endif
	M_HostSquads.PollPresentation(M_StateSender, Connection);
#if RTS_WITH_MAP_TESTS
	M_EventSender.Stats.SquadSeconds += FPlatformTime::Seconds() - SquadStart;
#endif
	if (const auto* const Runtime = FRTSNetHostRuntimeActors::Find(GetWorld()))
	{
		Runtime->ForEachTracked([this](const AActor& Actor, const uint32 Id, const ERTSNetRuntimeActorKind Kind)
		{
			if (Kind != ERTSNetRuntimeActorKind::Remnant)
			{
				M_StateSender.Poll(Actor, {Id, ERTSNetAddressKind::Runtime});
			}
		});
	}
	const auto* const Table = FRTSNetMapIds::Get(GetWorld());
	if (Table && not bM_MapMismatch)
	{
		for (const uint32 Id : Table->PollIds)
		{
			if (const AActor* const Actor = Table->Actors[Id - 1].Get())
			{
				M_StateSender.Poll(*Actor, {Id, ERTSNetAddressKind::Map});
			}
		}
	}
	M_StateSender.EndPoll();
#if RTS_WITH_MAP_TESTS
	// Tracking continues after cease fire. Give the fixture a final aim sample and drain its revisions.
	if (bFinalAim)
	{
		M_StateSender.FinishMountSampling();
	}
#endif
}

bool ARTSNetStateChannel::SendPresentationStates(UNetConnection& Connection)
{
	if (not bM_PresentationDue || not M_StateSender.Waiting())
	{
		return true;
	}
	M_StateSender.Prepare(M_EventFrame);
	return SendEventBatches(Connection, ERTSNetPriority::State, ERTSNetBatchEntryKind::SoldierState)
		&& SendEventBatches(Connection, ERTSNetPriority::State, ERTSNetBatchEntryKind::Look)
		&& SendEventBatches(Connection, ERTSNetPriority::State, ERTSNetBatchEntryKind::MountAim);
}

void ARTSNetStateChannel::StageCollected()
{
	// While the reliable reset is in flight only deaths can add to the backlog.
	int32 Keep = 0;
	for (FRTSNetEvent& Event : M_Collected)
	{
		Event.StampMs = Event.bCapturedAtStart || Event.StampMs ? Event.StampMs : M_EventFrame.StampMs;
		if (Event.IsAssured() && M_EventSender.Waiting() >= FRTSNetEventSender::MaxWaiting
			&& not bM_WaitsForEventReset)
		{
			M_EventSender.RequestReset();
		}
		if (M_EventSender.NeedsReset() || bM_WaitsForEventReset
			|| (Event.IsAssured() && M_EventSender.Waiting() >= FRTSNetEventSender::MaxWaiting))
		{
			if (Event.Type == ERTSNetEventType::Death)
			{
				M_Collected[Keep++] = Event;
			}
			else
			{
				M_ObjectFeed.Finish(Event, false);
			}
			continue;
		}
		if (not M_EventSender.Add(Event))
		{
			M_ObjectFeed.Finish(Event, false);
		}
	}
	M_Collected.SetNum(Keep, EAllowShrinking::No);
	M_EventSender.BeginFrame(M_EventFrame);
	for (const auto& Event : M_EventSender.ExpiredFacets)
	{
		M_ObjectFeed.Finish(Event, false);
	}
	M_EventSender.ExpiredFacets.Reset();
}

void ARTSNetStateChannel::SendBurstCopy(UNetConnection& Connection, const double NowSeconds)
{
	if (NowSeconds >= M_NextLossSample)
	{
		constexpr double SampleSeconds = 1.;
		constexpr double SettleSeconds = 0.5;
		M_NextLossSample = NowSeconds + SampleSeconds;
		int64 Sent = 0;
		int64 Confirmed = 0;
		M_SentBatches.GetSettledCounts(NowSeconds, SettleSeconds, Sent, Confirmed);
		const int64 Interval = Sent - M_LastSettled;
		constexpr int64 MinimumSample = 20;
		if (Interval >= MinimumSample)
		{
			M_CopyBudget.Observe(Interval, Confirmed - M_LastConfirmed);
			M_LastSettled = Sent;
			M_LastConfirmed = Confirmed;
		}
	}
	if (not M_CopyBudget.CanCopy(NowSeconds, M_EventSender.Waiting()))
	{
		M_NumBurstCopies = 0;
		return;
	}
	for (int32 Index = 0; Index < M_NumBurstCopies; ++Index)
	{
		const auto& Copy = M_BurstCopies[Index];
		const int32 Bytes = Copy.Payload.Num() + RTSNetStateChannelPrivate::AssumedRpcOverheadBytes;
		if (not M_CopyBudget.Reserve(NowSeconds, Bytes))
		{
			continue;
		}
		if (M_SendBudget.TryTake(ERTSNetSendClass::Events, Bytes, Connection.IsNetReady(false) != 0)
			!= ERTSNetSendBudgetResult::Taken)
		{
			M_CopyBudget.Refused(NowSeconds);
			break;
		}
		// Identical batch number and stamp. No new ACK slot or event sequence.
		ClientReceiveState(Copy.Payload);
		M_Stats.BytesSent += Copy.Payload.Num();
		M_EventSender.Stats.BudgetBytes += Bytes;
		M_EventSender.Stats.BurstCopyBytes += Copy.Payload.Num();
		M_EventSender.Stats.Bytes[uint8(ERTSNetEventType::TraceBurst)] += Copy.TraceBytes;
		M_EventSender.Stats.Bytes[uint8(ERTSNetEventType::StrafeVolley)] += Copy.StrafeBytes;
	}
	M_NumBurstCopies = 0;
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
	constexpr double PresentationInterval = 0.05;
	bM_PresentationDue = M_EventSmoke.IsSyntheticDrive() ? (M_EventFrame.Frame & 1) == 0
		: NowSeconds >= M_NextPresentationPoll;
	if (bM_PresentationDue)
	{
		M_NextPresentationPoll = NowSeconds + PresentationInterval;
	}
	if (not M_EventSmoke.IsSyntheticDrive() && bM_PresentationDue)
	{
#if RTS_WITH_MAP_TESTS
		const double PollStart = FPlatformTime::Seconds();
#endif
		PollPresentation(Connection);
#if RTS_WITH_MAP_TESTS
		M_EventSender.Stats.PollSeconds += FPlatformTime::Seconds() - PollStart;
#endif
	}
	M_EventSmoke.Drive(*this, M_EventFrame, M_EventSender, M_StateSender);
	StageCollected();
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
	if (bMove && bActive && SendPresentationStates(Connection))
	{
		if (not M_EventSmoke.IsSyntheticDrive())
		{
#if RTS_WITH_MAP_TESTS
			const double CopyStart = FPlatformTime::Seconds();
#endif
			SendBurstCopy(Connection, NowSeconds);
#if RTS_WITH_MAP_TESTS
			M_EventSender.Stats.CopySeconds += FPlatformTime::Seconds() - CopyStart;
#endif
		}
		if (SendEventBatches(Connection, ERTSNetPriority::Burst, ERTSNetBatchEntryKind::Events))
		{
			SendEventBatches(Connection, ERTSNetPriority::Cosmetic, ERTSNetBatchEntryKind::Events);
		}
	}
	else
	{
		M_NumBurstCopies = 0;
	}
	const double PostMovement = FPlatformTime::Seconds() - AfterMove;
#if RTS_WITH_MAP_TESTS
	M_EventSender.Stats.PostMovementSeconds += PostMovement;
#endif
	M_HostCost.Events.Add(NowSeconds, BeforeMove - Start + PostMovement);
}




void ARTSNetStateChannel::TryResetEvents(UNetConnection& Connection)
{
	using namespace RTSNetStateChannelPrivate;
	const UActorChannel* const Channel = Connection.FindActorChannelRef(TWeakObjectPtr<AActor>(this));
	if (not Channel || Channel->NumOutRec >= MaxReliableBunchesUnderWay
		|| M_SendBudget.TryTake(ERTSNetSendClass::Events, AssumedRpcOverheadBytes,
			Connection.IsNetReady(false) != 0) != ERTSNetSendBudgetResult::Taken)
	{
		M_CopyBudget.Refused(FPlatformTime::Seconds());
		return;
	}
	PrepareEventReset();
	ClientResetEvents();
}

void ARTSNetStateChannel::PrepareEventReset()
{
	bM_WaitsForEventReset = true;
	M_NumBurstCopies = 0;
	M_EventSender.Reset(true);
	M_StateSender.MarkAllDirty();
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




bool FRTSNetEventPlayArgs::HasScheduledDeath(const uint64 Key, const uint32 Start, const uint32 Deadline) const
{
	return IsValid(Channel) && Channel->M_ClientEvents.HasScheduledDeath(Key, Start, Deadline);
}

bool FRTSNetEventPlayArgs::HasNewerSoldierState() const
{
	return Event && IsValid(Channel) && Channel->M_ClientEvents.HasNewerSoldierState(*Event);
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

namespace RTSNetClientBurstView
{
	bool IsOutOfRange(const UWorld* World, const FRTSNetEvent& Event, const AActor* Source)
	{
		if (Event.Type != ERTSNetEventType::TraceBurst || (Event.Body[0] & RTSNetBurst::Stop) || not IsValid(Source))
		{
			return false;
		}
		const auto* const Controller = World ? World->GetFirstPlayerController() : nullptr;
		if (not Controller || not Controller->PlayerCameraManager)
		{
			return false;
		}
		// The camera can jump after the host's relevance decision. Use both audible endpoints
		// and the same exit margin. A burst always ends in the packed aim offset.
		const FVector Ear = Controller->PlayerCameraManager->GetCameraLocation();
		const FVector Origin = Source->GetActorLocation();
		constexpr int32 OffsetBytes = sizeof(uint32);
		if (Event.Size < OffsetBytes)
		{
			return false;
		}
		FRTSNetEventBytes Reader(Event.Body + Event.Size - OffsetBytes, OffsetBytes);
		const FVector Aim = Origin + FRTSNetEventWire::AimOffset(uint32(Reader.Take(OffsetBytes)));
		const double Limit = FRTSNetAudibility().RadiusCm * FRTSNetAudibility::ExitScale;
		return FMath::Min(FVector::DistSquared2D(Ear, Origin), FVector::DistSquared2D(Ear, Aim)) > FMath::Square(Limit);
	}
}

void ARTSNetStateChannel::PlayEvent(const FRTSNetEvent& Event, AActor* Target, const float Late, const bool bEndOnly)
{
	if (RTSNetClientBurstView::IsOutOfRange(GetWorld(), Event, Target))
	{
		FRTSNetSmokeFight::BurstDrop(Event, TEXT("out_of_range"));
		return;
	}
	if (M_ClientObjects.DeferGap(Event) || not M_ClientObjects.Accept(Event)
		|| (Event.Type != ERTSNetEventType::BehaviourFeedback && M_EventSmoke.Play(*this, Event, Target, Late)))
	{
		AnswerDeath(Event, Target != nullptr);
		return;
	}
	const FRTSNetEventPlayArgs Args{GetWorld(), Target, Event.Body, Event.Size,
		FRTSNetMoveBatch::GetHostSeconds(Event.StampMs), Late, bEndOnly, &Event, this, &M_ClientEvents};
	if (Event.Type == ERTSNetEventType::Death && Event.Address.Kind == ERTSNetAddressKind::Soldier)
	{
		M_ClientEvents.CancelHand(Event.Address.Key(), Event.StampMs);
	}
	auto* const Ledger = Event.Type == ERTSNetEventType::Death ? FRTSNetDeathLedger::Get(GetWorld()) : nullptr;
	if (Ledger && IsValid(Target))
	{
		if (Event.Address.Kind == ERTSNetAddressKind::Map
			&& not FRTSNetClientDeaths::FindDeparted(*GetWorld(), Event.Address, 0))
		{
			M_ClientWorld.NoteMapDeath(*Target);
		}
		Ledger->Begin(*Target, Event.Address);
		if (Event.Address.Kind == ERTSNetAddressKind::Soldier)
		{
			M_ClientSquads.NoteDeath(Event.Address, Target);
		}
	}
#if RTS_WITH_MAP_TESTS
	TGuardValue<const AActor*> ActorScope(FRTSNetSmokeEventLines::PlaybackActor, Target);
	TGuardValue<FRTSNetAddress> AddressScope(FRTSNetSmokeEventLines::PlaybackAddress, Event.Address);
	const bool bPoints = Event.Type == ERTSNetEventType::Look && Event.SubKey() <= uint8(ERTSNetLookField::MaxHealth);
	RTSNetSmoke::FHostPlaybackScope Playback(Target, bPoints, Event.Type == ERTSNetEventType::Death);
#endif
	FRTSNetEventPlayers::Play(Args);
	if (Ledger)
	{
		Ledger->Complete(Event.Address);
	}
	AnswerDeath(Event, Target != nullptr);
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
	const FRTSNetEventPlayout Playout{M_ClientUnits.GetRenderHostSeconds(), Resolve, Play, GetWorld(), this};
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
		if (Event.Type == ERTSNetEventType::TraceBurst && RTSNetBurst::HasOrigin(Event.Address.Kind, Event.Body[0])
			&& FRTSNetMoveBatch::GetHostSeconds(Event.StampMs) <= M_ClientUnits.GetRenderHostSeconds())
		{
			M_ClientSquads.AnchorHiddenWeapon(*GetWorld(), Event);
		}
		return ResolveEvent(Event);
	};
	const auto Play = [this](const FRTSNetEvent& Event, AActor* Target, const float Late, const bool bEndOnly)
	{
		PlayEvent(Event, Target, Late, bEndOnly);
	};
	const FRTSNetEventPlayout Playout{M_ClientUnits.GetRenderHostSeconds(), Resolve, Play, GetWorld(), this};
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
	M_ClientObjects.Draw(*this);
	M_ClientObjects.PlayReady(*this);
}

void ARTSNetStateChannel::AfterClientAnimation(UWorld* World, ELevelTick, float)
{
	if (ReturnBlocked())
	{
		return;
	}
	if (bM_EventsEnabled && not bM_HasWireMismatch && World == GetWorld() && FRTSNetRole::GetIsConnectedClient(World))
	{
#if RTS_WITH_MAP_TESTS
		if (RTSNetFightPose::bTracing)
		{
			RTSNetFightPose::RenderTime = M_ClientUnits.GetRenderHostSeconds();
		}
		const bool bMeasure = FRTSNetSmokeFight::Enabled() || FRTSNetSmokeFight::LoadDrive();
		const double Start = bMeasure ? FPlatformTime::Seconds() : 0.;
#endif
		M_ClientSquads.DrawPresentation(World->GetTimeSeconds());
#if RTS_WITH_MAP_TESTS
		if (bMeasure)
		{
			FRTSNetSmokeFight::PresentationFrame(FPlatformTime::Seconds() - Start);
		}
#endif
	}
}
