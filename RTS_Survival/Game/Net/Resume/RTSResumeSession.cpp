#include "RTSResumeSession.h"
#include "RTSReturnLobby.h"
#include "../../Coop/Contracts/CoopMatchContext.h"
#include "RTSResumeBindings.h"
#include "../Players/RTSOwnerSession.h"
#include "../Orders/RTSOrderSession.h"
#include "RTS_Survival/Player/CPPController.h"
#include "../Lobby/RTSLobbyService.h"
#include "../Start/RTSMatchStart.h"
#include "../State/RTSNetMatchBootstrap.h"
#include "../State/RTSNetStateChannel.h"
#include "../../Players/RTSPlayerStatesSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/Engine.h"
#include "../Events/RTSNetMapIds.h"
#include "Engine/NetConnection.h"
#include "Engine/NetDriver.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"

#if RTS_WITH_MAP_TESTS
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"

namespace RTSResumeAudit
{
	void ReadPitOwners(UWorld& World)
	{
		int32 Count = 0;
		for (TActorIterator<ACPPTurretsMaster> It(&World); It; ++It)
		{
			if (not It->GetClass()->GetName().Contains(TEXT("GerPit_Flak88")))
			{
				continue;
			}
			const auto* const Bound = Cast<AActor>(It->NetCopy_GetOwner());
			const int32 Expected = FRTSPlayers::GetOwningPlayerOfActor(Bound ? Bound : It->GetParentActor());
			UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE LIVE pit turret=%s owner=%d expected=%d bound=%s"),
				*It->GetName(), It->MapTest_CachedOwner(), Expected, *GetNameSafe(Bound));
			++Count;
		}
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE LIVE pits count=%d"), Count);
	}
}
#endif

bool FRTSResumeSession::PreLogin(UWorld& World, const FString& Options)
{
	const int64 Now = RTSStart::Now();
#if RTS_WITH_MAP_TESTS
	if (Smoke && Smoke->Hold(Now))
	{
		return false;
	}
#endif
	if (bEnd || Host.Phase != ERTSReturnPhase::Waiting || Now >= Host.Deadline || not Seat || not Seat->PreLogin(World, Options))
	{
		return false;
	}
	if (not Host.Challenge(Now))
	{
		Seat->Abandon();
		return false;
	}
	return true;
}

bool FRTSResumeSession::Login(FRTSMatchStart& Start, UNetConnection& Connection, const FString& Options)
{
	const int64 Now = RTSStart::Now();
	if (bEnd || not Start.bHost || not Seat || not Seat->Consume(Connection, Options) || not Host.Admit(Now))
	{
		return false;
	}
	bReturning = true;
	FocusByRequest.Reset();
	bLocalBindings = false;
	bInventory = bSlots = bLocalReady = bRemoteReady = bPausedReport = false;
	Failure.Reset();
	Start.M_Header.Generation = Start.Slots.Generation = Host.Generation;
	Start.M_Header.Round = Host.Round;
	Start.M_Local.Epoch = Host.Epoch;
	Start.M_Queue.Reset();
	Start.M_InSample = Start.M_InReliable = Start.M_OutReliable = Start.M_OutSample = 0;
	Start.M_NextClass = 0;
	Start.bM_Prepared = false;
	Start.M_Remote = FRTSReadyReport();
	Start.Barrier = FRTSStartBarrier();
	Start.Barrier.Phase = ERTSStartPhase::Loading;
	ClearSnapshot();
	Writer.Manifest.Id = Host.Generation;
	Writer.Manifest.Round = Host.Round;
	Writer.Manifest.Epoch = Host.Epoch;
	Writer.Manifest.Cut = Host.Fence.Cut;
	Writer.Manifest.Setup = Start.M_Local.SetupHash;
	Providers->ResetConnection(Host.Generation);
	return true;
}

void FRTSResumeSession::Adopt(FRTSMatchStart& Start, const FRTSControlHeader& Header)
{
	Start.M_Header.Generation = Start.Slots.Generation = Host.Generation = Header.Generation;
	Start.M_Header.Round = Host.Round = Header.Round;
	Host.ResetLife(RTSStart::Now());
	Host.Fence.bHeld = true;
	Providers->ResetConnection(Header.Generation);
}

