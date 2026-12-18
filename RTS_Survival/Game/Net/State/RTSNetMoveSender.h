// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Game/Net/Keyframes/RTSKeyframeSendDecision.h"
#include "RTS_Survival/Game/Net/State/RTSNetAckWindow.h"
#include "RTS_Survival/Game/Net/State/RTSNetMoveEntry.h"
#include "RTS_Survival/Game/Net/State/RTSNetUnitId.h"

/**
 * @brief Turns what a unit does in game time into what it does in the wall time of the host's stamps. The
 * keyframe times never pause and never scale, so a prediction must be made from wall-clock speeds: a paused
 * match has speed zero, a match at half speed half the speed. Without this a client would draw every unit on
 * to the end of its prediction while the host stands still.
 */
struct FRTSNetWallTimeRule
{
	/** @return What game speeds are multiplied with: zero while paused, else the time dilation, never negative. */
	static double GetWallSpeedScale(bool bIsPaused, double TimeDilation);

	/**
	 * @brief Scales the speeds of a state. At scale zero the unit is also stated not to turn, so a turn rate
	 * measured before the pause predicts nothing.
	 */
	static void Apply(FRTSUnitMoveState& InOutState, double WallSpeedScale);
};

/**
 * @brief What a pawn did between two reads, from where it was and where it is: stands in for a velocity the
 * pawn does not report, and tells a placement from a drive. A jump is never made into a prediction: a unit
 * that was put somewhere must not be drawn flying on at the speed of the jump.
 */
struct FRTSNetMeasuredMotion
{
	// No ground unit drives this fast: a measured speed above it is never made into a prediction.
	static constexpr double MaxGroundSpeedCmPerSecond = 5000.0;
	// Aircraft are not held to the ground speed; only a speed no aircraft flies is refused.
	static constexpr double MaxAirSpeedCmPerSecond = 30000.0;
	// A pawn that is further than this from where it was one read ago was put there when its own speed does
	// not account for the way (ground units), or when no aircraft flies that fast (aircraft).
	static constexpr double JumpCm = 500.0;
	// How much further than its own speed says a ground pawn may get in one read before it counts as a jump.
	static constexpr double ReportedSpeedSlack = 2.0;
	// A pawn that reports no speed and covered more than this faster than its kind can go was put there. A
	// shorter step at such a speed is two reads close together after a long frame, not a placement.
	static constexpr double SnapCm = 100.0;
	// Below this a read is too short to measure a speed over.
	static constexpr double MinMeasureSeconds = 0.001;

	/**
	 * @param InOutState The pawn now with the velocity it reports, in wall-clock speeds. Gets bIsTeleport for a
	 * placement, or the measured velocity when it reports none and moved.
	 * @param LastPosition Where the pawn was at the read before.
	 * @param SecondsSinceLast Wall time between the two reads, whole: a long frame is a long time to drive in.
	 * @param bIsGroundUnit False for aircraft.
	 * @param MovingSpeedCmPerSecond The send settings' speed above which a unit counts as moving.
	 */
	static void Apply(FRTSUnitMoveState& InOutState, const FVector& LastPosition, double SecondsSinceLast,
	                  bool bIsGroundUnit, double MovingSpeedCmPerSecond);
};

/** Where the movement batches of the host's pass go. The state channel in the game, a recorder in tests. */
struct IRTSNetMoveBatchSink
{
	virtual ~IRTSNetMoveBatchSink() = default;

	/**
	 * @brief Starts an empty movement batch; what an unsent batch held is gone.
	 * @param HostStampMs The stamp the batch must carry: the time of the first keyframe of each of its entries.
	 */
	virtual void BeginMoveBatch(uint32 HostStampMs) = 0;
	/** @return False when the batch has no room for the entry; the batch is as it was. */
	virtual bool TryAppendMoveEntry(const uint8* EntryBytes, int32 NumEntryBytes) = 0;
	/**
	 * @param OutBatchNumber The number the batch went out under.
	 * @return Whether the batch was handed to the transport. False: nothing of it was sent.
	 */
	virtual bool TrySendMoveBatch(uint16& OutBatchNumber) = 0;
};

