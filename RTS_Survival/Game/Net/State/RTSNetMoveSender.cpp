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
	Row.ChassisMotion = FChassisMotion();
	// What was sent before is of another stay: its acknowledgements are not for the new record.
	Row.Serial = ++M_NumRowsEverAdded;
	Row.bHasDecided = false;
	Row.bIsWaiting = false;
	Row.WaitPausedAtSeconds.Reset();
}

void FRTSNetMoveSender::BeginFrame()
{
	for (FUnitRow& Row : M_Rows)
	{
		Row.bHasStateThisFrame = false;
	}
}

void FRTSNetMoveSender::RecoverStalledMovement(const FUnitRow& Row, FRTSUnitMoveState& State,
                                                const bool bResumedContinuousMovement) const
{
	const double Elapsed = State.TimeSeconds - Row.State.TimeSeconds;
	const bool bLongFrame = Elapsed > M_Settings.MinPredictionLeadSeconds;
	if (not Row.bHasDecided || State.bIsTeleport || Elapsed <= 0.0 || (not bLongFrame && not bResumedContinuousMovement))
	{
		return;
	}

	// A capped simulation step can cover only a fraction of the wall interval at the reported speed.
	// Keep the current heading, but limit the forecast to the speed actually sustained over that interval.
	const double WallSpeed = FVector::Dist(State.Position, Row.State.Position) / Elapsed;
	const double ReportedSpeed = State.Velocity.Size();
	if (bLongFrame && ReportedSpeed > WallSpeed * FRTSNetMeasuredMotion::ReportedSpeedSlack)
	{
		State.Velocity *= WallSpeed / ReportedSpeed;
	}

	// A hitch needs an immediate correction. A normal camera change can expose a full unconsumed
	// movement tick (300 cm at 600 cm/s). Allow the timeline to blend up to the placement threshold.
	const double RestartDistanceCm = bLongFrame ? FRTSNetMeasuredMotion::SnapCm : FRTSNetMeasuredMotion::JumpCm;
	const FRTSMoveSample Forecast = Row.Record.LastSent.Evaluate(State.TimeSeconds);
	State.bIsTeleport = Forecast.bIsValid
		&& FVector::DistSquared(Forecast.Position, State.Position) > FMath::Square(RestartDistanceCm);
}

void FRTSNetMoveSender::SetUnitState(const FRTSNetUnitId UnitId, const FRTSUnitMoveState& State,
                                     const bool bRecoverStalls, const bool bResumedContinuousMovement)
{
	const int32* const RowIndex = M_RowOfUnit.Find(UnitId);
	if (RowIndex == nullptr)
	{
		return;
	}
	FUnitRow& Row = M_Rows[*RowIndex];
	FRTSUnitMoveState Filtered = State;
	if (bRecoverStalls)
	{
		RecoverStalledMovement(Row, Filtered, bResumedContinuousMovement);
	}
	FilterStandingChassisMotion(Row, Filtered);
	Row.State = Filtered;
	// The view of path points is only good during the caller's frame, and predictions are velocity only.
	Row.State.PathPointsAhead = TConstArrayView<FVector>();
	Row.bHasStateThisFrame = true;
}

bool FRTSNetMoveSender::FChassisStartRun::Update(const double RateSquared, const bool bSameDirection,
	const FRTSUnitMoveState& Previous, const FRTSUnitMoveState& Current)
{
	// Three agreeing physics steps fitted inside the idle impulses. Require 80 ms between the first
	// and last positive reads, and start over on the falling edge of a kick (section 14).
	constexpr int32 MinReads = 3;
	constexpr double MinSpanSeconds = 0.080;
	constexpr double MinRetainedRate = 0.60;
	constexpr double BounceHeightCm = 0.5;
	constexpr double MaxReadGapSeconds = 0.25;
	// Never let a sharp kick borrow a preceding run of tiny steps.
	constexpr double MaxRateJump = 3.0;
	const double StepSeconds = Current.TimeSeconds - Previous.TimeSeconds;
	if (RateSquared <= 0.0 || StepSeconds <= 0.0)
	{
		Reads = 0;
		return false;
	}
	if (Reads == 0 || not bSameDirection || StepSeconds > MaxReadGapSeconds
		|| RateSquared > PeakRateSquared * FMath::Square(MaxRateJump)
		|| RateSquared < PeakRateSquared * FMath::Square(MinRetainedRate))
	{
		Reads = 0;
		FirstReadSeconds = Current.TimeSeconds;
		StartHeightCm = Previous.Position.Z;
		PeakRateSquared = RateSquared;
		bHasBounced = false;
	}
	Reads = FMath::Min(Reads + 1, MinReads);
	PeakRateSquared = FMath::Max(PeakRateSquared, RateSquared);
	// A bump can return to its starting height before the run ends. Give it one more span to
	// settle, but allow a sustained climb to confirm even while still inside the standing envelope.
	bHasBounced |= FMath::Abs(Current.Position.Z - StartHeightCm) >= BounceHeightCm;
	const double RequiredSpan = bHasBounced ? MinSpanSeconds * 2.0 : MinSpanSeconds;
	return Reads >= MinReads && Current.TimeSeconds - FirstReadSeconds + UE_DOUBLE_SMALL_NUMBER >= RequiredSpan;
}