void FRTSResumeSession::ClearSnapshot()
{
	Writer = FRTSSnapshotWriter();
	Reader = FRTSSnapshotReader();
	auto Mission = MoveTemp(StreamState.Mission);
	auto Flights = MoveTemp(StreamState.Flights);
	StreamState = FRTSResumeStreamState();
	StreamState.Mission = MoveTemp(Mission);
	StreamState.Flights = MoveTemp(Flights);
}

void FRTSResumeSession::Revoke(FRTSMatchStart& Start)
{
	auto* const Link = Start.Link.Get();
	auto* const Channel = Start.Channel.Get();
	Start.Link.Reset();
	Start.Channel.Reset();
	Start.M_Queue.Reset();
	Seat->Abandon();
	bReturning = false;
	ClearSnapshot();
	if (Channel)
	{
		Channel->DropClientView();
		Channel->Destroy();
	}
	if (Link)
	{
		if (auto* const Connection = Link->GetNetConnection())
		{
			Connection->Close();
		}
		Link->Destroy();
	}
}

bool FRTSResumeSession::InDebrief(const FRTSMatchStart* Start)
{
	return Start && ((Start->Coop && Start->Coop->bFinished) || (Start->CustomCoop && Start->CustomCoop->bIsFinished));
}

void FRTSResumeSession::Lost(FRTSMatchStart& Start, const uint32 Generation)
{
	if (InDebrief(&Start))
	{
		return;
	}
	if (not Start.bHost)
	{
		if (not bGuestLost)
		{
			bGuestLost = true;
			Providers->FenceOrders(true);
			if (auto* const Lobby = URTSLobbyService::Active(Start.World.Get()))
			{
				Lobby->RetryReturn();
			}
		}
		return;
	}
#if RTS_WITH_MAP_TESTS
	// The returned process exits normally at the end of the measured simulation interval.
	// Keep the smoke runner ticking through its client-left grace period.
	int32 Duration = 0;
	if (Start.Smoke.Live && Generation > 1 && Start.bReleased && Host.Phase == ERTSReturnPhase::Running
		&& FParse::Value(FCommandLine::Get(), TEXT("NetSmokeSeconds="), Duration) && Duration > 0
		&& FPlatformTime::Seconds() - Start.Origin >= Duration)
	{
		return;
	}
#endif
	if (not Host.Loss(Generation, RTSStart::Now()))
	{
		return;
	}
	Providers->FenceOrders(true);
	if (auto* const Slots = URTSPlayerStatesSubsystem::Match(Start.World.Get()))
	{
		Slots->Binding(FRTSMatchSlots::Guest)->Suspend(Generation);
	}
	Revoke(Start);
}

void FRTSResumeSession::Focus(const uint8 Owner)
{
	if (Host.Phase == ERTSReturnPhase::Delegated && Host.Grant.SetFocus(Owner))
	{
		Providers->Rebind(Host.Grant);
	}
}

void FRTSResumeSession::Pause(FRTSMatchStart& Start, UWorld& World, const int64 Now)
{
	if (Host.Phase == ERTSReturnPhase::Freezing)
	{
		Providers->FenceOrders(true);
		bLocalBindings = false;
		FocusByRequest.Reset();
		constexpr double Milliseconds = 1000.;
		FRTSFrozenCut Cut;
		Cut.Tick = Start.SimulationTick();
		Cut.Movement = uint32(uint64((double(Now) / RTSStart::Second - Start.Origin) * Milliseconds));
		Cut.Simulation = uint64(World.GetTimeSeconds() * Milliseconds);
		Cut.LastRequest = Providers->LastCommitted();
		Host.Boundary(Cut);
#if RTS_WITH_MAP_TESTS
		if (Start.Smoke.Live)
		{
			// Fixture objective records the tick and elapsed world time of its pause.
			FRTSStartWire Objective;
			Objective.Put(Cut.Simulation, 8);
			StreamState.Mission.Schema = 1;
			StreamState.Mission.Revision = Cut.Tick;
			StreamState.Mission.Payload = MoveTemp(Objective.Data);
			const int64 Detected = Host.Deadline - FRTSReconnectCoordinator::Window;
			if (FParse::Param(FCommandLine::Get(), TEXT("NetSmokeShortReturn")))
			{
				constexpr int64 TestWindow = 12 * RTSStart::Second;
				Host.Deadline = Detected + TestWindow;
			}
			UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE LIVE paused at=%lld utc=%lld progress=%lld tick=%u sim=%llu deadline=%lld"),
				Now, FDateTime::UtcNow().GetTicks(), Host.Life.Progress, Cut.Tick, Cut.Simulation, Host.Deadline);
		}
#endif
	}
	Host.Fence.HoldWorld(World);
}

