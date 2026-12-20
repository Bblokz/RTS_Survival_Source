// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/NetSerialization.h"
#include "GameFramework/Info.h"
#include "RTS_Survival/Game/Net/State/RTSNetAckWindow.h"
#include "RTS_Survival/Game/Net/State/RTSNetClientSquads.h"
#include "RTS_Survival/Game/Net/State/RTSNetClientUnits.h"
#include "RTS_Survival/Game/Net/State/RTSNetClientWorld.h"
#include "RTS_Survival/Game/Net/State/RTSNetHeartbeatSchedule.h"
#include "RTS_Survival/Game/Net/State/RTSNetHostPawnRegistry.h"
#include "RTS_Survival/Game/Net/State/RTSNetHostSquads.h"
#include "RTS_Survival/Game/Net/State/RTSNetHostUnits.h"
#include "RTS_Survival/Game/Net/State/RTSNetHostWorld.h"
#include "RTS_Survival/Game/Net/State/RTSNetMoveBatch.h"
#include "RTS_Survival/Game/Net/State/RTSNetMoveSender.h"
#include "RTS_Survival/Game/Net/State/RTSNetRenderDelayRule.h"
#include "RTS_Survival/Game/Net/State/RTSNetRuntimeActorLedger.h"
#include "RTS_Survival/Game/Net/State/RTSNetSendBudget.h"
#include "RTS_Survival/Game/Net/State/RTSNetViewReport.h"
#include "RTS_Survival/Game/Net/State/RTSNetWorldRecords.h"
#include "RTS_Survival/Game/Net/Keyframes/RTSHostClockEstimate.h"
#include "RTS_Survival/Game/Net/Events/RTSNetHostEvents.h"
#include "RTS_Survival/Game/Net/Events/RTSNetClientEvents.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeEventLines.h"
#include "RTS_Survival/Game/Net/State/RTSNetBurstCopyBudget.h"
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
	// Payload bytes of the vehicle and aircraft movement batches among BytesSent; the soldiers' are counted apart.
	int64 MoveBytesSent = 0;
	// Frames in which the match stood still or ran at another speed than wall time.
	int64 PausedFrames = 0;
	int64 DilatedFrames = 0;
	// Payload bytes of the soldier movement batches among BytesSent.
	int64 SoldierMoveBytesSent = 0;
	// Roster messages sent (reliable, beside the batches) and their payload bytes; not among BytesSent.
	int64 RosterMessagesSent = 0;
	int64 RosterBytesSent = 0;
	// Frames in which a roster message was owed and not sent: no room in the budget, on the connection or
	// among the reliable bunches under way.
	int64 RosterSendsHeld = 0;
	// Frames whose movement waited so that the budget could fill up for a roster message.
	int64 MovePassesHeldForRoster = 0;
	// Requests of the client for the whole roster again: answered, and dropped for coming too soon.
	int64 RosterRequestsAnswered = 0;
	int64 RosterRequestsDropped = 0;
	// World messages sent (reliable, beside the batches: classes in use, map actors that are gone) and their
	// payload bytes; not among BytesSent. And frames in which one was owed and not sent.
	int64 WorldMessagesSent = 0;
	int64 WorldBytesSent = 0;
	int64 WorldSendsHeld = 0;
	// Frames in which movement was left unsent so that the budget grows to one world message.
	int64 MovePassesHeldForWorld = 0;
	// Client: batches and messages left unread because the host's wire values are not this build's.
	int64 MapFailures = 0;
	int64 UnknownPawnDeaths = 0;
	int64 PawnWaitTimeouts = 0;
	int64 ReceivedUnderWireMismatch = 0;

	// View reports of the client: taken, refused (a number that is none, a camera outside the world box) and
	// dropped unread because they came too soon after the last one.
	int64 ViewReportsAccepted = 0;
	int64 ViewReportsRefused = 0;
	// Reports that claimed a view higher, flatter or wider than the game's camera has, and were cut to it.
	int64 ViewReportsClamped = 0;
	int64 ViewReportsDropped = 0;

	// ---- Client ----
	int64 ViewReportsSent = 0;
	int64 BatchesReceived = 0;
	int64 BatchesRefused = 0;
	int64 AcksSent = 0;
	// Acknowledgements that were due while this channel had no connection to the host yet.
	int64 AcksNotSent = 0;
	// Movement batches that could not be read and were therefore not acknowledged.
	int64 MoveBatchesNotAcked = 0;
	// Soldier movement batches that were not acknowledged: unreadable, or with an entry for a slot the roster
	// does not hold yet.
	int64 SoldierBatchesNotAcked = 0;
	int64 RosterMessagesReceived = 0;
	int64 WorldMessagesReceived = 0;
};