/** Counters of the host's move pass since the channel started. */
struct FRTSNetMoveSendStats
{
	int64 EntriesSent = 0;
	int64 EntryBytesSent = 0;
	int64 BatchesSent = 0;
	// Passes that ended early because the transport took no batch.
	int64 PassesCutShort = 0;
	// Entries that were built for a batch the transport did not take; nothing of them was committed.
	int64 EntriesNotSent = 0;
	int64 Resends = 0;
	// Entries sent by the reason the send rule gave, so the bytes can be put down to a cause. A resend counts
	// as standing when the unit stood still at it.
	int64 SentFirst = 0;
	int64 SentTeleport = 0;
	int64 SentPosition = 0;
	int64 SentYaw = 0;
	int64 SentStopped = 0;
	int64 SentRunningOut = 0;
	int64 SentResendStanding = 0;
	int64 SentResendMoving = 0;
	int64 KeyframesSent = 0;
	// Decisions the core refused, and predictions that could not be written as an entry.
	int64 DecisionsRefused = 0;
	int64 EntriesNotWritable = 0;
	// Decisions for a unit outside the wire box: the client draws it on the box.
	int64 DecisionsOutsideWireBox = 0;
	// Reports of the client that reached a unit's record, and entries of acknowledged batches whose unit was gone.
	int64 EntriesAcked = 0;
	int64 EntriesAckedForGoneUnit = 0;
	// Acknowledged entries of a unit that was removed and added again since: its new record starts unacknowledged.
	int64 EntriesAckedForEarlierStay = 0;
	// Units the last pass did not serve: those of the batch that was refused and those it never came to.
	int32 UnitsLeftInLastPass = 0;
};

/**
 * @brief Host side, one per client: the send record of every unit that client is sent, and the pass that runs
 * the keyframe core's send rule over them once per host frame and packs what must go out into movement batches.
 * Pure: units are named by id, their states are handed in, batches go to a sink.
 *
 * Commit means sent: a decision that sends is committed on a copy of the unit's record, and the copy only
 * replaces the record once the batch with its entry was taken by the transport. When the transport refuses a
 * batch the pass ends; the units of that batch and every unit after them are as if the pass never looked at
 * them, and the next pass starts with them.
 * The units of every batch sent are kept under its number, so an acknowledged batch reaches the record of each.
 */
struct FRTSNetMoveSender
{
	// Batches whose units are remembered: as many as the channel's ring of sent batches.
	static constexpr int32 NumRememberedBatches = FRTSNetSentBatchRing::Capacity;
	// A unit whose position, yaw and velocity are what they were at its last decision, and that waits for no
	// report, is looked at this often: only a prediction that runs out can be due for it. A unit that waits
	// for a report is looked at in every pass, so its resend goes out in the frame the core's wait is over.
	static constexpr double UnchangedDecideIntervalSeconds = 0.25;

	void SetWireGrid(const FRTSWirePositionGrid& Grid) { M_Grid = Grid; }
	const FRTSWirePositionGrid& GetWireGrid() const { return M_Grid; }
	/** @brief The prediction length is cut to what an entry can carry (FRTSNetMoveEntry::MaxPredictionSeconds). */
	void SetSettings(const FRTSKeyframeSendSettings& Settings);
	const FRTSKeyframeSendSettings& GetSettings() const { return M_Settings; }

	/**
	 * @param RoundTripSeconds The round trip of the connection as far as known: the unit's first resend wait.
	 * @param FirstEpoch The epoch the unit's first prediction is stamped with. Zero for a unit the client holds
	 * no timeline of. For a unit that was held before under this id and whose timeline the client may still
	 * have: GetEpochAfter of that earlier record, or the client takes the new record's predictions for old ones.
	 * @return False for an id that names no unit or is already held.
	 */
	bool AddUnit(FRTSNetUnitId UnitId, double RoundTripSeconds, uint8 FirstEpoch = 0);
	/** @return Whether the unit was held. Entries of it in batches that are still under way are forgotten. */
	bool RemoveUnit(FRTSNetUnitId UnitId);
	/**
	 * @return The epoch a record made anew for this unit must start with so that a client that still holds the
	 * unit's timeline takes its predictions for newer: one after the record's. Zero for a unit that is not held.
	 */
	uint8 GetEpochAfter(FRTSNetUnitId UnitId) const;
	bool GetHasUnit(FRTSNetUnitId UnitId) const { return M_RowOfUnit.Contains(UnitId); }
	int32 GetNumUnits() const { return M_Rows.Num(); }