bool FRTSResumeSession::BeforeTick(FRTSMatchStart& Start, UWorld& World)
{
	if (not Blocked())
	{
		return false;
	}
	const int64 Now = RTSStart::Now();
	if (not Start.bHost)
	{
		Host.Fence.HoldWorld(World);
		if (bGuestLost || Start.Barrier.Phase != ERTSStartPhase::Committed
			|| Now + Start.M_Offset < Start.Barrier.Proposal.Instant)
		{
			return true;
		}
		if (not Start.Barrier.GuestCanPresent(Now + Start.M_Offset, Start.M_LastEcho + Start.M_Offset)
			|| not Start.Barrier.Release(Now + Start.M_Offset, false))
		{
			Lost(Start, Host.Generation);
			return true;
		}
		Present(Start, World, Now);
		return true;
	}
	Pause(Start, World, Now);
	auto* const Slots = URTSPlayerStatesSubsystem::Match(&World);
	if (not Slots)
	{
		return true;
	}
	if (Host.Phase == ERTSReturnPhase::Committed && not Start.Barrier.Release(Now, true))
	{
		if (Start.Barrier.Phase != ERTSStartPhase::Failed && Now < Host.Deadline)
		{
			return true;
		}
		Host.bLostAfterCommit = true;
	}
	const bool bCommitted = Host.Phase == ERTSReturnPhase::Committed;
	Host.Grant.bRivals = Slots->HumansAreRivals();
	// Nobody waits for a guest that has already lost.
	const bool bIsGuestOut = Start.CustomCoop && Start.CustomCoop->GetIsOut(FRTSMatchSlots::Guest);
	if (Host.Decide(*Slots->Binding(FRTSMatchSlots::Guest), Now, bIsGuestOut || (bEnd && not Host.Grant.bRivals)))
	{
		Finish(Start, World, Now);
	}
	else if (bCommitted && Host.Phase == ERTSReturnPhase::Waiting)
	{
		Slots->Binding(FRTSMatchSlots::Guest)->Suspend(Host.Generation);
		Revoke(Start);
	}
	return true;
}

void FRTSResumeSession::Present(FRTSMatchStart& Start, UWorld& World, const int64 Now)
{
	FRTSStartWire Presentation;
	Presentation.WriteProposal(Start.Barrier.Proposal);
	constexpr int32 Copies = 3;
	for (int32 Index = 0; Index < Copies; ++Index)
	{
		Start.Send(ERTSControl::Present, Presentation, Index == 0);
		if (auto* const Connection = World.GetNetDriver() ? World.GetNetDriver()->ServerConnection.Get() : nullptr)
		{
			Connection->FlushNet();
		}
	}
	Finish(Start, World, Now);
}

void FRTSResumeSession::Finish(FRTSMatchStart& Start, UWorld& World, const int64 Now)
{
	const bool bTakeover = Host.Phase == ERTSReturnPhase::Delegated;
#if RTS_WITH_MAP_TESTS
	Start.CostTransition = bTakeover ? TEXT("takeover") : TEXT("restore");
#endif
	const int64 Local = bTakeover ? Now : Start.Barrier.Proposal.Instant - Start.M_Offset;
#if RTS_WITH_MAP_TESTS
	if (Start.Smoke.Live)
	{
		RTSResumeAudit::ReadPitOwners(World);
		FRTSStartWire Objective;
		Objective.Data = StreamState.Mission.Payload;
		const uint64 ElapsedMs = Objective.Read(8);
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE LIVE mission schema=%u tick=%u sim=%llu valid=%d"),
			uint32(StreamState.Mission.Schema), StreamState.Mission.Revision, ElapsedMs, int32(Objective.Complete()));
		const auto& Manifest = Start.bHost ? Writer.Manifest : Reader.Manifest;
		const FString Proof = bTakeover ? TEXT("delegated") : Manifest.Encode().Digest();
		constexpr double Milliseconds = 1000.;
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE LIVE release at=%lld target=%lld generation=%u tick=%u sim=%llu world=%llu proof=%s complete=%d"),
			Now, Start.Barrier.Proposal.Instant, Host.Generation, Host.Fence.Cut.Tick, Host.Fence.Cut.Simulation,
			uint64(World.GetTimeSeconds() * Milliseconds), *Proof, int32(Start.bHost ? Writer.bComplete : Reader.bComplete));
	}