/**
 * @brief The host's own state stream to one client of a networked match, beside the engine's replication: the
 * host sends small unreliable batches that each carry its clock stamp, the client feeds its host clock from them
 * and answers which batches arrived. One channel per joined client, spawned on the host by URTSNetMatchBootstrap
 * and replicated to that client only. Until the client's first acknowledgement the host sends heartbeats only.
 * The host's channel also prepares the vehicle and aircraft pawns for the stream (FRTSNetHostPawnRegistry) and,
 * after physics, sends where each of them is as predicted keyframes (FRTSNetHostUnits, FRTSNetMoveSender). The
 * client's channel moves its copies of those pawns from the keyframes before anything of the frame is drawn
 * (FRTSNetClientUnits). Never exists in a standalone game.
 * Soldiers are no actors of the network: the host's channel switches their replication off, tells the client
 * which soldier classes stand in which slots of which squad (FRTSNetHostSquads, reliable roster messages) and
 * sends their movement in batches of their own; the client's channel builds and moves a local puppet per slot
 * (FRTSNetClientSquads).
 * Beside that the host tells the client which actor classes the match uses, so the client loads them before an
 * actor of them arrives, and which actors of the map are gone (FRTSNetHostWorldRecords, reliable world
 * messages; FRTSNetClientWorld).
 */
UCLASS(NotBlueprintable, NotPlaceable)
class ARTSNetStateChannel : public AInfo, public IRTSNetMoveBatchSink
{
	GENERATED_BODY()
	friend struct FRTSResumeSession;
	friend struct FRTSResumeStream;

public:
	// Test choreography only. A guest still submits through S4 for validation and execution.
	UFUNCTION(Client, Reliable)
	void ClientSmokeIntent(const TArray<uint8>& Payload);
	ARTSNetStateChannel();

