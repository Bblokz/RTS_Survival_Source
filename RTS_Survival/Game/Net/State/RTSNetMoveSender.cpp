// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSNetMoveSender.h"

double FRTSNetWallTimeRule::GetWallSpeedScale(const bool bIsPaused, const double TimeDilation)
{
	if (bIsPaused || not FMath::IsFinite(TimeDilation))
	{
		return 0.0;
	}
	return FMath::Max(TimeDilation, 0.0);
}

void FRTSNetWallTimeRule::Apply(FRTSUnitMoveState& InOutState, const double WallSpeedScale)
{
	const float Scale = static_cast<float>(WallSpeedScale);
	InOutState.Velocity *= WallSpeedScale;
	InOutState.YawRateDegreesPerSecond *= Scale;
	InOutState.PathSpeedCmPerSecond *= Scale;
	InOutState.MaxTurnRateDegreesPerSecond *= Scale;
	if (WallSpeedScale > 0.0)
	{
		return;
	}
	InOutState.bHasYawRate = true;
	InOutState.YawRateDegreesPerSecond = 0.f;
}

void FRTSNetMeasuredMotion::Apply(FRTSUnitMoveState& InOutState, const FVector& LastPosition,
                                  const double SecondsSinceLast, const bool bIsGroundUnit,
                                  const double MovingSpeedCmPerSecond)
{
	if (not (SecondsSinceLast >= MinMeasureSeconds))
	{
		return;
	}
	const FVector Moved = InOutState.Position - LastPosition;
	const double Distance = Moved.Size();
	const double MeasuredSpeed = Distance / SecondsSinceLast;
	const double ReportedSpeed = InOutState.Velocity.Size();
	const double MaxSpeed = bIsGroundUnit ? MaxGroundSpeedCmPerSecond : MaxAirSpeedCmPerSecond;
	const bool bIsUnexplainedJump = bIsGroundUnit
		                                ? Distance > ReportedSpeed * SecondsSinceLast * ReportedSpeedSlack
		                                : MeasuredSpeed > MaxSpeed;
	if (Distance > JumpCm && bIsUnexplainedJump)
	{
		InOutState.bIsTeleport = true;
		return;
	}
	if (ReportedSpeed > MovingSpeedCmPerSecond || MeasuredSpeed <= MovingSpeedCmPerSecond)
	{
		return;
	}
	// The pawn reports no speed and moved: the speed is measured, unless no unit of its kind is that fast.
	if (MeasuredSpeed <= MaxSpeed)
	{
		InOutState.Velocity = Moved / SecondsSinceLast;
		return;
	}
	// Too fast to be a drive. A step that is too short to be a placement (two reads that came close together
	// after a long frame) is left to the position rule; anything longer was put there.
	InOutState.bIsTeleport = Distance > SnapCm;
}

void FRTSNetMoveSender::SetSettings(const FRTSKeyframeSendSettings& Settings)
{
	M_Settings = Settings;
	M_Settings.MaxPredictionSeconds = FMath::Min(M_Settings.MaxPredictionSeconds, FRTSNetMoveEntry::MaxPredictionSeconds);
}

bool FRTSNetMoveSender::AddUnit(const FRTSNetUnitId UnitId, const double RoundTripSeconds, const uint8 FirstEpoch)
{
	if (not UnitId.GetIsValid() || M_RowOfUnit.Contains(UnitId))
	{
		return false;
	}
	FUnitRow& Row = M_Rows.AddDefaulted_GetRef();
	Row.UnitId = UnitId;
	Row.Serial = ++M_NumRowsEverAdded;
	Row.Record.RoundTripSeconds = FMath::IsFinite(RoundTripSeconds) ? FMath::Max(RoundTripSeconds, 0.0) : 0.0;
	Row.Record.Epoch = FirstEpoch;
	M_RowOfUnit.Add(UnitId, M_Rows.Num() - 1);
	return true;
}