#endif
	Start.Origin = Host.Fence.Cut.Origin(Local);
	Start.MovementMs = Host.Fence.Cut.Movement;
	Start.SimulationMs = Host.Fence.Cut.Simulation;
	Start.HostTick = Host.Fence.Cut.Tick;
	Start.M_LastRate = -1;
	Start.M_Tick = Host.Fence.Cut.Tick;
	Start.bReleased = true;
#if RTS_WITH_MAP_TESTS
	if (Smoke)
	{
		Smoke->Released(Start, *this, Now);
	}
#endif
	if (Start.bHost)
	{
		auto* const Boot = World.GetGameInstance()->GetSubsystem<URTSNetMatchBootstrap>();
		Boot->M_HostClockStartSeconds = Start.Origin;
	}
	if (bTakeover)
	{
		Revoke(Start);
	}
	else
	{
		bAwaitingRights = not Start.bHost;
		if (Start.bHost)
		{
			Seat->Rotate();
			FRTSStartWire Rights;
			Host.Rights(Rights, false);
			Start.Send(RTSResumeWire::Rights, Rights);
		}
		if (auto* const Channel = Start.Channel.Get(); Channel && Start.bHost)
		{
			Channel->InitHostClock(Start.Origin, Host.Epoch);
			Channel->M_StateSender.MarkAllDirty();
		}
		Host.Life.Progress = Now;
		if (auto* const Lobby = URTSLobbyService::Active(&World); Lobby && Lobby->Return && not Start.bHost)
		{
			Lobby->Return->Released();
			Lobby->Released();
		}
	}
	bReturning = false;
	bEnd = false;
	ClearSnapshot();
	if (Start.bHost)
	{
		Providers->Rebind(Host.Grant);
	}
	Host.Fence.ReleaseWorld(World, Start.bHost);
	Providers->FenceOrders(bAwaitingRights);
}

#if RTS_WITH_MAP_TESTS
void FRTSResumeSession::DriveSmoke(FRTSMatchStart& Start, UWorld& World)
{
	const uint8 Notice = Smoke->Notice(Start, *this, World);
	if (Notice)
	{
		FRTSStartWire Plan;
		Plan.Put(Notice, 1);
		Start.Send(RTSResumeWire::PlannedDrop, Plan);
	}
	Smoke->Pump(Start, *this, World);
	if (not Start.bHost && Smoke->Case == TEXT("ResumeRepair") && not Smoke->bStaleSent
		&& Start.bReleased && not bAwaitingRights && Host.Generation > 1)
	{
		Smoke->bStaleSent = InjectOldOrder(Start);
	}
}

bool FRTSResumeSession::InjectOldOrder(FRTSMatchStart& Start) const
{
	FRTSOrderIntent Intent;
	Intent.Type = ERTSPlayerCommandType::StartResearch;
	TArray<uint8> Encoded;
	if (not FRTSOrderCodec::Encode(Intent, Encoded))
	{
		return false;
	}
	const auto Parts = FRTSOrderCodec::Parts(1, Encoded);
	FRTSControlHeader Stale = Start.M_Header;
	Stale.Kind = RTSOrders::Part;
	--Stale.Generation;
	Stale.Sequence = Start.M_OutReliable + 1;
	return Parts.Num() == 1 && Start.Transmit(Parts[0].Pack(Stale), true);
}
#endif

static void DismissReturnOverlay(const FRTSMatchStart& Start, UWorld& World)
{
	auto* const Lobby = URTSLobbyService::Active(&World);
	if (not Lobby || not Lobby->Return)
	{
		return;
	}
	// The engine's failure delegate may run after the lobby's callback.
	if (not Start.bHost && GEngine)
	{
		FRTSReturnLobby::KeepDebrief(&Start, GEngine->GetWorldContextFromWorld(&World));
	}
	if (Lobby->Return->Overlay)
	{
		Lobby->Return->Remove(World);
	}
}