void FRTSNetMoveSender::CheckChassisStart(FUnitRow& Row, FRTSUnitMoveState& State) const
{
	// At 50 cm/s^2 the usual 10 cm/s threshold would hide the first 200 ms of a drive.
	constexpr double MinConfirmedSpeed = 4.0;
	constexpr double MinStartingSpeed = 1.0;
	const double MovingSpeedSquared = FMath::Square(static_cast<double>(M_Settings.MovingSpeedCmPerSecond));
	FChassisMotion& Motion = Row.ChassisMotion;
	// Subtracting successive displacements cancels the shared wire anchor and its grid rounding.
	const FVector Step = State.Position - Row.State.Position;
	const float Turn = FRotator3f::NormalizeAxis(State.YawDegrees - Row.State.YawDegrees);
	const double SpeedSquared = State.Velocity.SizeSquared2D();
	const double PreviousSpeedSquared = Motion.LastVelocity.SizeSquared2D();
	const bool bAdvancing = SpeedSquared >= FMath::Square(MinStartingSpeed)
		&& Step.X * State.Velocity.X + Step.Y * State.Velocity.Y > 0.0;
	const bool bSameDirection = State.Velocity.X * Motion.LastVelocity.X + State.Velocity.Y * Motion.LastVelocity.Y > 0.0;
	// Below the moving threshold require acceleration. Crossing it during a ramp keeps the earlier reads.
	const bool bSameDrive = bSameDirection && (SpeedSquared > MovingSpeedSquared || SpeedSquared > PreviousSpeedSquared);
	const bool bTurning = Turn * State.YawRateDegreesPerSecond > 0.f
		&& FMath::Abs(State.YawRateDegreesPerSecond) > M_Settings.StoppedYawRateDegreesPerSecond;
	const bool bSameTurn = Motion.LastYawRate * State.YawRateDegreesPerSecond > 0.f;
	const bool bDrive = Motion.Drive.Update(bAdvancing ? SpeedSquared : 0.0, bSameDrive, Row.State, State)
		&& SpeedSquared >= FMath::Square(MinConfirmedSpeed);
	const double TurnRateSquared = FMath::Square(static_cast<double>(State.YawRateDegreesPerSecond));
	const bool bSustainedTurn = Motion.Pivot.Update(bTurning ? TurnRateSquared : 0.0, bSameTurn, Row.State, State);
	if (Motion.Pivot.Reads == 1)
	{
		Motion.PivotStartYaw = Row.State.YawDegrees;
	}
	// N:210 turned 0.15 degrees during the impulse. A 3 degree/s pivot covers 0.30 in 100 ms.
	constexpr float MinPivotDegrees = 0.20f;
	const bool bPivot = bSustainedTurn
		&& FMath::Abs(FRotator3f::NormalizeAxis(State.YawDegrees - Motion.PivotStartYaw)) >= MinPivotDegrees;
	Motion.LastVelocity = State.Velocity;
	Motion.LastYawRate = State.YawRateDegreesPerSecond;
	State.bHasConfirmedChassisStart = bDrive || bPivot;
	// Keep the real pose for corrections and resends. A suspension kick is no course to extrapolate.
	if (not bDrive)
	{
		State.Velocity = FVector::ZeroVector;
	}
	if (not bPivot)
	{
		State.YawRateDegreesPerSecond = 0.f;
	}
}