	/**
	 * @brief The unit is not sent for a while (attached to another actor): forgets what the client was sent and
	 * starts a new stay, so the first prediction after it is taken over whole.
	 */
	void ResetUnit(FRTSNetUnitId UnitId);

	/** @brief Call before the states of a frame are set: a unit without a state in a frame is not looked at. */
	void BeginFrame();
	/** @param State The unit now, in wall-clock speeds (FRTSNetWallTimeRule) and host time. */
	void SetUnitState(FRTSNetUnitId UnitId, const FRTSUnitMoveState& State);

	/**
	 * @brief Decides every unit that has a state this frame, starting where the last pass stopped, and sends the
	 * predictions that are due in as few batches as hold them.
	 * @param NowSeconds Host time of this frame: the time of the states, in whole milliseconds. It is the stamp
	 * of every batch of the pass.
	 */
	void RunPass(double NowSeconds, IRTSNetMoveBatchSink& Sink);

	/**
	 * @brief The client reported these batches. Each unit that had an entry in one of them is told, unless the
	 * batch is older than the batches remembered.
	 * @param NowSeconds Host time of the report's arrival, on the clock of the states.
	 */
	void NoteBatchesAcked(const FRTSNetAckedBatches& AckedBatches, double NowSeconds);

	const FRTSNetMoveSendStats& GetStats() const { return M_Stats; }
	/** @return The unit's record; null for a unit that is not held. For logs and tests. */
	const FRTSMoveSendRecord* FindRecord(FRTSNetUnitId UnitId) const;
	/** @return The unit the next pass starts with; an id that names no unit when there is none. */
	FRTSNetUnitId GetNextPassStartUnit() const;

private:
	struct FUnitRow
	{
		FRTSNetUnitId UnitId;
		// Counts the rows ever added: tells a unit that left and came back under the same id from its earlier stay.
		uint32 Serial = 0;
		FRTSMoveSendRecord Record;
		FRTSUnitMoveState State;
		// The state the last decision was taken on.
		FVector DecidedPosition = FVector::ZeroVector;
		FVector DecidedVelocity = FVector::ZeroVector;
		float DecidedYawDegrees = 0.f;
		double DecidedTimeSeconds = 0.0;
		bool bHasDecided = false;
		bool bHasStateThisFrame = false;
	};

	/** A decision that sends, committed on a copy of the record until its batch is taken. */
	struct FStagedEntry
	{
		int32 RowIndex = INDEX_NONE;
		FRTSMoveSendRecord Record;
		uint16 Sequence = 0;
		uint8 Epoch = 0;
		int32 NumEntryBytes = 0;
		int32 NumKeyframes = 0;
		ERTSKeyframeSendReason Reason = ERTSKeyframeSendReason::Nothing;
		bool bIsStopped = false;
	};

	struct FSentEntry
	{
		FRTSNetUnitId UnitId;
		// The row the entry was sent for; an acknowledgement is not for a later row of the same id.
		uint32 RowSerial = 0;
		uint16 Sequence = 0;
		uint8 Epoch = 0;
	};

	struct FSentBatch
	{
		TArray<FSentEntry> Entries;
		uint16 BatchNumber = 0;
		bool bIsHeld = false;
	};

	/** @return Whether the unit must be decided this frame. */
	bool GetIsDue(const FUnitRow& Row, double NowSeconds) const;
	void NoteDecided(FUnitRow& Row, double NowSeconds) const;
	void CountSent(const FStagedEntry& Staged);
	/**
	 * @brief Sends the open batch. Taken: the staged records become the units' records and the batch is
	 * remembered under its number. Refused: the staged records are dropped.
	 * @return Whether the transport took the batch.
	 */
	bool SendStagedBatch(double NowSeconds, IRTSNetMoveBatchSink& Sink);

	FRTSWirePositionGrid M_Grid;
	FRTSKeyframeSendSettings M_Settings;
	TArray<FUnitRow> M_Rows;
	TMap<FRTSNetUnitId, int32> M_RowOfUnit;
	// Kept between passes so that a pass allocates nothing once it has run a few times.
	TArray<FStagedEntry> M_Staged;
	FSentBatch M_SentBatches[NumRememberedBatches];
	FRTSNetMoveSendStats M_Stats;
	// Row the next pass starts with: the first unit the last pass did not serve.
	int32 M_NextStartRow = 0;
	uint32 M_NumRowsEverAdded = 0;
};
