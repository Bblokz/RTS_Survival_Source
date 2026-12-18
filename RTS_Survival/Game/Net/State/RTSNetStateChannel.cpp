// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Game/Net/State/RTSNetStateChannel.h"

#include "Camera/PlayerCameraManager.h"
#include "Engine/ActorChannel.h"
#include "Engine/GameInstance.h"
#include "Engine/NetConnection.h"
#include "Engine/NetDriver.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Net/UnrealNetwork.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"
#include "RTS_Survival/Game/Net/State/RTSNetMatchBootstrap.h"
#include "RTS_Survival/Game/Net/State/RTSNetRosterResync.h"
#include "RTS_Survival/Game/Net/State/RTSNetStateChannelPrivate.h"
#include "RTS_Survival/Game/Players/RTSPlayerViewsSubsystem.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSNetStateChannel, Log, All);

// The bucket of the send budget holds at least one movement batch (SetRate below). A roster message and a world
// message wait for that much room, and movement waits for them: neither may be larger, or the wait never ends.
static_assert(FRTSNetRosterWire::MaxMessageBytes <= FRTSNetMoveBatch::MaxBatchBytes,
              "a roster message must fit the smallest bucket of the send budget");
static_assert(FRTSNetWorldRecordWire::MaxMessageBytes <= FRTSNetMoveBatch::MaxBatchBytes,
              "a world message must fit the smallest bucket of the send budget");

ARTSNetStateChannel::ARTSNetStateChannel()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;
	// The stamps are wall time: the heartbeat also runs while the game is paused.
	PrimaryActorTick.bTickEvenWhenPaused = true;
	// After the units moved, so a batch carries the state of this frame.
	PrimaryActorTick.TickGroup = TG_PostPhysics;
	bReplicates = true;
	bOnlyRelevantToOwner = true;
	SetNetUpdateFrequency(RTSNetStateChannelPrivate::ChannelNetUpdateFrequency);
	const FRTSNetWireSetup DefaultSetup;
	M_WireBoxMin = DefaultSetup.BoxMin;
	M_WireBoxMax = DefaultSetup.BoxMax;
	M_WireStepXYCm = DefaultSetup.StepXYCm;
	M_WireStepZCm = DefaultSetup.StepZCm;
	M_WireProtocolVersion = DefaultSetup.ProtocolVersion;
}