void FRTSResumeSession::SendHeartbeat(FRTSMatchStart& Start, const int64 Now)
{
	if (not Host.Life.Progress)
	{
		Host.ResetLife(Now);
	}
	FRTSStartWire Beat;
	if (Start.Link.Get() && Host.Life.Due(Now, Beat))
	{
		Start.Send(RTSResumeWire::Life, Beat, false);
	}
}

bool FRTSResumeSession::Pump(FRTSMatchStart& Start, UWorld& World, const int64 Now)
{
	if (InDebrief(&Start))
	{
		DismissReturnOverlay(Start, World);
		return false;
	}
	if (not Start.bReleased && not bReturning)
	{
		return false;
	}
	if (auto* const Lobby = URTSLobbyService::Active(&World); Lobby && Lobby->Return)
	{
		Lobby->Return->Update(World, this, Start.bHost);
	}
#if RTS_WITH_MAP_TESTS
	if (Smoke)
	{
		DriveSmoke(Start, World);
	}
#endif
	if (Host.Phase == ERTSReturnPhase::Authenticating && Now >= Host.AttemptDeadline)
	{
		Lost(Start, Host.Generation);
	}
	if (Host.Phase == ERTSReturnPhase::Delegated && Now >= NextRefresh)
	{
		constexpr int64 RefreshPeriod = RTSStart::Second / 10;
		NextRefresh = Now + RefreshPeriod;
		FRTSResumeBindings::RefreshDelegated(Start);
	}
	if (bGuestLost || (not bReturning && Host.Phase != ERTSReturnPhase::Running))
	{
		return true;
	}
	SendHeartbeat(Start, Now);
	const bool bMonitoring = not bReturning || bInventory || Host.Life.Received != 0;
	if (not Failure.IsEmpty() || (bMonitoring && Host.Life.Lost(Now))
		|| (not Start.bHost && bReturning && bPausedReport && Now >= Host.Deadline))
	{
		UE_LOG(LogTemp, Warning, TEXT("RTS_NET link lost side=%s failure=%s silence_ms=%lld"),
			Start.bHost ? TEXT("host") : TEXT("guest"), *Failure, (Now - Host.Life.Progress) / 1000);
		Lost(Start, Host.Generation);
		return true;
	}
	if (not bReturning)
	{
		return bAwaitingRights;
	}
	if (Start.bHost)
	{
		Host.Fence.ReplicatePaused(World, ReplicationCursor);
	}
	else if (Start.Link.Get())
	{
		Start.Probe(Now);
	}
	Transfer(Start, World, Now);
	return true;
}

bool FRTSResumeSession::PrepareReplica(FRTSMatchStart& Start, UWorld& World, const int64 Now)
{
	if (not Start.Channel.Get())
	{
		for (TActorIterator<ARTSNetStateChannel> It(&World); It; ++It)
		{
			Start.Channel = *It;
			break;
		}
	}
	auto* const Boot = World.GetGameInstance()->GetSubsystem<URTSNetMatchBootstrap>();
	Start.M_Inventory.Poll(World, Boot->MapIds, Start.M_Local);
	if (Start.M_Inventory.Failure.Failed())
	{
		Failure = FString::Printf(TEXT("Inventory:%s:%s"), *Start.M_Inventory.Failure.Field, *Start.M_Inventory.Failure.Actual);
		return false;
	}
	if (not Start.M_Inventory.bComplete || not bPausedReport || Start.M_NextClass != Start.M_PartCount
		|| not Start.Channel.Get() || not Start.Slots.Ready(&World) || not Start.M_Clock.Settle(Now, Start.M_Local))
	{
		return false;
	}
	if (not Start.InstallBalance() || not Start.CheckPrerequisites()
		|| Start.M_PreparedSeed != uint32(Start.M_Inventory.Seed) || not Start.ActivateSeats(World)
		|| not Start.Owner || not Start.Owner->Attach(Start) || not Seat->Accepted())
	{
		Failure = TEXT("ReplicaSetup");
		return false;
	}
	Expected.Setup = Start.M_Local.SetupHash;
	Start.M_Local.Mask = RTSStart::Prerequisites;
	World.RemoveOnActorPreSpawnInitialization(Start.M_PreSpawn);
	Start.M_PreSpawn.Reset();
	Start.Channel.Get()->InitializeStream();
	bReplica = true;
	Start.M_Pawns.Reset();
	Start.RestoreStartup();
	World.GetGameState()->HandleBeginPlay();
	const auto* const Table = FRTSNetMapIds::Get(&World);
	if (not Table || not Table->BindingsComplete())
	{
		Failure = TEXT("MapBinding");
		return false;
	}
	Start.Orders->Resolver.IndexMap(World);
	if (not Start.ReleaseCoop())
	{
		Failure = TEXT("CoopReplica");
		return false;
	}
	Host.Fence.HoldWorld(World);
	FRTSStartWire Body;
	Body.WriteReport(Start.M_Local);
	Start.Send(RTSResumeWire::Inventory, Body);
	Host.Life.Progress = Now;
	return true;
}