bool FRTSNetMoveSender::RemoveUnit(const FRTSNetUnitId UnitId)
{
	int32 RowIndex = INDEX_NONE;
	if (not M_RowOfUnit.RemoveAndCopyValue(UnitId, RowIndex))
	{
		return false;
	}
	const int32 LastIndex = M_Rows.Num() - 1;
	if (RowIndex != LastIndex)
	{
		// The last row takes the place of the removed one.
		M_RowOfUnit.Add(M_Rows[LastIndex].UnitId, RowIndex);
	}
	M_Rows.RemoveAtSwap(RowIndex, 1, EAllowShrinking::No);
	if (M_NextStartRow >= M_Rows.Num())
	{
		M_NextStartRow = 0;
	}
	return true;
}

uint8 FRTSNetMoveSender::GetEpochAfter(const FRTSNetUnitId UnitId) const
{
	const int32* const RowIndex = M_RowOfUnit.Find(UnitId);
	return RowIndex != nullptr ? static_cast<uint8>(M_Rows[*RowIndex].Record.Epoch + 1) : 0;
}

void FRTSNetMoveSender::ResetUnit(const FRTSNetUnitId UnitId)
{
	const int32* const RowIndex = M_RowOfUnit.Find(UnitId);
	if (RowIndex == nullptr)
	{
		return;
	}
	FUnitRow& Row = M_Rows[*RowIndex];
	Row.Record.Reset();
	// What was sent before is of another stay: its acknowledgements are not for the new record.
	Row.Serial = ++M_NumRowsEverAdded;
	Row.bHasDecided = false;
}

void FRTSNetMoveSender::BeginFrame()
{
	for (FUnitRow& Row : M_Rows)
	{
		Row.bHasStateThisFrame = false;
	}
}

void FRTSNetMoveSender::SetUnitState(const FRTSNetUnitId UnitId, const FRTSUnitMoveState& State)
{
	const int32* const RowIndex = M_RowOfUnit.Find(UnitId);
	if (RowIndex == nullptr)
	{
		return;
	}
	FUnitRow& Row = M_Rows[*RowIndex];
	Row.State = State;
	// The view of path points is only good during the caller's frame, and predictions are velocity only.
	Row.State.PathPointsAhead = TConstArrayView<FVector>();
	Row.bHasStateThisFrame = true;
}

bool FRTSNetMoveSender::GetIsDue(const FUnitRow& Row, const double NowSeconds) const
{
	if (not Row.bHasStateThisFrame)
	{
		return false;
	}
	// A unit that waits for a report may be owed a resend in any frame.
	if (not Row.bHasDecided || Row.Record.bHasUnackedPrediction)
	{
		return true;
	}
	const bool bIsUnchanged = Row.State.Position == Row.DecidedPosition && Row.State.Velocity == Row.DecidedVelocity
		&& Row.State.YawDegrees == Row.DecidedYawDegrees;
	return not bIsUnchanged || NowSeconds - Row.DecidedTimeSeconds >= UnchangedDecideIntervalSeconds;
}

void FRTSNetMoveSender::NoteDecided(FUnitRow& Row, const double NowSeconds) const
{
	Row.DecidedPosition = Row.State.Position;
	Row.DecidedVelocity = Row.State.Velocity;
	Row.DecidedYawDegrees = Row.State.YawDegrees;
	Row.DecidedTimeSeconds = NowSeconds;
	Row.bHasDecided = true;
}