void ARTSNetStateChannel::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	// Set before the actor is first sent and never changed after: they arrive with the actor, before any batch.
	DOREPLIFETIME(ARTSNetStateChannel, bM_HostEvents);
	DOREPLIFETIME(ARTSNetStateChannel, M_MapCount);
	DOREPLIFETIME(ARTSNetStateChannel, M_MapChecksum);
	DOREPLIFETIME_CONDITION(ARTSNetStateChannel, M_WireBoxMin, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(ARTSNetStateChannel, M_WireBoxMax, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(ARTSNetStateChannel, M_WireStepXYCm, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(ARTSNetStateChannel, M_WireStepZCm, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(ARTSNetStateChannel, M_WireProtocolVersion, COND_InitialOnly);
}

FRTSNetWireSetup ARTSNetStateChannel::GetWireSetup() const
{
	FRTSNetWireSetup Setup;
	Setup.BoxMin = M_WireBoxMin;
	Setup.BoxMax = M_WireBoxMax;
	Setup.StepXYCm = M_WireStepXYCm;
	Setup.StepZCm = M_WireStepZCm;
	Setup.ProtocolVersion = M_WireProtocolVersion;
	return Setup;
}

void ARTSNetStateChannel::BeginPlay()
{
	Super::BeginPlay();
	BeginPlay_InitEvents();
	const UWorld* const World = GetWorld();
	const bool bIsHostOfMatch = FRTSNetRole::GetIsNetworkedMatch(World) && not FRTSNetRole::GetIsConnectedClient(World);
	if (not bIsHostOfMatch)
	{
		BeginPlay_InitClientSide();
		return;
	}
	bM_IsHostSide = true;
	FRTSWirePositionGrid WireGrid;
	GetWireSetup().MakeGrid(WireGrid);
	M_MoveSender.SetWireGrid(WireGrid);
	M_SoldierSender.SetWireGrid(WireGrid);
	M_SoldierSender.SetSettings(FRTSNetHostSquadSetup::MakeSoldierSendSettings());
	BeginPlay_InitSendBudget();
	BeginPlay_SetUpUnitPawns();
	BeginPlay_InitClientView();
}

void ARTSNetStateChannel::BeginPlay_CheckWire()
{
	const FRTSNetWireSetup Setup = GetWireSetup();
	const ERTSNetWireVerdict Verdict = Setup.GetVerdict();
	bM_HasWireMismatch = Verdict != ERTSNetWireVerdict::Usable;
	if (not bM_HasWireMismatch)
	{
		return;
	}
	UE_LOG(LogRTSNetStateChannel, Error,
	       TEXT("The host's state stream cannot be read by this build: host protocol %d, this build %d, verdict %d "
		       "(1 = another protocol, 2 = no position grid). No unit of the host is shown; both sides need the same build."),
	       static_cast<int32>(Setup.ProtocolVersion), static_cast<int32>(FRTSNetWireSetup::CurrentProtocolVersion),
	       static_cast<int32>(Verdict));
}


void ARTSNetStateChannel::BeginPlay_InitClientSide()
{
	if (not FRTSNetRole::GetIsConnectedClient(*this))
	{
		// Neither host nor client of a networked match: nothing to do, ever.
		SetActorTickEnabled(false);
		return;
	}
	bM_IsClientSide = true;
	// Set when the world's actors were initialized; again here for a world that got its net driver later.
	URTSNetMatchBootstrap::SetLoadsNetClassesInBackground(GetWorld());
	// The wire values came with the actor, so they are here before the first batch.
	BeginPlay_CheckWire();
	M_ClientUnits.SetWireSetup(GetWireSetup());
	M_ClientUnits.SetTickOwner(this);
	M_ClientSquads.SetWireSetup(GetWireSetup());
	M_RenderDelay.SetIsAdaptive(not FParse::Param(FCommandLine::Get(), RTSNetStateChannelPrivate::FixedRenderDelaySwitch));
	// Batches are read when the frame starts; the puppets are moved before physics, animation and the camera
	// of the frame look at them.
	SetTickGroup(TG_PrePhysics);
	M_AfterAnimation = FWorldDelegates::OnWorldPostActorTick.AddUObject(this, &ARTSNetStateChannel::AfterClientAnimation);
}

void ARTSNetStateChannel::BeginPlay_InitSendBudget()
{
	int32 BudgetBytesPerSecond = 0;
	int32 MovementBytesPerSecond = 0;
	FParse::Value(FCommandLine::Get(), RTSNetStateChannelPrivate::BudgetOption, BudgetBytesPerSecond);
	FParse::Value(FCommandLine::Get(), RTSNetStateChannelPrivate::MovementBudgetOption, MovementBytesPerSecond);
	// Zero, the value without the option, gives the default rates.
	M_SendBudget.SetRate(static_cast<double>(BudgetBytesPerSecond), static_cast<double>(MovementBytesPerSecond),
	                     FRTSNetMoveBatch::MaxBatchBytes + RTSNetStateChannelPrivate::AssumedRpcOverheadBytes);
}

void ARTSNetStateChannel::BeginPlay_SetUpUnitPawns()
{
	UWorld* const World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	M_PawnRegistry.RegisterAllOf(*World);
	M_HostUnits.AddAllOf(*World);
	// Before this client's first replication: no soldier that lives now is ever sent to it as an actor.
	M_HostSquads.AddAllOf(*World);
	BeginPlay_SetUpWorldRecords(*World);
	M_ActorSpawnedHandle = World->AddOnActorSpawnedHandler(
		FOnActorSpawned::FDelegate::CreateUObject(this, &ARTSNetStateChannel::OnWorldActorSpawned));
}

void ARTSNetStateChannel::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	const UWorld* const World = GetWorld();
	if (M_ActorSpawnedHandle.IsValid() && IsValid(World))
	{
		World->RemoveOnActorSpawnedHandler(M_ActorSpawnedHandle);
	}
	M_ActorSpawnedHandle.Reset();
	if (M_AfterAnimation.IsValid())
	{
		FWorldDelegates::OnWorldPostActorTick.Remove(M_AfterAnimation);
	}
	if (bM_IsHostSide)
	{
		ReleaseDyingPawns();
		DropClientView();
	}
	if (auto* const Events = FRTSNetHostEvents::Registry(World))
	{
		Events->Detach(*this);
	}
	Super::EndPlay(EndPlayReason);
}

void ARTSNetStateChannel::OnWorldActorSpawned(AActor* SpawnedActor)
{
	M_PawnRegistry.TryRegister(SpawnedActor);
	// Whether or not this channel was the one to set the pawn up: every client has its own list.
	M_HostUnits.AddPawn(SpawnedActor);
	M_HostSquads.AddActor(SpawnedActor);
	NoteSpawnedActorForWorldRecords(SpawnedActor);
}

void ARTSNetStateChannel::InitHostClock(const double HostClockStartSeconds, const uint8 ClockEpoch)
{
	M_HostClockStartSeconds = HostClockStartSeconds;
	M_ClockEpoch = ClockEpoch;
	bM_HasHostClock = true;
	M_Stats.HostClockStartSeconds = HostClockStartSeconds;
}

void ARTSNetStateChannel::RaiseEngineRateCap(UNetConnection& Connection) const
{
	using namespace RTSNetStateChannelPrivate;
	// The driver's caps for every client are left alone. They only clamp a net speed a client sends later; the
	// tick sees the lower value in the next frame and lifts it again.
	Connection.CurrentNetSpeed = FMath::Max(Connection.CurrentNetSpeed, EngineRateCapBytesPerSecond);
}

void ARTSNetStateChannel::Tick_ClientSide()
{
	if (bM_HasWireMismatch)
	{
		// Nothing is read, drawn, acknowledged or asked for; the host is told once and stops sending.
		if (not bM_HasReportedWireMismatch)
		{
			bM_HasReportedWireMismatch = true;
			ServerReportWireMismatch(FRTSNetWireSetup::CurrentProtocolVersion, static_cast<uint8>(GetWireSetup().GetVerdict()));
		}
		return;
	}
	UWorld* const World = GetWorld();
	if (World == nullptr)
	{
		return;
	}
	// One local time for both: the clock's answer for it is the frame's render time.
	const double LocalNowSeconds = FPlatformTime::Seconds();
	// Before the clock is asked: a line that became jittery is drawn further behind from this frame on.
	if (M_RenderDelay.Update(LocalNowSeconds))
	{
		M_HostClock.SetInterpolationDelay(M_RenderDelay.GetWantedDelaySeconds());
	}
	M_RenderDelay.NoteFrame(LocalNowSeconds);
	M_ClientUnits.Tick(*World, M_HostClock, LocalNowSeconds, M_ClientEvents.Pending() > 0);
	M_ClientSquads.Tick(*World, M_HostClock, LocalNowSeconds);
	M_ClientWorld.Tick(*World);
	if (bM_EventsEnabled && FRTSNetRole::GetIsConnectedClient(World))
	{
		CheckMapIds();
		DrawEvents(false);
	}
	SendViewIfDue(LocalNowSeconds);
	// One acknowledgement for all the batches this frame took in; a frame without a batch sends none.
	if (M_AckReceiver.GetNumUnreported() > 0)
	{
		SendAck();
	}
	if (M_ClientSquads.TryTakeRosterRequest(LocalNowSeconds))
	{
		ServerRequestRoster();
	}
}

void ARTSNetStateChannel::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bM_IsClientSide)
	{
		Tick_ClientSide();
		return;
	}
	if (not bM_IsHostSide)
	{
		return;
	}
	const double TickStartSeconds = FPlatformTime::Seconds();
	UNetConnection* const Connection = GetNetConnection();
	if (not IsValid(GetOwner()) || Connection == nullptr)
	{
		// The client left: nobody is there to send to.
		Destroy();
		return;
	}
	// Also before the client answered: a soldier that was spawned unfinished must stop replicating in the
	// frame it is finished.
	M_HostSquads.SetUpPendingActors();
	M_HostPlainActors.SetUpPendingActors();
	// A client that stopped telling where it looks is not served a view any more.
	if (bM_HasClientView && FPlatformTime::Seconds() - M_ClientViewSeconds > FRTSNetViewRule::StaleSeconds)
	{
		DropClientView();
	}
	// A client that cannot read the state stream is sent none of it.
	if (not bM_HasHostClock || bM_HasWireMismatch)
	{
		return;
	}
	// Wall time, not the frame's delta: the budget and the stamps must not pause or scale with the game.
	const double NowSeconds = FPlatformTime::Seconds();
	// Not before the client has answered: until then it may not be reading, and what the engine sends for the
	// join must stay under the engine's own cap or it overruns the client's socket buffer.
	if (bM_HasClientAnswered && Connection->CurrentNetSpeed < RTSNetStateChannelPrivate::EngineRateCapBytesPerSecond)
	{
		RaiseEngineRateCap(*Connection);
	}
	M_Stats.SaturatedFrames += Connection->IsNetReady(false) != 0 ? 0 : 1;
	M_SendBudget.Refill(NowSeconds);
	if (bM_HasClientAnswered)
	{
		CheckPawnWaits(NowSeconds);
		RunMovePass(*Connection, NowSeconds);
	}
	// Every movement batch carried a stamp: a heartbeat is only owed when none went out.
	SendHeartbeatIfDue(*Connection, NowSeconds);
	M_HostCost.Tick.Add(NowSeconds, FPlatformTime::Seconds() - TickStartSeconds);
}