	virtual void BeginPlay() override;
	void PrepareControl();
	void InitializeStream();
	FRTSNetSendBudget& ControlBudget() { return M_SendBudget; }
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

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
	/** @return Host: what the channel's tick cost the game thread per frame, by part. */
	const FRTSNetHostCost& GetHostCost() const { return M_HostCost; }
	const FRTSNetSentBatchRing& GetSentBatches() const { return M_SentBatches; }
	const FRTSNetSendBudget& GetSendBudget() const { return M_SendBudget; }
	const FRTSHostClockEstimate& GetHostClock() const { return M_HostClock; }
	/** @return Client: how far behind the host's clock it wants to draw, from how late the batches arrive. */
	const FRTSNetRenderDelayRule& GetRenderDelayRule() const { return M_RenderDelay; }
	/**
	 * @return Host: whether an acknowledgement of this client arrived yet. Until then the client may still be
	 * starting play and reads nothing: only heartbeats go out and the engine's rate cap is left as it is.
	 */
	bool GetHasClientAnswered() const { return bM_HasClientAnswered; }
	/**
	 * @return Client: this build cannot read the host's state stream. Host: the client said so. Nothing of
	 * the state stream is sent, read or acknowledged on this channel from then on.
	 */
	bool GetHasWireMismatch() const { return bM_HasWireMismatch; }
	/**
	 * @brief Client: the host time the clock would answer at a local time, without asking the clock itself.
	 * Asking the clock changes it: its first answer ends the stretch in which the best stamp so far is taken
	 * over at once, so only the code that draws with the clock may ask it. For logs and tests.
	 * @return Zero before the first stamp.
	 */
	double PeekHostTime(double LocalNowSeconds) const;
	int32 GetNumUnitPawnsSetUp() const { return M_PawnRegistry.GetNumRegistered(); }
	const FRTSNetMoveSender& GetMoveSender() const { return M_MoveSender; }
	const FRTSNetHostUnits& GetHostUnits() const { return M_HostUnits; }
	const FRTSNetClientUnits& GetClientUnits() const { return M_ClientUnits; }
	const FRTSNetMoveSender& GetSoldierSender() const { return M_SoldierSender; }
	const FRTSNetHostSquads& GetHostSquads() const { return M_HostSquads; }
	const FRTSNetClientSquads& GetClientSquads() const { return M_ClientSquads; }
	/**
	 * @return Host: whether a view of this client is held, and whether the optimizer is given it (not with
	 * -RTSNetNoClientView). Client: whether a view was sent.
	 */
	bool GetHasClientView() const { return bM_HasClientView; }
	bool GetIsClientViewApplied() const { return bM_HasClientView && bM_AppliesClientView; }
	/** @return Host: the last report taken from the client. Client: the last one sent. */
	const FRTSNetViewReport& GetClientViewReport() const { return M_ClientViewReport; }
	/** @return Host: the view made of the last report taken; only of use while GetHasClientView. */
	const FRTSPlayerView& GetClientView() const { return M_ClientView; }
	/** @return The local time (FPlatformTime) the last report was taken (host) or sent (client). */
	double GetClientViewSeconds() const { return M_ClientViewSeconds; }
	/**
	 * @return Host: the host time of the last frame's movement pass, the time its keyframes and stamps carry;
	 * zero before the first tick with a clock.
	 */
	double GetFrameHostSeconds() const { return M_FrameHostSeconds; }
	/**
	 * @brief Host: the client is told to load this class in the background; once per class and client.
	 * @param ClassPath Path name of the class, as both sides can load it.
	 */
	void NoteClassInUse(const FString& ClassPath);
	void LearnEquippedFeedback(const UClass& BehaviourClass);
	bool QueueCoop(const TArray<uint8>& Body, const bool bSupply = false)
	{
		return bM_IsHostSide && M_HostWorldRecords.AddCoop(bSupply
			? ERTSNetWorldRecordKind::CoopSupplyBay : ERTSNetWorldRecordKind::MissionState, Body);
	}
	const FRTSNetHostWorldRecords& GetHostWorldRecords() const { return M_HostWorldRecords; }
	const FRTSNetHostPlainActors& GetHostPlainActors() const { return M_HostPlainActors; }
	const FRTSNetClientWorld& GetClientWorld() const { return M_ClientWorld; }
	const FRTSNetRuntimeActorFeed& GetRuntimeActorFeed() const { return M_RuntimeActorFeed; }

	// Only the smoke host knows the first publication stamp when the first packet was lost.
	UFUNCTION(Client, Reliable)
	void ClientFightPoseCheck(uint64 SoldierKey, uint32 DueMs, uint8 SampleId);
	void ClientFightPoseCheck_Implementation(uint64 SoldierKey, uint32 DueMs, uint8 SampleId);