void FRTSResumeSession::Transfer(FRTSMatchStart& Start, UWorld& World, const int64 Now)
{
	if (not Start.Link.Get())
	{
		return;
	}
	if (Start.bHost && not bInventory)
	{
		auto* const Guest = Cast<ACPPController>(Start.Link.Get()->GetOwner());
		if (not IsValid(Guest) || not Start.Owner || (Start.Owner->Remote.Endpoint.Get() != Guest
			&& not Start.Owner->Remote.Attach(*Guest)))
		{
			Failure = TEXT("GuestBinding");
			return;
		}
		Start.Prepare();
		constexpr int32 ManifestWindow = 8;
		if (not bPausedReport && Start.M_Queue.Num() < ManifestWindow)
		{
			FRTSStartWire PauseBody;
			Host.PauseState(PauseBody, Now);
			PauseBody.Put(Host.Epoch, 1);
			Start.Send(RTSResumeWire::Pause, PauseBody);
			bPausedReport = true;
		}
		return;
	}
	if (not Start.bHost && not bInventory)
	{
		bInventory = PrepareReplica(Start, World, Now);
		return;
	}
	auto* const Channel = Start.Channel.Get();
	if (not Channel)
	{
		Failure = TEXT("Channel");
		return;
	}
	if (not MapReady(*Channel))
	{
		return;
	}
	TransferBlocks(Start, *Channel, Now);
}

bool FRTSResumeSession::MapReady(ARTSNetStateChannel& Channel)
{
	if (not Channel.bM_EventsEnabled)
	{
		return true;
	}
	Channel.CheckMapIds();
	if (Channel.bM_MapMismatch || Channel.bM_HasWireMismatch)
	{
		Failure = TEXT("MapIds");
		return false;
	}
	return Channel.bM_MapReady;
}

void FRTSResumeSession::TransferBlocks(FRTSMatchStart& Start, ARTSNetStateChannel& Channel, const int64 Now)
{
	FRTSResumeStream Adapter(StreamState, Channel, *Providers);
	const auto Send = [this, &Start](const ERTSControl Kind, FRTSStartWire Body)
	{
		constexpr int32 BulkQueue = 4;
		if (Start.M_Queue.Num() >= BulkQueue)
		{
			return false;
		}
#if RTS_WITH_MAP_TESTS
		if (Smoke && Kind == RTSResumeWire::Part && Smoke->Fault(Body))
		{
			return true;
		}
#endif
		Start.Send(Kind, Body);
		return true;
	};
	if (Start.bHost && not Writer.bSealed && Adapter.Capture(Writer) == ERTSApplyResult::Invalid)
	{
		Failure = Writer.Error.IsEmpty() ? TEXT("Capture") : Writer.Error;
		return;
	}
	if (Start.bHost)
	{
		for (uint32 Index = 0; Index < RTSResumeWire::Window && Writer.Pump(Send); ++Index)
		{
		}
	}
	else if (not Reader.Pump(Adapter, Now, Send))
	{
		Failure = TEXT("ReplicaApply");
	}
	if (Start.bHost ? Writer.bComplete : Reader.bComplete)
	{
		Report(Start, Now);
	}
}