void FRTSNetMoveSender::FilterStandingChassisMotion(FUnitRow& Row, FRTSUnitMoveState& State) const
{
	// HostUnits supplies a positive turn limit for tanks. Never delay a placement or an actual stop.
	if (State.bIsTeleport || not (State.MaxTurnRateDegreesPerSecond > 0.f) || not Row.Record.bIsStopped
		|| not Row.Record.bLastSentWasStanding || Row.Record.LastSent.GetIsEmpty() || State.PathPointsAhead.Num() > 0)
	{
		if (Row.ChassisMotion.Drive.Reads > 0 || Row.ChassisMotion.Pivot.Reads > 0)
		{
			Row.ChassisMotion = FChassisMotion();
		}
		return;
	}
	// CorrectFrom keeps earlier keyframes. Only the newest is the transmitted stop.
	const FRTSMoveTimeline& LastSent = Row.Record.LastSent;
	const FRTSMoveKeyframe& Anchor = LastSent.GetKeyframe(LastSent.GetNumKeyframes() - 1);
	// Allow 5 cm of ground travel plus grid rounding. Bound suspension travel by the normal correction tolerance.
	constexpr double MaxGroundRockCm = 8.0;
	constexpr float MaxRockDegrees = 2.f;
	const float Turn = FMath::Abs(FRotator3f::NormalizeAxis(State.YawDegrees - Anchor.YawDegrees));
	if (FVector::DistSquared2D(State.Position, Anchor.Position) <= FMath::Square(MaxGroundRockCm)
		&& FVector::DistSquared(State.Position, Anchor.Position) <= FMath::Square(M_Settings.PositionToleranceCm)
		&& Turn <= MaxRockDegrees
		&& not State.Velocity.ContainsNaN() && FMath::IsFinite(State.YawRateDegreesPerSecond))
	{
		CheckChassisStart(Row, State);
		return;
	}
	Row.ChassisMotion = FChassisMotion();
}

bool FRTSNetMoveSender::GetIsDue(const FUnitRow& Row, const double NowSeconds) const
{
	if (not Row.bHasStateThisFrame)
	{
		return false;
	}
	// A unit that waits for a report may be owed a resend in any frame, and one that waits for room in a
	// batch is owed its entry until it went out or is not needed any more.
	if (Row.State.bIsTeleport || not Row.bHasDecided || Row.Record.bHasUnackedPrediction || Row.bIsWaiting)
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

// The pass itself is in RTSNetMoveSender_Pass.cpp.

void FRTSNetMoveSender::CountSent(const FStagedEntry& Staged)
{
	++M_Stats.EntriesSent;
	M_Stats.EntryBytesSent += Staged.NumEntryBytes;
	M_Stats.KeyframesSent += Staged.Decision.Prediction.NumKeyframes;
	switch (Staged.Decision.Reason)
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
		M_Stats.SentResendStanding += Staged.Decision.bIsStopped ? 1 : 0;
		M_Stats.SentResendMoving += Staged.Decision.bIsStopped ? 0 : 1;
		return;
	default:
		return;
	}
}

void FRTSNetMoveSender::ReleaseBatchSlot(const uint16 BatchNumber)
{
	FSentBatch& Slot = M_SentBatches[BatchNumber % NumRememberedBatches];
	Slot.bIsHeld = false;
	Slot.Entries.Reset();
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

const FRTSMoveSendRecord* FRTSNetMoveSender::FindRecord(const FRTSNetUnitId UnitId, uint32* const OutResends) const
{
	const int32* const RowIndex = M_RowOfUnit.Find(UnitId);
	if (OutResends != nullptr)
	{
		*OutResends = RowIndex != nullptr ? M_Rows[*RowIndex].Resends : 0;
	}
	return RowIndex != nullptr ? &M_Rows[*RowIndex].Record : nullptr;
}

FRTSNetUnitId FRTSNetMoveSender::GetNextPassStartUnit() const
{
	return M_Rows.IsValidIndex(M_NextStartRow) ? M_Rows[M_NextStartRow].UnitId : FRTSNetUnitId();
}