	FRTSNetAddress OrderAddress(const AActor& Actor) const;
	AActor* OrderActor(FRTSNetAddress Address) const;
	FRTSNetAddress EventAddress(const AActor& Actor) const;
	/**
	 * @brief Capture the address before a roster change can give the slot to someone else.
	 * @param Event Packed data from the gameplay hook.
	 * @param Actor Optional primary address.
	 * @param Sound Source and aim for audible range.
	 * @param OwnerIndex Nonzero restricts delivery to this player.
	 */
	void CollectEvent(FRTSNetEvent Event, const AActor* Actor, const FRTSNetAudibility& Sound, uint8 OwnerIndex);
	bool FightMountsClosed() const { return M_StateSender.MountSamplingClosed(); }
	int64 FightStalledStates() const { return M_ClientEvents.StalledStates; }
	int64 FightUnresolved() const { return M_ClientEvents.Unresolved; }
	FString FightPendingDetail() const
	{
		if (bM_IsHostSide)
		{
			return FString::Printf(TEXT("assured=%d,collected=%d,pawn_wait=%d,state=%d"),
				M_EventSender.Waiting(), M_Collected.Num(), M_PawnDeaths.Num(), M_StateSender.Waiting());
		}
		return FString::Printf(TEXT("events=%d,objects=%d,%s"),
			M_ClientEvents.Pending(), M_ClientObjects.Waiting(), *M_ClientEvents.DescribePending());
	}
	int32 FightWaiting() const
	{
		return bM_IsHostSide ? M_EventSender.Waiting() + M_Collected.Num() + M_PawnDeaths.Num() + M_StateSender.Waiting()
			: M_ClientEvents.Pending() + M_ClientObjects.Waiting();
	}
	const FRTSNetEventStats& GetEventStats() const
	{
		return M_EventSender.Stats;
	}

private:
	friend class FRTSNetHostEvents;
	friend class FRTSNetReviewWorldTest;
	// Only the visual lifetime of already retired replicated pawns depends on client playback.
	struct FPawnDeathWait
	{
		TWeakObjectPtr<const AActor> Notified;
		double Deadline = 0.;
		TWeakObjectPtr<AActor> Body;
	};
	TMap<uint64, FPawnDeathWait> M_PawnDeaths;
	friend struct FRTSNetEventPlayout;
	void AnswerDeath(const FRTSNetEvent& Event, bool bPlayed);
	bool CanCollectEvents() const;
	bool HoldDyingPawn(AActor& Actor);
	void ReleaseDyingPawns();
	void CheckPawnWaits(double Now);
	UFUNCTION(Client, Reliable)
	void ClientPawnReleased(uint64 Key);
	void ClientPawnReleased_Implementation(uint64 Key);
	bool HandleStreamVerdict(uint8 Verdict);
	UFUNCTION(Server, Reliable)
	void ServerPawnDeathPlayed(uint64 PawnId, bool bPlayed);
	void ServerPawnDeathPlayed_Implementation(uint64 PawnId, bool bPlayed);

	UFUNCTION(Client, Reliable)
	void ClientResetEvents();
	void ClientResetEvents_Implementation();

	UFUNCTION(Server, Reliable)
	void ServerEventsReset();
	void ServerEventsReset_Implementation();

	friend struct FRTSNetEventPlayArgs;
	friend struct FRTSNetObjectStates;
	friend struct FRTSNetClientObjectStates;
	void CheckMapIds();
	UPROPERTY(Replicated)
	int32 M_MapCount = INDEX_NONE;
	UPROPERTY(Replicated)
	uint32 M_MapChecksum = 0;
	// UHT stores the entire owner size in uint16 for reflected bools. This channel's
	// inline batch rings exceed that limit. Keep the 0/1 flag at a small byte offset.
	UPROPERTY(Replicated)
	uint8 bM_HostEvents = 0;
	bool bM_MapMismatch = false;
	bool bM_MapReady = false;
	FRTSNetObjectFeed M_ObjectFeed;
	FRTSNetClientObjectStates M_ClientObjects;
	void BeginPlay_InitEvents();
	void TryResetEvents(UNetConnection& Connection);
	void StageCollected();
	void PrepareEventReset();
	void RunEventPasses(UNetConnection& Connection, double NowSeconds, bool bHasRoom);
	bool SendEventBatches(UNetConnection& Connection, ERTSNetPriority Priority, ERTSNetBatchEntryKind Kind);
	void PollPresentation(UNetConnection& Connection);
	bool SendPresentationStates(UNetConnection& Connection);
	bool ReadEvents(const FRTSNetBatchHeader& Header, TConstArrayView<uint8> Bytes);
	void DrawEvents(bool bReset);
	void AfterClientAnimation(UWorld* World, ELevelTick TickType, float DeltaSeconds);
	FDelegateHandle M_AfterAnimation;
	void ResolveDepartedRuntime(const FRTSNetEvent& Event, FRTSNetEventTarget& Target) const;
	FRTSNetEventTarget ResolveEvent(const FRTSNetEvent& Event, bool bLiveOnly = false) const;
	bool ReturnBlocked() const;
	void PlayEvent(const FRTSNetEvent& Event, AActor* Target, float Late, bool bEndOnly);
	FRTSNetEvent CurrentOrderQuery(FRTSNetAddress Address) const;
	AActor* ResolveSoldier(const FRTSNetEvent& Event, bool& bExpected, const struct FRTSNetDeathLedger* Ledger) const;
	FRTSNetEventSender M_EventSender;
	FRTSNetStateSender M_StateSender;
	FRTSNetEventFrame M_EventFrame;
	// On a lossy link, a P2 packet may get one budgeted copy on the next pass.
	struct FBurstCopy
	{
		TArray<uint8> Payload;
		int32 TraceBytes = 0;
		int32 StrafeBytes = 0;
	};
	// Reuse the high-water number of buffers. Only the preceding pass can be copied.
	TArray<FBurstCopy> M_BurstCopies;
	int32 M_NumBurstCopies = 0;
	double M_NextLossSample = 0;
	int64 M_LastSettled = 0;
	int64 M_LastConfirmed = 0;
	FRTSNetBurstCopyBudget M_CopyBudget;
	void SendBurstCopy(UNetConnection& Connection, double NowSeconds);
	// Poll on the host clock so fast rendering does not multiply the cost of scanning every copy.
	double M_NextPresentationPoll = 0.;
	bool bM_PresentationDue = false;
	FRTSNetEventFilter M_EventFilter;
	FRTSNetClientEvents M_ClientEvents;
	FRTSNetSmokeEventLines M_EventSmoke;
	TArray<FRTSNetEvent> M_Collected;
	uint64 M_LastEventFrame = MAX_uint64;
	uint8 M_UnknownEventBatches = 0;
	uint8 M_EventEpoch = 0;
	bool bM_HasEventEpoch = false;
	bool bM_EventsEnabled = false;
	bool bM_WaitsForEventReset = false;