void ARTSNetStateChannel::RunMovePass(UNetConnection& Connection, const double NowSeconds)
{
	using namespace RTSNetStateChannelPrivate;
	const UWorld* const World = GetWorld();
	if (not IsValid(World))
	{
		return;
	}
	// One time for the whole frame, in the whole milliseconds a stamp has: every keyframe of this pass starts
	// at the stamp of its batch, so an entry does not carry that time again.
	const uint32 FrameStampMs = FRTSNetMoveBatch::MakeHostStampMs(NowSeconds - M_HostClockStartSeconds);
	M_FrameHostSeconds = FRTSNetMoveBatch::GetHostSeconds(FrameStampMs);
	const AWorldSettings* const WorldSettings = World->GetWorldSettings();
	const double TimeDilation = WorldSettings != nullptr ? WorldSettings->GetEffectiveTimeDilation() : 1.0;
	const bool bIsPaused = World->IsPaused();
	// The stamps are wall time, so the speeds a prediction is made from must be too.
	const double WallSpeedScale = FRTSNetWallTimeRule::GetWallSpeedScale(bIsPaused, TimeDilation);
	M_Stats.PausedFrames += bIsPaused ? 1 : 0;
	M_Stats.DilatedFrames += not bIsPaused && not FMath::IsNearlyEqual(TimeDilation, 1.0) ? 1 : 0;
	const double ReadStartSeconds = FPlatformTime::Seconds();
	M_HostUnits.ReadInto(Connection, M_MoveSender, M_FrameHostSeconds, WallSpeedScale,
	                     M_SentBatches.GetMeanRoundTripSeconds());
	const double UnitsReadSeconds = FPlatformTime::Seconds();
	M_HostCost.ReadUnits.Add(NowSeconds, UnitsReadSeconds - ReadStartSeconds);
	FeedRemovedMapSquads(*World);
	FeedRemovedMapActors(*World);
	FeedRuntimeActors(*World, NowSeconds);
	if (bM_EventsEnabled)
	{
		CheckMapIds();
		FRTSNetObjectStates::Feed(*this);
	}
	const double SquadsStartSeconds = FPlatformTime::Seconds();
	M_HostSquads.Update(Connection, M_SoldierSender, M_FrameHostSeconds, WallSpeedScale,
	                    M_SentBatches.GetMeanRoundTripSeconds());
	M_HostCost.ReadSquads.Add(NowSeconds, FPlatformTime::Seconds() - SquadsStartSeconds);
	// A waiting roster message goes first: movement may use the whole budget frame after frame, and soldiers
	// whose slot was never sent have no movement to send at all. A soldier's movement still starts in the frame
	// after its slot went out: the squads were read above.
	const bool bRosterWaits = M_HostSquads.GetRoster().GetHasUnsent();
	const int32 NumRosterSentFirst = bRosterWaits ? SendRosterIfDue(Connection, bM_EventsEnabled ? MaxRosterMessagesPerFrame : RosterMessagesBeforeMovement) : 0;
	const double RosterSendBytes = static_cast<double>(FRTSNetRosterWire::MaxMessageBytes + AssumedRpcOverheadBytes);
	// The budget does not hold one roster message yet: movement leaves it alone for this frame so that it does.
	const bool bMovementWaitsForRoster = bRosterWaits && NumRosterSentFirst == 0
		&& M_SendBudget.GetAvailableBytes() < RosterSendBytes;
	M_Stats.MovePassesHeldForRoster += bMovementWaitsForRoster ? 1 : 0;
	// World records that found no room go first too: they have no other way past a budget movement uses up.
	const bool bWorldWaits = (bM_EventsEnabled || bM_WorldRecordsWereHeld) && M_HostWorldRecords.GetHasUnsent();
	const bool bWorldSentFirst = bWorldWaits && SendWorldRecordsIfDue(Connection);
	const double WorldSendBytes = static_cast<double>(FRTSNetWorldRecordWire::MaxMessageBytes + AssumedRpcOverheadBytes);
	const bool bMovementWaitsForWorld = bWorldWaits && not bWorldSentFirst
		&& M_SendBudget.GetAvailableBytes() < WorldSendBytes;
	M_Stats.MovePassesHeldForWorld += bMovementWaitsForWorld ? 1 : 0;
	if (bM_EventsEnabled && FRTSNetRole::GetIsNetworkedMatch(World))
	{
		RunEventPasses(Connection, NowSeconds, not bMovementWaitsForRoster && not bMovementWaitsForWorld);
		return;
	}
	if (not bMovementWaitsForRoster && not bMovementWaitsForWorld)
	{
		const double PassesStartSeconds = FPlatformTime::Seconds();
		RunSenderPasses(Connection, NowSeconds);
		M_HostCost.SendPasses.Add(NowSeconds, FPlatformTime::Seconds() - PassesStartSeconds);
	}
	SendRosterIfDue(Connection, MaxRosterMessagesPerFrame - NumRosterSentFirst);
	// After the roster: a squad without its slots shows nothing, a class that is not loaded ahead only arrives later.
	// Not in a frame that tried before movement: one try and at most one world message per frame.
	if (not bWorldWaits)
	{
		SendWorldRecordsIfDue(Connection);
	}
}

