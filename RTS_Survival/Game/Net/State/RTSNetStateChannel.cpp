// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSNetStateChannel.h"

#include "Engine/NetConnection.h"
#include "Engine/NetDriver.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"

namespace RTSNetStateChannelPrivate
{
	// What the engine's rate cap of the connection is set to: far above the channel's budget, so that the budget
	// is the limit that counts.
	constexpr int32 EngineRateCapBytesPerSecond = 1000000;
	// Bytes the engine adds around the payload of one RPC (bunch and packet headers); an estimate, counted
	// against the budget with every batch.
	constexpr int32 AssumedRpcOverheadBytes = 16;
	// The channel has no replicated properties; the engine only has to open and close it.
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
}

void ARTSNetStateChannel::BeginPlay()
{
	Super::BeginPlay();
	const UWorld* const World = GetWorld();
	const bool bIsHostOfMatch = FRTSNetRole::GetIsNetworkedMatch(World) && not FRTSNetRole::GetIsConnectedClient(World);
	if (not bIsHostOfMatch)
	{
		// The client's instance only answers what it receives.
		SetActorTickEnabled(false);
		return;
	}
	bM_IsHostSide = true;
	BeginPlay_InitSendBudget();
	BeginPlay_SetUpUnitPawns();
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
	SendHeartbeatIfDue(*Connection, NowSeconds);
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
	// A heartbeat carries nothing that needs confirming, and no other batch is sent.
}

double ARTSNetStateChannel::PeekHostTime(const double LocalNowSeconds) const
{
	// Asked of a copy, so the clock itself stays as it is.
	FRTSHostClockEstimate ClockCopy = M_HostClock;
	return ClockCopy.GetHostTime(LocalNowSeconds);
}