void FRTSNetMoveSender::RunPass(const double NowSeconds, IRTSNetMoveBatchSink& Sink)
{
	M_Staged.Reset();
	M_Stats.UnitsLeftInLastPass = 0;
	const int32 NumRows = M_Rows.Num();
	if (NumRows == 0)
	{
		return;
	}
	const int32 StartRow = M_NextStartRow % NumRows;
	// The first keyframe of an entry has no time of its own on the wire: it is this stamp.
	const uint32 StampMs = FRTSKeyframeWire::PackTime(NowSeconds);
	uint8 EntryBytes[FRTSNetMoveEntry::MaxEntryBytes];
	for (int32 Step = 0; Step < NumRows; ++Step)
	{
		const int32 RowIndex = (StartRow + Step) % NumRows;
		FUnitRow& Row = M_Rows[RowIndex];
		if (not GetIsDue(Row, NowSeconds))
		{
			continue;
		}
		const FRTSKeyframeSendDecision Decision = FRTSKeyframeSendRules::Decide(Row.Record, Row.State, M_Settings, M_Grid);
		if (Decision.GetWasRefused())
		{
			++M_Stats.DecisionsRefused;
			continue;
		}
		M_Stats.DecisionsOutsideWireBox += Decision.bIsOutsideWireBox ? 1 : 0;
		if (not Decision.GetShouldSend())
		{
			// Nothing goes out, so there is nothing the transport could refuse: the decision counts at once.
			FRTSKeyframeSendRules::Commit(Row.Record, Decision, M_Grid);
			NoteDecided(Row, NowSeconds);
			continue;
		}
		FStagedEntry Staged;
		Staged.RowIndex = RowIndex;
		Staged.Record = Row.Record;
		Staged.Reason = Decision.Reason;
		Staged.bIsStopped = Decision.bIsStopped;
		const FRTSMovePrediction Prediction = FRTSKeyframeSendRules::Commit(Staged.Record, Decision, M_Grid);
		Staged.Sequence = Prediction.Sequence;
		Staged.Epoch = Prediction.Epoch;
		Staged.NumKeyframes = Prediction.NumKeyframes;
		Staged.NumEntryBytes = FRTSNetMoveEntry::Write(Row.UnitId, Prediction, M_Grid, StampMs, EntryBytes);
		if (Staged.NumEntryBytes <= 0)
		{
			// No wire grid, a state of another time than this pass or a prediction longer than an entry can
			// say: nothing was committed, the unit is asked again next frame.
			++M_Stats.EntriesNotWritable;
			continue;
		}
		if (M_Staged.Num() == 0)
		{
			Sink.BeginMoveBatch(StampMs);
		}
		if (not Sink.TryAppendMoveEntry(EntryBytes, Staged.NumEntryBytes))
		{
			// The batch is full: it goes out and this entry opens the next one.
			const int32 NumInRefusedBatch = M_Staged.Num();
			if (not SendStagedBatch(NowSeconds, Sink))
			{
				M_Stats.UnitsLeftInLastPass = NumInRefusedBatch + NumRows - Step;
				return;
			}
			Sink.BeginMoveBatch(StampMs);
			if (not Sink.TryAppendMoveEntry(EntryBytes, Staged.NumEntryBytes))
			{
				// An entry that does not fit an empty batch can never be sent.
				++M_Stats.EntriesNotWritable;
				continue;
			}
		}
		M_Staged.Add(MoveTemp(Staged));
	}
	const int32 NumInLastBatch = M_Staged.Num();
	if (not SendStagedBatch(NowSeconds, Sink))
	{
		M_Stats.UnitsLeftInLastPass = NumInLastBatch;
		return;
	}
	// Everybody was served: the next pass may start where this one did.
	M_NextStartRow = StartRow;
}

bool FRTSNetMoveSender::SendStagedBatch(const double NowSeconds, IRTSNetMoveBatchSink& Sink)
{
	if (M_Staged.Num() == 0)
	{
		return true;
	}
	uint16 BatchNumber = 0;
	if (not Sink.TrySendMoveBatch(BatchNumber))
	{
		// Nothing was sent, so nothing is committed: the next pass starts with the first unit of this batch.
		M_NextStartRow = M_Staged[0].RowIndex;
		++M_Stats.PassesCutShort;
		M_Stats.EntriesNotSent += M_Staged.Num();
		M_Staged.Reset();
		return false;
	}
	FSentBatch& SentBatch = M_SentBatches[BatchNumber % NumRememberedBatches];
	SentBatch.BatchNumber = BatchNumber;
	SentBatch.bIsHeld = true;
	SentBatch.Entries.Reset();
	for (FStagedEntry& Staged : M_Staged)
	{
		FUnitRow& Row = M_Rows[Staged.RowIndex];
		Row.Record = Staged.Record;
		NoteDecided(Row, NowSeconds);
		FSentEntry& SentEntry = SentBatch.Entries.AddDefaulted_GetRef();
		SentEntry.UnitId = Row.UnitId;
		SentEntry.RowSerial = Row.Serial;
		SentEntry.Sequence = Staged.Sequence;
		SentEntry.Epoch = Staged.Epoch;
		CountSent(Staged);
	}
	++M_Stats.BatchesSent;
	M_Staged.Reset();
	return true;
}