void ARTSNetStateChannel::FeedRemovedMapSquads(const UWorld& World)
{
	const UGameInstance* const GameInstance = World.GetGameInstance();
	const URTSNetMatchBootstrap* const Bootstrap =
		GameInstance != nullptr ? GameInstance->GetSubsystem<URTSNetMatchBootstrap>() : nullptr;
	if (Bootstrap == nullptr)
	{
		return;
	}
	const TArray<FString>& Names = Bootstrap->GetRemovedMapSquadNames(&World);
	// The list only grows; a new world starts a new channel.
	for (; M_NumRemovedMapSquadsFed < Names.Num(); ++M_NumRemovedMapSquadsFed)
	{
		M_HostSquads.GetRoster().AddRemovedMapSquad(Names[M_NumRemovedMapSquadsFed]);
	}
}

void ARTSNetStateChannel::ServerRequestRoster_Implementation()
{
	if (not bM_IsHostSide)
	{
		return;
	}
	const double NowSeconds = FPlatformTime::Seconds();
	// Whatever a client sends, the whole roster goes out to it at most this often.
	if (not FRTSNetRosterResyncRule::GetIsAnswerDue(bM_HasAnsweredRosterRequest, NowSeconds - M_RosterRequestAnsweredSeconds))
	{
		++M_Stats.RosterRequestsDropped;
		return;
	}
	bM_HasAnsweredRosterRequest = true;
	M_RosterRequestAnsweredSeconds = NowSeconds;
	++M_Stats.RosterRequestsAnswered;
	M_HostSquads.ResendEverything(M_SoldierSender);
}