	/** One batch from the host: header, then entries. Unreliable: a batch that is lost is not sent again. */
	UFUNCTION(Client, Unreliable)
	void ClientReceiveState(const TArray<uint8>& Payload);
	void ClientReceiveState_Implementation(const TArray<uint8>& Payload);

	/** The client's answer: which batches arrived (FRTSNetAckMessage). */
	UFUNCTION(Server, Unreliable)
	void ServerAckState(const TArray<uint8>& Payload);
	void ServerAckState_Implementation(const TArray<uint8>& Payload);

	/**
	 * A roster message from the host (FRTSNetRosterWire): which soldier classes stand in which slots of which
	 * squads. Reliable and in order: every message builds on the ones before it.
	 */
	UFUNCTION(Client, Reliable)
	void ClientReceiveRoster(const TArray<uint8>& Payload);
	void ClientReceiveRoster_Implementation(const TArray<uint8>& Payload);

	/**
	 * The client lost track of the squad roster (it could not read a message, or movement keeps arriving for
	 * slots it does not hold) and asks for all of it again. The host answers at most once per
	 * FRTSNetRosterResyncRule::MinAnswerIntervalSeconds, with a reset record and then the whole roster.
	 */
	UFUNCTION(Server, Reliable)
	void ServerRequestRoster();
	void ServerRequestRoster_Implementation();

	/**
	 * The client cannot read this host's state stream (ERTSNetWireVerdict) and reads none of it: the host stops
	 * sending it to this client. Sent once. The engine's own version handshake normally keeps two different
	 * builds apart before this; it is what happens when that does not.
	 */
	UFUNCTION(Server, Reliable)
	void ServerReportWireMismatch(uint8 ClientProtocolVersion, uint8 Verdict);
	void ServerReportWireMismatch_Implementation(uint8 ClientProtocolVersion, uint8 Verdict);

	/**
	 * The client's camera (FRTSNetViewReport, angles and field of view packed by FRTSNetViewRule). Unreliable:
	 * the next one replaces a lost one.
	 */
	UFUNCTION(Server, Unreliable)
	void ServerReportView(const FVector_NetQuantize& Location, int16 PackedYaw, int16 PackedPitch, uint8 FovDegrees);
	void ServerReportView_Implementation(const FVector_NetQuantize& Location, int16 PackedYaw, int16 PackedPitch,
	                                     uint8 FovDegrees);

	/**
	 * A world message from the host (FRTSNetWorldRecordWire): classes the match uses and actors of the map that
	 * are gone. Reliable; no message builds on an earlier one.
	 */
	UFUNCTION(Client, Reliable)
	void ClientReceiveWorld(const TArray<uint8>& Payload);
	void ClientReceiveWorld_Implementation(const TArray<uint8>& Payload);

