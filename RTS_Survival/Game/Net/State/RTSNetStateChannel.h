// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Info.h"
#include "RTS_Survival/Game/Net/State/RTSNetAckWindow.h"
#include "RTS_Survival/Game/Net/State/RTSNetHeartbeatSchedule.h"
#include "RTS_Survival/Game/Net/State/RTSNetHostPawnRegistry.h"
#include "RTS_Survival/Game/Net/State/RTSNetMoveBatch.h"
#include "RTS_Survival/Game/Net/State/RTSNetSendBudget.h"
#include "RTS_Survival/Game/Net/Keyframes/RTSHostClockEstimate.h"
#include "RTSNetStateChannel.generated.h"

class UNetConnection;

/** Counters of one state channel, for logs and the net smoke test. Each side fills its own half. */
struct FRTSNetStateChannelStats
{
	// ---- Host ----
	// FPlatformTime::Seconds() at the zero of the host's stamps.
	double HostClockStartSeconds = 0.0;
	int64 BytesSent = 0;
	// Frames in which a batch was due and the connection had no room, or the budget refused it.
	int64 SendsHeldConnectionNotReady = 0;
	int64 SendsHeldOverBudget = 0;
	// Frames in which the connection had no room, whether or not a batch was due.
	int64 SaturatedFrames = 0;
	int64 AcksReceived = 0;
	int64 AcksRefused = 0;

	// ---- Client ----
	int64 BatchesReceived = 0;
	int64 BatchesRefused = 0;
	int64 AcksSent = 0;
	// Acknowledgements that were due while this channel had no connection to the host yet.
	int64 AcksNotSent = 0;
};

/**
 * @brief The host's own state stream to one client of a networked match, beside the engine's replication: the
 * host sends small unreliable batches that each carry its clock stamp, the client feeds its host clock from them
 * and answers which batches arrived. One channel per joined client, spawned on the host by URTSNetMatchBootstrap
 * and replicated to that client only. Until the client's first acknowledgement the host sends heartbeats only. The host's channel also prepares the vehicle and aircraft pawns for the stream
 * (FRTSNetHostPawnRegistry). Never exists in a standalone game.
 */
UCLASS(NotBlueprintable, NotPlaceable)
class ARTSNetStateChannel : public AInfo
{
	GENERATED_BODY()

public:
	ARTSNetStateChannel();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaSeconds) override;

	/**
	 * @brief Host: gives the channel the time base its stamps count from; no batch is sent before this.
	 * @param HostClockStartSeconds FPlatformTime::Seconds() at the zero of the stamps, shared by every channel
	 * of the match.
	 * @param ClockEpoch Counts the host's time bases.
	 */
	void InitHostClock(double HostClockStartSeconds, uint8 ClockEpoch);

	/** @return Whether this is the host's instance, which sends; the client's instance receives. */
	bool GetIsHostSide() const { return bM_IsHostSide; }
	const FRTSNetStateChannelStats& GetStats() const { return M_Stats; }
	const FRTSNetSentBatchRing& GetSentBatches() const { return M_SentBatches; }
	const FRTSNetSendBudget& GetSendBudget() const { return M_SendBudget; }
	const FRTSHostClockEstimate& GetHostClock() const { return M_HostClock; }
	/**
	 * @return Host: whether an acknowledgement of this client arrived yet. Until then the client may still be
	 * starting play and reads nothing: only heartbeats go out and the engine's rate cap is left as it is.
	 */
	bool GetHasClientAnswered() const { return bM_HasClientAnswered; }
	/**
	 * @brief Client: the host time the clock would answer at a local time, without asking the clock itself.
	 * Asking the clock changes it: its first answer ends the stretch in which the best stamp so far is taken
	 * over at once, so only the code that draws with the clock may ask it. For logs and tests.
	 * @return Zero before the first stamp.
	 */
	double PeekHostTime(double LocalNowSeconds) const;
	int32 GetNumUnitPawnsSetUp() const { return M_PawnRegistry.GetNumRegistered(); }

private:
	/** One batch from the host: header, then entries. Unreliable: a batch that is lost is not sent again. */
	UFUNCTION(Client, Unreliable)
	void ClientReceiveState(const TArray<uint8>& Payload);
	void ClientReceiveState_Implementation(const TArray<uint8>& Payload);

	/** The client's answer: which batches arrived (FRTSNetAckMessage). */
	UFUNCTION(Server, Unreliable)
	void ServerAckState(const TArray<uint8>& Payload);
	void ServerAckState_Implementation(const TArray<uint8>& Payload);

	void BeginPlay_InitSendBudget();
	void BeginPlay_SetUpUnitPawns();
	/** @brief Called by the world for every actor it spawns while the host's channel lives. */
	void OnWorldActorSpawned(AActor* SpawnedActor);
	/**
	 * @brief Lifts the engine's rate cap of this client's connection far above the channel's own budget. The
	 * engine scales its cap with the host's frame rate and drops unreliable RPCs without a word once it is
	 * reached. Only once the client has answered: the burst of the join stays under the engine's own cap.
	 */
	void RaiseEngineRateCap(UNetConnection& Connection) const;
	/** @brief Starts a batch in the writer with the number the next send gets and the stamp of now. */
	void BeginBatch(ERTSNetBatchEntryKind EntryKind, double NowSeconds);
	/**
	 * @brief The one way a batch leaves the host: sends what the writer holds when the connection has room and
	 * the budget allows it, and records it as sent. Every batch, of any class, goes through here.
	 * @param SendClass What the batch counts as in the budget.
	 * @return False when it was not sent; no batch number is used then. The batch must be begun again before
	 * another try: its stamp is of the frame it was begun in, and any other batch in between takes its number.
	 */
	bool TrySendBatch(UNetConnection& Connection, ERTSNetSendClass SendClass, double NowSeconds);
	/** @brief Sends a batch without entries when the client is owed a clock stamp. */
	void SendHeartbeatIfDue(UNetConnection& Connection, double NowSeconds);
	/**
	 * @brief Called once per acknowledgement with the batches it confirmed for the first time, newest first.
	 * What was sent in a batch is confirmed here.
	 */
	void OnBatchesAcked(const FRTSNetAckedBatches& NewlyAcked, double NowSeconds);
	void SendAck();

	FRTSNetStateChannelStats M_Stats;

	// ---- Host ----
	FRTSNetSentBatchRing M_SentBatches;
	FRTSNetSendBudget M_SendBudget;
	FRTSNetMoveBatchWriter M_BatchWriter;
	FRTSNetHostPawnRegistry M_PawnRegistry;
	FDelegateHandle M_ActorSpawnedHandle;
	FRTSNetHeartbeatSchedule M_HeartbeatSchedule;
	double M_HostClockStartSeconds = 0.0;
	uint8 M_ClockEpoch = 0;
	bool bM_HasHostClock = false;
	bool bM_HasClientAnswered = false;
	bool bM_IsHostSide = false;

	// ---- Client ----
	FRTSHostClockEstimate M_HostClock;
	FRTSNetAckReceiver M_AckReceiver;
	// Kept between acknowledgements so that sending one allocates nothing.
	TArray<uint8> M_AckPayload;
};