// RunSenderPasses is in RTSNetStateChannel_Passes.cpp.

int32 ARTSNetStateChannel::SendRosterIfDue(UNetConnection& Connection, const int32 MaxMessages)
{
	using namespace RTSNetStateChannelPrivate;
	// Both RPCs share a reliable channel. Identify dying slots before any removal or roster reset.
	if (M_HostWorldRecords.HasPendingSoldierDeaths())
	{
		return 0;
	}
	FRTSNetHostRoster& Roster = M_HostSquads.GetRoster();
	const int32 LargestSendBytes = FRTSNetRosterWire::MaxMessageBytes + AssumedRpcOverheadBytes;
	int32 NumSent = 0;
	for (int32 MessageIndex = 0; MessageIndex < MaxMessages && Roster.GetHasUnsent(); ++MessageIndex)
	{
		const UActorChannel* const ActorChannel = Connection.FindActorChannelRef(TWeakObjectPtr<AActor>(this));
		const bool bHasRoom = ActorChannel != nullptr && ActorChannel->NumOutRec < MaxReliableBunchesUnderWay
			&& Connection.IsNetReady(false) != 0
			&& M_SendBudget.GetAvailableBytes() >= static_cast<double>(LargestSendBytes);
		// Asked before the message is built: the roster counts what it builds as sent.
		if (not bHasRoom || not Roster.BuildMessage(M_RosterPayload, M_FrameHostSeconds))
		{
			++M_Stats.RosterSendsHeld;
			return NumSent;
		}
		if (M_SendBudget.TryTake(ERTSNetSendClass::Events, M_RosterPayload.Num() + AssumedRpcOverheadBytes, true)
			!= ERTSNetSendBudgetResult::Taken)
		{
			M_CopyBudget.Refused(FPlatformTime::Seconds());
		}
		++M_Stats.RosterMessagesSent;
		M_Stats.RosterBytesSent += M_RosterPayload.Num();
		ClientReceiveRoster(M_RosterPayload);
		++NumSent;
	}
	return NumSent;
}