	/** @brief Client: sends the local camera when FRTSNetViewRule says so. */
	void SendViewIfDue(double LocalNowSeconds);
	/**
	 * @brief Host: the height of the ground under a reported camera, by one trace; where the trace finds none
	 * (a camera beside the map) the last height found for this client, and before any was found the bottom of
	 * the world box.
	 * @return Always true: a camera without ground under it is not a reason to refuse a report.
	 */
	bool FindGroundUnderClientView(const FRTSNetViewReport& Report, double& OutGroundZ);
	/** @brief Host: takes the client's view from the optimizer again. */
	void DropClientView();
	void BeginPlay_InitClientView();
	void BeginPlay_InitSendBudget();
	void BeginPlay_SetUpUnitPawns();
	/** @brief Client: builds the wire grid from the host's values and moves the tick before the frame's drawing. */
	void BeginPlay_InitClientSide();
	FRTSNetWireSetup GetWireSetup() const;
	/**
	 * @brief Host, once per frame after physics: reads every unit pawn and sends the predictions that are due.
	 * Not before the client has answered: until then it may not be reading.
	 */
	void RunMovePass(UNetConnection& Connection, double NowSeconds);
	/**
	 * @brief Sends the roster messages the client is owed, a few per frame, when the budget, the connection
	 * and the channel's reliable bunches under way leave room. A message that is built is always sent.
	 */
	/** @return How many roster messages went out, MaxMessages at most. */
	int32 SendRosterIfDue(UNetConnection& Connection, int32 MaxMessages);
	/**
	 * @brief Runs the pass of the two move senders against the one budget: each batch is the one of the sender
	 * whose next entry waits longest and carries that sender's entry kind.
	 */
	void RunSenderPasses(UNetConnection& Connection, double NowSeconds);
	/** @brief Hands the roster the squads of the map that were destroyed since the last frame. */
	void FeedRemovedMapSquads(const UWorld& World);
	/** @brief Host: names the classes of the actors that live now and sets up the plain actors among them. */
	void BeginPlay_SetUpWorldRecords(UWorld& World);
	/** @brief Host: what the world records and the plain actor set-up make of an actor the world spawned. */
	void NoteSpawnedActorForWorldRecords(AActor* SpawnedActor);
	/** @brief Hands the world records the actors of the map that were destroyed since the last frame. */
	void FeedRemovedMapActors(const UWorld& World);
	/**
	 * @brief Host: lets the match's watch over runtime actors read what is due (once per frame, whichever
	 * channel comes first) and hands the world records what this client is owed of it.
	 */
	void FeedRuntimeActors(const UWorld& World, double NowSeconds);
	/**
	 * @brief Sends one world message when the client is owed one and the budget, the connection and the
	 * channel's reliable bunches under way leave room. A message that is built is always sent.
	 */
	/** @return Whether a world message went out. */
	bool SendWorldRecordsIfDue(UNetConnection& Connection);

	// IRTSNetMoveBatchSink: the move pass sends through the channel's one send path.
	virtual void BeginMoveBatch(uint32 HostStampMs) override;
	virtual bool TryAppendMoveEntry(const uint8* EntryBytes, int32 NumEntryBytes) override;
	virtual bool TrySendMoveBatch(uint16& OutBatchNumber) override;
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

	/** @brief Client, at begin of play: judges the host's wire values and logs once when they are not usable. */
	void BeginPlay_CheckWire();
	/** @brief The client's frame: draws from the timelines, reports its view, asks for the roster when it must. */
	void Tick_ClientSide();
	// See GetHasWireMismatch.
	bool bM_HasWireMismatch = false;
	// Client: the host was told.
	bool bM_HasReportedWireMismatch = false;

	// ---- Both: the host's wire values (FRTSNetWireSetup), sent once with the actor, before any batch ----
	UPROPERTY(Replicated)
	FVector M_WireBoxMin = FVector::ZeroVector;
	UPROPERTY(Replicated)
	FVector M_WireBoxMax = FVector::ZeroVector;
	UPROPERTY(Replicated)
	float M_WireStepXYCm = 0.f;
	UPROPERTY(Replicated)
	float M_WireStepZCm = 0.f;
	UPROPERTY(Replicated)
	uint8 M_WireProtocolVersion = 0;