void FRTSNetMoveSender::CountSent(const FStagedEntry& Staged)
{
	++M_Stats.EntriesSent;
	M_Stats.EntryBytesSent += Staged.NumEntryBytes;
	M_Stats.KeyframesSent += Staged.NumKeyframes;
	switch (Staged.Reason)
	{
	case ERTSKeyframeSendReason::NoPredictionSent:
		++M_Stats.SentFirst;
		return;
	case ERTSKeyframeSendReason::Teleport:
		++M_Stats.SentTeleport;
		return;
	case ERTSKeyframeSendReason::PositionOutOfTolerance:
		++M_Stats.SentPosition;
		return;
	case ERTSKeyframeSendReason::YawOutOfTolerance:
		++M_Stats.SentYaw;
		return;
	case ERTSKeyframeSendReason::StoppedBeforePredictionEnd:
		++M_Stats.SentStopped;
		return;
	case ERTSKeyframeSendReason::PredictionRunningOut:
		++M_Stats.SentRunningOut;
		return;
	case ERTSKeyframeSendReason::ResendUnacked:
		++M_Stats.Resends;
		M_Stats.SentResendStanding += Staged.bIsStopped ? 1 : 0;
		M_Stats.SentResendMoving += Staged.bIsStopped ? 0 : 1;
		return;
	default:
		return;
	}
}

void FRTSNetMoveSender::NoteBatchesAcked(const FRTSNetAckedBatches& AckedBatches, const double NowSeconds)
{
	const int32 NumAcked = FMath::Clamp(AckedBatches.Num, 0, FRTSNetAckedBatches::MaxBatches);
	for (int32 Index = 0; Index < NumAcked; ++Index)
	{
		const uint16 BatchNumber = AckedBatches.BatchNumbers[Index];
		FSentBatch& SentBatch = M_SentBatches[BatchNumber % NumRememberedBatches];
		// Another number in the slot: a heartbeat, or a movement batch so old that a newer one took its place.
		if (not SentBatch.bIsHeld || SentBatch.BatchNumber != BatchNumber)
		{
			continue;
		}
		for (const FSentEntry& SentEntry : SentBatch.Entries)
		{
			const int32* const RowIndex = M_RowOfUnit.Find(SentEntry.UnitId);
			if (RowIndex == nullptr)
			{
				++M_Stats.EntriesAckedForGoneUnit;
				continue;
			}
			if (M_Rows[*RowIndex].Serial != SentEntry.RowSerial)
			{
				// The record's sequence numbers started anew: this number may name a keyframe it never sent.
				++M_Stats.EntriesAckedForEarlierStay;
				continue;
			}
			FRTSKeyframeSendRules::NoteAck(M_Rows[*RowIndex].Record, SentEntry.Epoch, SentEntry.Sequence, NowSeconds);
			++M_Stats.EntriesAcked;
		}
		// A batch is reported once.
		SentBatch.bIsHeld = false;
		SentBatch.Entries.Reset();
	}
}

const FRTSMoveSendRecord* FRTSNetMoveSender::FindRecord(const FRTSNetUnitId UnitId) const
{
	const int32* const RowIndex = M_RowOfUnit.Find(UnitId);
	return RowIndex != nullptr ? &M_Rows[*RowIndex].Record : nullptr;
}

FRTSNetUnitId FRTSNetMoveSender::GetNextPassStartUnit() const
{
	return M_Rows.IsValidIndex(M_NextStartRow) ? M_Rows[M_NextStartRow].UnitId : FRTSNetUnitId();
}