void ARTSNetStateChannel::ClientReceiveRoster_Implementation(const TArray<uint8>& Payload)
{
	// The host never takes its own messages, whatever the engine makes of a channel without a connection.
	if (not FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	if (bM_HasWireMismatch)
	{
		++M_Stats.ReceivedUnderWireMismatch;
		return;
	}
	++M_Stats.RosterMessagesReceived;
	// A message that cannot be read is counted by the reader; the slots it named never get a puppet.
	M_ClientSquads.ReadRosterMessage(Payload.GetData(), Payload.Num());
}

void ARTSNetStateChannel::BeginMoveBatch(const uint32 HostStampMs)
{
	// The stamp the pass made its keyframes at, which is this frame's own: see RunMovePass.
	M_BatchWriter.Begin(M_ClockEpoch, HostStampMs, M_SentBatches.GetNextBatchNumber(), M_MovePassEntryKind);
	if (M_MovePassEntryKind == ERTSNetBatchEntryKind::SquadSlotPrediction)
	{
		// Every roster message built so far: the client takes the batch once it has received as many.
		M_BatchWriter.TryAppendRosterGeneration(
			FRTSNetRosterGeneration::ToWire(M_HostSquads.GetRoster().GetGeneration()));
	}
}

bool ARTSNetStateChannel::TryAppendMoveEntry(const uint8* EntryBytes, const int32 NumEntryBytes)
{
	return M_BatchWriter.TryAppendEntry(EntryBytes, NumEntryBytes);
}

bool ARTSNetStateChannel::TrySendMoveBatch(uint16& OutBatchNumber)
{
	UNetConnection* const Connection = M_MovePassConnection.Get();
	if (Connection == nullptr)
	{
		return false;
	}
	// The number BeginMoveBatch wrote into the header: nothing was sent since.
	OutBatchNumber = M_SentBatches.GetNextBatchNumber();
	const int32 NumPayloadBytes = M_BatchWriter.GetPayload().Num();
	if (not TrySendBatch(*Connection, ERTSNetSendClass::Movement, M_MovePassNowSeconds))
	{
		return false;
	}
	// Each sender's bytes apart: what a moving vehicle costs is judged without the soldiers' batches.
	const bool bIsSoldierBatch = M_MovePassEntryKind == ERTSNetBatchEntryKind::SquadSlotPrediction;
	M_Stats.MoveBytesSent += bIsSoldierBatch ? 0 : NumPayloadBytes;
	M_Stats.SoldierMoveBytesSent += bIsSoldierBatch ? NumPayloadBytes : 0;
	return true;
}

void ARTSNetStateChannel::BeginBatch(const ERTSNetBatchEntryKind EntryKind, const double NowSeconds)
{
	const uint32 HostStampMs = FRTSNetMoveBatch::MakeHostStampMs(NowSeconds - M_HostClockStartSeconds);
	M_BatchWriter.Begin(M_ClockEpoch, HostStampMs, M_SentBatches.GetNextBatchNumber(), EntryKind);
}

bool ARTSNetStateChannel::TrySendBatch(UNetConnection& Connection, const ERTSNetSendClass SendClass,
                                       const double NowSeconds)
{
	const TArray<uint8>& Payload = M_BatchWriter.GetPayload();
	if (Payload.Num() < FRTSNetMoveBatch::HeaderBytes)
	{
		return false;
	}
	// Asked for every batch: an earlier batch of this frame may have filled the connection, and the engine
	// drops an unreliable RPC on a full connection without a word.
	const bool bIsConnectionReady = Connection.IsNetReady(false) != 0;
	const int32 NumBudgetBytes = Payload.Num() + RTSNetStateChannelPrivate::AssumedRpcOverheadBytes;
	const ERTSNetSendBudgetResult BudgetResult = M_SendBudget.TryTake(SendClass, NumBudgetBytes, bIsConnectionReady);
	if (BudgetResult != ERTSNetSendBudgetResult::Taken)
	{
		M_CopyBudget.Refused(NowSeconds);
		M_Stats.SendsHeldConnectionNotReady += BudgetResult == ERTSNetSendBudgetResult::ConnectionNotReady ? 1 : 0;
		M_Stats.SendsHeldOverBudget += BudgetResult == ERTSNetSendBudgetResult::ConnectionNotReady ? 0 : 1;
		return false;
	}
	// Hands out the number BeginBatch wrote into the header.
	const uint16 BatchNumber = M_SentBatches.NoteSent(NowSeconds, Payload.Num());
	// Both private rings expire with the shared ring, even if a sender is silent through a number wrap.
	M_MoveSender.ReleaseBatchSlot(BatchNumber);
	M_SoldierSender.ReleaseBatchSlot(BatchNumber);
	if (bM_EventsEnabled)
	{
		M_EventSender.ReleaseBatchSlot(BatchNumber);
		M_StateSender.ReleaseBatchSlot(BatchNumber);
	}
	M_HeartbeatSchedule.NoteSent(NowSeconds);
	M_Stats.BytesSent += Payload.Num();
	ClientReceiveState(Payload);
	return true;
}

void ARTSNetStateChannel::SendHeartbeatIfDue(UNetConnection& Connection, const double NowSeconds)
{
	if (not M_HeartbeatSchedule.GetIsDue(NowSeconds))
	{
		return;
	}
	// A heartbeat that is refused stays due and is tried again next frame.
	BeginBatch(ERTSNetBatchEntryKind::MovePrediction, NowSeconds);
	TrySendBatch(Connection, ERTSNetSendClass::Heartbeat, NowSeconds);
}

void ARTSNetStateChannel::ClientReceiveState_Implementation(const TArray<uint8>& Payload)
{
	// The host never takes its own batches, whatever the engine makes of a channel without a connection.
	if (not FRTSNetRole::GetIsConnectedClient(*this))
	{
		return;
	}
	if (bM_HasWireMismatch)
	{
		++M_Stats.ReceivedUnderWireMismatch;
		return;
	}
	FRTSNetBatchHeader Header;
	const uint8* EntryBytes = nullptr;
	int32 NumEntryBytes = 0;
	if (not FRTSNetMoveBatchReader::TryRead(Payload.GetData(), Payload.Num(), Header, EntryBytes, NumEntryBytes))
	{
		++M_Stats.BatchesRefused;
		return;
	}
	++M_Stats.BatchesReceived;
	// A monotonic wall clock of this PC, as the host clock asks for.
	const double LocalNowSeconds = FPlatformTime::Seconds();
	// Only the sample: the clock is not asked for a time here. Its first answer fixes what it slews from, and
	// the first batches after a join arrive in one late burst, stalest first.
	const double HostStampSeconds = FRTSNetMoveBatch::GetHostSeconds(Header.HostStampMs);
	if (M_HostClock.AddSample(Header.ClockEpoch, HostStampSeconds, LocalNowSeconds))
	{
		// How much longer this batch took than the fastest one the clock holds. What of that this client's own
		// frames account for is not the line's lateness: the rule takes it off from the frames noted in the tick.
		M_RenderDelay.AddSampleOfFrame(LocalNowSeconds,
		                               M_HostClock.GetTargetOffset() - (HostStampSeconds - LocalNowSeconds));
	}
	const bool bIsMoveBatch = Header.EntryCount > 0
		&& Header.EntryKind == static_cast<uint8>(ERTSNetBatchEntryKind::MovePrediction);
	if (bIsMoveBatch && not M_ClientUnits.ReadMoveBatch(EntryBytes, NumEntryBytes, Header.EntryCount,
	                                                    Header.HostStampMs, LocalNowSeconds))
	{
		// The host takes an acknowledged batch for delivered: one that could not be read is left unanswered, so
		// the host sends its units again.
		++M_Stats.MoveBatchesNotAcked;
		return;
	}
	const bool bIsSoldierBatch = Header.EntryCount > 0
		&& Header.EntryKind == static_cast<uint8>(ERTSNetBatchEntryKind::SquadSlotPrediction);
	if (bIsSoldierBatch && not M_ClientSquads.ReadMoveBatch(EntryBytes, NumEntryBytes, Header.EntryCount,
	                                                        Header.HostStampMs, Header.ClockEpoch))
	{
		// Unreadable, or for a slot whose roster message is still under way: unanswered, the host sends the
		// soldiers of the batch again.
		++M_Stats.SoldierBatchesNotAcked;
		return;
	}
	// A batch of a kind this build does not know (ERTSNetBatchEntryKind::AircraftAttitude) is passed over.
	if (not ReadEvents(Header, MakeArrayView(EntryBytes, NumEntryBytes)))
	{
		++M_Stats.BatchesRefused;
		return;
	}
	M_AckReceiver.NoteBatchReceived(Header.BatchNumber);
	// The acknowledgement goes out once per frame, from the tick: the engine sends what a frame wrote when the
	// frame ends, so a message per batch reached the host no sooner and cost a message each. Only a frame that
	// takes in more batches than one message can name sends here.
	if (M_AckReceiver.GetNumUnreported() >= FRTSNetAckReceiver::MaxUnreportedBatches)
	{
		SendAck();
	}
}

void ARTSNetStateChannel::SendAck()
{
	// Without its owner the channel has no way to the host yet; the next acknowledgement repeats this one.
	if (GetNetConnection() == nullptr)
	{
		++M_Stats.AcksNotSent;
		return;
	}
	M_AckReceiver.MakeMessage().Write(M_AckPayload);
	M_AckReceiver.NoteReported();
	++M_Stats.AcksSent;
	ServerAckState(M_AckPayload);
}

void ARTSNetStateChannel::ServerAckState_Implementation(const TArray<uint8>& Payload)
{
	if (not bM_IsHostSide)
	{
		return;
	}
	FRTSNetAckMessage Message;
	if (not FRTSNetAckMessage::TryRead(Payload.GetData(), Payload.Num(), Message))
	{
		++M_Stats.AcksRefused;
		return;
	}
	++M_Stats.AcksReceived;
	bM_HasClientAnswered = true;
	const double NowSeconds = FPlatformTime::Seconds();
	FRTSNetAckedBatches NewlyAcked;
	if (M_SentBatches.NoteAck(Message, NowSeconds, NewlyAcked) > 0)
	{
		OnBatchesAcked(NewlyAcked, NowSeconds);
	}
}

void ARTSNetStateChannel::OnBatchesAcked(const FRTSNetAckedBatches& NewlyAcked, const double NowSeconds)
{
	// The reports go to the units' send records, which count time on the clock of the keyframes.
	M_MoveSender.NoteBatchesAcked(NewlyAcked, NowSeconds - M_HostClockStartSeconds);
	// Each sender only finds the batches it sent itself under their numbers.
	M_SoldierSender.NoteBatchesAcked(NewlyAcked, NowSeconds - M_HostClockStartSeconds);
	if (bM_EventsEnabled)
	{
		M_EventSender.NoteBatchesAcked(NewlyAcked);
		for (const auto& Event : M_EventSender.DeliveredFacets)
		{
			M_ObjectFeed.Finish(Event, true);
		}
		M_EventSender.DeliveredFacets.Reset();
		M_StateSender.NoteBatchesAcked(NewlyAcked);
	}
}

double ARTSNetStateChannel::PeekHostTime(const double LocalNowSeconds) const
{
	// Asked of a copy, so the clock itself stays as it is.
	FRTSHostClockEstimate ClockCopy = M_HostClock;
	return ClockCopy.GetHostTime(LocalNowSeconds);
}
