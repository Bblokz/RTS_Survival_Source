// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSNetStateChannel.h"

#include "Engine/NetConnection.h"
#include "Engine/NetDriver.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Net/UnrealNetwork.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"

namespace RTSNetStateChannelPrivate
{
	// What the engine's rate cap of the connection is set to: far above the channel's budget, so that the budget
	// is the limit that counts.
	constexpr int32 EngineRateCapBytesPerSecond = 1000000;
	// Bytes the engine adds around the payload of one RPC (bunch and packet headers); an estimate, counted
	// against the budget with every batch.
	constexpr int32 AssumedRpcOverheadBytes = 16;
	// The channel's only replicated properties are sent once with the actor; after that the engine only has to
	// keep it open.
	constexpr float ChannelNetUpdateFrequency = 1.f;
	// Command line: the host's whole send budget to one client in bytes per second, and the share of it that
	// movement may use.
	const TCHAR* const BudgetOption = TEXT("RTSNetMoveBudget=");
	const TCHAR* const MovementBudgetOption = TEXT("RTSNetMovementBudget=");
}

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
	BeginPlay_InitSendBudget();
	BeginPlay_SetUpUnitPawns();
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
	// The wire values came with the actor, so they are here before the first batch.
	M_ClientUnits.SetWireSetup(GetWireSetup());
	M_ClientUnits.SetTickOwner(this);
	// Batches are read when the frame starts; the puppets are moved before physics, animation and the camera
	// of the frame look at them.
	SetTickGroup(TG_PrePhysics);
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
	Super::EndPlay(EndPlayReason);
}

void ARTSNetStateChannel::OnWorldActorSpawned(AActor* SpawnedActor)
{
	M_PawnRegistry.TryRegister(SpawnedActor);
	// Whether or not this channel was the one to set the pawn up: every client has its own list.
	M_HostUnits.AddPawn(SpawnedActor);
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

void ARTSNetStateChannel::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bM_IsClientSide)
	{
		if (UWorld* const World = GetWorld())
		{
			M_ClientUnits.Tick(*World, M_HostClock, FPlatformTime::Seconds());
		}
		return;
	}
	if (not bM_IsHostSide)
	{
		return;
	}
	UNetConnection* const Connection = GetNetConnection();
	if (not IsValid(GetOwner()) || Connection == nullptr)
	{
		// The client left: nobody is there to send to.
		Destroy();
		return;
	}
	if (not bM_HasHostClock)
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
		RunMovePass(*Connection, NowSeconds);
	}
	// Every movement batch carried a stamp: a heartbeat is only owed when none went out.
	SendHeartbeatIfDue(*Connection, NowSeconds);
}

void ARTSNetStateChannel::RunMovePass(UNetConnection& Connection, const double NowSeconds)
{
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
	M_HostUnits.ReadInto(Connection, M_MoveSender, M_FrameHostSeconds, WallSpeedScale,
	                     M_SentBatches.GetMeanRoundTripSeconds());
	M_MovePassConnection = &Connection;
	M_MovePassNowSeconds = NowSeconds;
	M_MoveSender.RunPass(M_FrameHostSeconds, *this);
	M_MovePassConnection.Reset();
}

void ARTSNetStateChannel::BeginMoveBatch(const uint32 HostStampMs)
{
	// The stamp the pass made its keyframes at, which is this frame's own: see RunMovePass.
	M_BatchWriter.Begin(M_ClockEpoch, HostStampMs, M_SentBatches.GetNextBatchNumber(),
	                    ERTSNetBatchEntryKind::MovePrediction);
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
	M_Stats.MoveBytesSent += NumPayloadBytes;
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
		M_Stats.SendsHeldConnectionNotReady += BudgetResult == ERTSNetSendBudgetResult::ConnectionNotReady ? 1 : 0;
		M_Stats.SendsHeldOverBudget += BudgetResult == ERTSNetSendBudgetResult::ConnectionNotReady ? 0 : 1;
		return false;
	}
	// Hands out the number BeginBatch wrote into the header.
	M_SentBatches.NoteSent(NowSeconds, Payload.Num());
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
	M_HostClock.AddSample(Header.ClockEpoch, FRTSNetMoveBatch::GetHostSeconds(Header.HostStampMs), LocalNowSeconds);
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
	// A batch of a kind this build does not know (ERTSNetBatchEntryKind::AircraftAttitude) is passed over.
	M_AckReceiver.NoteBatchReceived(Header.BatchNumber);
	SendAck();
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
}

double ARTSNetStateChannel::PeekHostTime(const double LocalNowSeconds) const
{
	// Asked of a copy, so the clock itself stays as it is.
	FRTSHostClockEstimate ClockCopy = M_HostClock;
	return ClockCopy.GetHostTime(LocalNowSeconds);
}