	// ---- Host ----
	FRTSNetSentBatchRing M_SentBatches;
	FRTSNetSendBudget M_SendBudget;
	FRTSNetMoveBatchWriter M_BatchWriter;
	FRTSNetHostPawnRegistry M_PawnRegistry;
	FDelegateHandle M_ActorSpawnedHandle;
	FRTSNetHeartbeatSchedule M_HeartbeatSchedule;
	FRTSNetMoveSender M_MoveSender;
	FRTSNetHostUnits M_HostUnits;
	// The soldiers have a sender of their own: their ids are squad slots, and their batches another kind.
	FRTSNetMoveSender M_SoldierSender;
	FRTSNetHostSquads M_HostSquads;
	// Kept between sends so that sending a roster message allocates nothing.
	TArray<uint8> M_RosterPayload;
	FRTSNetHostWorldRecords M_HostWorldRecords;
	FRTSNetHostPlainActors M_HostPlainActors;
	TArray<uint8> M_WorldPayload;
	// How many of the match's removed map actors the world records were handed.
	int32 M_NumRemovedMapActorsFed = 0;
	// What of the match's runtime actors (expansions, mines, wrecks) this client was told.
	FRTSNetRuntimeActorFeed M_RuntimeActorFeed;
	// The last try to send world records found no room: they go before movement in the next frame.
	bool bM_WorldRecordsWereHeld = false;
	// What the entries of the running sender pass are.
	ERTSNetBatchEntryKind M_MovePassEntryKind = ERTSNetBatchEntryKind::MovePrediction;
	// Vehicles and soldiers take turns to go first when their entries wait equally long, so that neither is
	// always the one a full budget cuts short.
	bool bM_SoldiersPassFirst = false;
	FRTSNetHostCost M_HostCost;
	// The connection the running move pass sends to; only set while RunMovePass runs.
	TWeakObjectPtr<UNetConnection> M_MovePassConnection;
	double M_MovePassNowSeconds = 0.0;
	double M_FrameHostSeconds = 0.0;
	double M_HostClockStartSeconds = 0.0;
	uint8 M_ClockEpoch = 0;
	bool bM_HasHostClock = false;
	bool bM_HasClientAnswered = false;
	bool bM_ControlReady = false;
	bool bM_IsHostSide = false;

	// ---- Both sides: the client's camera as it was last sent (client) or taken (host) ----
	FRTSNetViewReport M_ClientViewReport;
	FRTSPlayerView M_ClientView;
	double M_ClientViewSeconds = 0.0;
	// Host: when a report was last read, taken or refused; the rate rule counts from it.
	double M_ClientViewReadSeconds = 0.0;
	// Host: when this client's last request for the whole roster was answered (wall clock), and how many of the
	// match's removed map squads the roster was handed.
	double M_RosterRequestAnsweredSeconds = 0.0;
	int32 M_NumRemovedMapSquadsFed = 0;
	bool bM_HasAnsweredRosterRequest = false;
	bool bM_HasReadClientView = false;
	// Host: the ground height last found under the client's camera.
	double M_ClientViewGroundZ = 0.0;
	bool bM_HasClientViewGround = false;
	// Host: the place this client's view has among the remote views of URTSPlayerViewsSubsystem; zero
	// (RTSPlayers::NeutralOwner) while it has none.
	int32 M_ClientViewPlayer = 0;
	bool bM_HasClientView = false;
	// Host: false with -RTSNetNoClientView: reports are taken and held, the optimizer is not given them.
	bool bM_AppliesClientView = true;

	// ---- Client ----
	FRTSNetClientUnits M_ClientUnits;
	FRTSNetClientSquads M_ClientSquads;
	FRTSNetClientWorld M_ClientWorld;
	bool bM_IsClientSide = false;
	FRTSHostClockEstimate M_HostClock;
	// Feeds the clock's interpolation delay; with -RTSNetFixedRenderDelay it never asks for another than the fixed one.
	FRTSNetRenderDelayRule M_RenderDelay;
	FRTSNetAckReceiver M_AckReceiver;
	// Kept between acknowledgements so that sending one allocates nothing.
	TArray<uint8> M_AckPayload;
};
