// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSKeyframeSendDecision.h"

namespace RTSKeyframeSendDecisionPrivate
{
	bool GetIsFiniteVector(const FVector& Vector)
	{
		return FMath::IsFinite(Vector.X) && FMath::IsFinite(Vector.Y) && FMath::IsFinite(Vector.Z);
	}

	/** The path points are not checked here: a point that is not finite ends the path where it is met. */
	bool GetIsFiniteState(const FRTSUnitMoveState& Actual)
	{
		return FMath::IsFinite(Actual.TimeSeconds)
			&& GetIsFiniteVector(Actual.Position)
			&& GetIsFiniteVector(Actual.Velocity)
			&& FMath::IsFinite(Actual.YawDegrees)
			&& FMath::IsFinite(Actual.YawRateDegreesPerSecond)
			&& FMath::IsFinite(Actual.PathSpeedCmPerSecond)
			&& FMath::IsFinite(Actual.MaxTurnRateDegreesPerSecond);
	}

	/**
	 * @brief Measures the turn rate since the last decision taken into the record. No measurement across a
	 * teleport (the yaw jumped with the unit) or when that decision is too close or too long ago.
	 */
	void MeasureYawRate(const FRTSMoveSendRecord& Record, const FRTSUnitMoveState& Actual,
	                    const FRTSKeyframeSendSettings& Settings, FRTSKeyframeSendDecision& InOutDecision)
	{
		if (not Record.bHasObservedYaw || Actual.bIsTeleport)
		{
			return;
		}
		const double Elapsed = Actual.TimeSeconds - Record.ObservedYawTimeSeconds;
		if (Elapsed < Settings.MinYawRateMeasureSeconds || Elapsed > Settings.MaxYawRateMeasureSeconds)
		{
			return;
		}
		const float Turned = FRotator3f::NormalizeAxis(Actual.YawDegrees - Record.ObservedYawDegrees);
		InOutDecision.MeasuredYawRateDegreesPerSecond = static_cast<float>(static_cast<double>(Turned) / Elapsed);
		InOutDecision.bHasMeasuredYawRate = true;
	}

	/** @return Whether this decision's measured turn rate and the one before it are the same turn. */
	bool GetMeasuredYawRatesAgree(const FRTSMoveSendRecord& Record, const FRTSKeyframeSendSettings& Settings,
	                              const FRTSKeyframeSendDecision& Decision)
	{
		if (not Decision.bHasMeasuredYawRate || not Record.bHasMeasuredYawRate)
		{
			return false;
		}
		const float Now = Decision.MeasuredYawRateDegreesPerSecond;
		const float Before = Record.MeasuredYawRateDegreesPerSecond;
		const float Allowed = FMath::Max(Settings.YawRateAgreementDegreesPerSecond,
		                                 Settings.YawRateAgreementFraction * FMath::Max(FMath::Abs(Now), FMath::Abs(Before)));
		return FMath::Abs(Now - Before) <= Allowed;
	}

	/**
	 * @brief The turn rate to work with: the caller's. Without one: the rate of the prediction while the unit
	 * follows it within the yaw tolerance; off it, the measured rate once two measurements in a row agree, zero
	 * until then. Never faster than the unit's turn rate when that is known.
	 */
	float GetYawRate(const FRTSMoveSendRecord& Record, const FRTSUnitMoveState& Actual,
	                 const FRTSKeyframeSendSettings& Settings, const FRTSMoveSample& ClientSample,
	                 const FRTSKeyframeSendDecision& Decision)
	{
		if (Actual.bHasYawRate)
		{
			return Actual.YawRateDegreesPerSecond;
		}
		if (not ClientSample.bIsValid || Actual.bIsTeleport)
		{
			return 0.f;
		}
		float YawRate = 0.f;
		if (Decision.YawErrorDegrees <= Settings.YawToleranceDegrees)
		{
			YawRate = ClientSample.YawRateDegreesPerSecond;
		}
		else if (GetMeasuredYawRatesAgree(Record, Settings, Decision))
		{
			YawRate = Decision.MeasuredYawRateDegreesPerSecond;
		}
		const float MaxTurnRate = Actual.MaxTurnRateDegreesPerSecond;
		return MaxTurnRate > 0.f ? FMath::Clamp(YawRate, -MaxTurnRate, MaxTurnRate) : YawRate;
	}

	/** Standing still is entered below the stopped limits and left above the moving limits. */
	bool GetIsStandingStill(const bool bWasStopped, const FRTSUnitMoveState& Actual,
	                        const FRTSKeyframeSendSettings& Settings, const float YawRate)
	{
		const double Speed = Actual.Velocity.Size();
		const float TurnSpeed = FMath::Abs(YawRate);
		if (bWasStopped)
		{
			return Speed <= static_cast<double>(Settings.MovingSpeedCmPerSecond)
				&& TurnSpeed <= Settings.MovingYawRateDegreesPerSecond;
		}
		return Speed <= static_cast<double>(Settings.StoppedSpeedCmPerSecond)
			&& TurnSpeed <= Settings.StoppedYawRateDegreesPerSecond;
	}

	/** @return Whether the client's unit would move or turn away from a unit that stands still. */
	bool GetPredictionLeavesStoppedUnit(const FRTSMoveTimeline& LastSent, const FVector& PositionOnWire,
	                                    const float YawDegrees, const float PositionToleranceCm,
	                                    const float YawToleranceDegrees)
	{
		const FRTSMoveKeyframe& PredictionEnd = LastSent.GetKeyframe(LastSent.GetNumKeyframes() - 1);
		const double EndDistance = FVector::Dist(PredictionEnd.Position, PositionOnWire);
		const float EndYawError = FMath::Abs(FRotator3f::NormalizeAxis(YawDegrees - PredictionEnd.YawDegrees));
		return EndDistance > static_cast<double>(PositionToleranceCm) || EndYawError > YawToleranceDegrees;
	}

	/** The prediction for the unit as it goes out: built, then fitted to the wire box. */
	FRTSMovePrediction BuildWirePrediction(const FRTSUnitMoveState& Actual, const FRTSKeyframeSendSettings& Settings,
	                                       const FRTSWirePositionGrid& Grid, const bool bIsStopped,
	                                       const float YawRate)
	{
		FRTSMovePrediction Prediction = FRTSKeyframeSendRules::BuildPrediction(Actual, Settings, bIsStopped, YawRate);
		FRTSKeyframeSendRules::FitPredictionToWireBox(Prediction, Grid);
		return Prediction;
	}

	/**
	 * @brief A moving unit the client draws within tolerance: is its prediction about to end, and would a new one
	 * reach further? Builds the new prediction only when the first is true.
	 */
	bool GetNeedsLongerPrediction(const FRTSMoveSendRecord& Record, const FRTSUnitMoveState& Actual,
	                              const FRTSKeyframeSendSettings& Settings, const FRTSWirePositionGrid& Grid,
	                              const float YawRate, FRTSMovePrediction& OutPrediction)
	{
		const double SecondsLeft = Record.LastSent.GetLastTime() - Actual.TimeSeconds;
		if (SecondsLeft >= Settings.MinPredictionLeadSeconds)
		{
			return false;
		}
		OutPrediction = BuildWirePrediction(Actual, Settings, Grid, false, YawRate);
		const double SecondsGained = OutPrediction.GetEndTime() - Record.LastSent.GetLastTime();
		return SecondsGained >= Settings.MinPredictionExtensionSeconds;
	}

	/** @return The wait before a prediction counts as lost: the setting, or longer on a slow line. */
	double GetResendWait(const FRTSMoveSendRecord& Record, const double ResendAfterSeconds)
	{
		return FMath::Max(ResendAfterSeconds, Record.RoundTripSeconds * FRTSKeyframeSendRules::ResendRoundTripFactor);
	}

	/** @return Whether a prediction has gone unreported for so long that the state now should go out again. */
	bool GetNeedsResend(const FRTSMoveSendRecord& Record, const FRTSUnitMoveState& Actual,
	                    const FRTSKeyframeSendSettings& Settings)
	{
		if (not (Settings.ResendAfterSeconds > 0.0) || not Record.bHasUnackedPrediction)
		{
			return false;
		}
		const double Wait = FMath::Max(Record.ResendWaitSeconds, GetResendWait(Record, Settings.ResendAfterSeconds));
		return Actual.TimeSeconds - Record.OldestUnackedSendTimeSeconds >= Wait;
	}

	/**
	 * @brief The rules of Decide that compare the unit with what the client draws, in their order. Fills the
	 * decision's prediction only for a prediction that is running out, where it had to be built to decide.
	 */
	ERTSKeyframeSendReason ChooseCorrectionReason(const FRTSMoveSendRecord& Record, const FRTSUnitMoveState& Actual,
	                                              const FRTSKeyframeSendSettings& Settings,
	                                              const FRTSWirePositionGrid& Grid, const FVector& PositionOnWire,
	                                              FRTSKeyframeSendDecision& InOutDecision)
	{
		// A standing unit whose client holds a standing position gets the wider tolerance: see the setting.
		const bool bHoldsStandingPosition = InOutDecision.bIsStopped && Record.bLastSentWasStanding;
		const float PositionTolerance = bHoldsStandingPosition
			                                ? Settings.StandingPositionToleranceCm
			                                : Settings.PositionToleranceCm;
		if (InOutDecision.PositionErrorCm > PositionTolerance)
		{
			return ERTSKeyframeSendReason::PositionOutOfTolerance;
		}
		if (InOutDecision.YawErrorDegrees > Settings.YawToleranceDegrees)
		{
			return ERTSKeyframeSendReason::YawOutOfTolerance;
		}
		if (InOutDecision.bIsStopped)
		{
			const bool bPredictionMovesOn = GetPredictionLeavesStoppedUnit(
				Record.LastSent, PositionOnWire, Actual.YawDegrees, PositionTolerance, Settings.YawToleranceDegrees);
			return bPredictionMovesOn
				       ? ERTSKeyframeSendReason::StoppedBeforePredictionEnd
				       : ERTSKeyframeSendReason::Nothing;
		}
		const bool bNeedsLonger = GetNeedsLongerPrediction(Record, Actual, Settings, Grid,
		                                                   InOutDecision.YawRateDegreesPerSecond,
		                                                   InOutDecision.Prediction);
		return bNeedsLonger ? ERTSKeyframeSendReason::PredictionRunningOut : ERTSKeyframeSendReason::Nothing;
	}

	/** The rules of Decide for a state that is usable, in their order. */
	ERTSKeyframeSendReason ChooseReason(const FRTSMoveSendRecord& Record, const FRTSUnitMoveState& Actual,
	                                    const FRTSKeyframeSendSettings& Settings, const FRTSWirePositionGrid& Grid,
	                                    const bool bClientHoldsPrediction, const FVector& PositionOnWire,
	                                    FRTSKeyframeSendDecision& InOutDecision)
	{
		if (Actual.bIsTeleport)
		{
			return ERTSKeyframeSendReason::Teleport;
		}
		if (not bClientHoldsPrediction)
		{
			return ERTSKeyframeSendReason::NoPredictionSent;
		}
		const ERTSKeyframeSendReason Reason = ChooseCorrectionReason(Record, Actual, Settings, Grid, PositionOnWire,
		                                                             InOutDecision);
		const bool bResends = Reason == ERTSKeyframeSendReason::Nothing && GetNeedsResend(Record, Actual, Settings);
		return bResends ? ERTSKeyframeSendReason::ResendUnacked : Reason;
	}

	/** Notes in the record that a prediction went out at SendTime and waits for the receiver's report. */
	void NoteSent(FRTSMoveSendRecord& Record, const FRTSKeyframeSendDecision& Decision, const double SendTime)
	{
		const double Wait = GetResendWait(Record, Decision.ResendAfterSeconds);
		if (Decision.Reason == ERTSKeyframeSendReason::ResendUnacked)
		{
			// Still nothing heard: wait longer before the next one, so a dead line is not flooded.
			Record.ResendWaitSeconds = FMath::Min(
				FMath::Max(Record.ResendWaitSeconds, Wait) * FRTSKeyframeSendRules::ResendBackoffFactor,
				FRTSKeyframeSendRules::MaxResendWaitSeconds);
			Record.OldestUnackedSendTimeSeconds = SendTime;
		}
		else if (not Record.bHasUnackedPrediction || Decision.Reason == ERTSKeyframeSendReason::Teleport)
		{
			Record.OldestUnackedSendTimeSeconds = SendTime;
			Record.ResendWaitSeconds = Wait;
		}
		Record.bHasUnackedPrediction = true;
		Record.bHasSentPrediction = true;
		Record.LastSentSequence = Record.NextSequence;
		Record.LastSendTimeSeconds = SendTime;
	}
}

void FRTSMoveSendRecord::Reset()
{
	const uint16 KeptSequence = NextSequence;
	const uint8 NextEpoch = static_cast<uint8>(Epoch + 1);
	const double KeptRoundTrip = RoundTripSeconds;
	*this = FRTSMoveSendRecord();
	NextSequence = KeptSequence;
	Epoch = NextEpoch;
	RoundTripSeconds = KeptRoundTrip;
}

bool FRTSKeyframeSendDecision::GetShouldSend() const
{
	return Reason != ERTSKeyframeSendReason::Nothing && not GetWasRefused();
}

bool FRTSKeyframeSendDecision::GetWasRefused() const
{
	return Reason == ERTSKeyframeSendReason::RefusedStateNotFinite
		|| Reason == ERTSKeyframeSendReason::RefusedTimeOutOfRange;
}

FRTSKeyframeSendDecision FRTSKeyframeSendRules::Decide(const FRTSMoveSendRecord& Record,
                                                       const FRTSUnitMoveState& Actual,
                                                       const FRTSKeyframeSendSettings& Settings,
                                                       const FRTSWirePositionGrid& Grid)
{
	using namespace RTSKeyframeSendDecisionPrivate;
	FRTSKeyframeSendDecision Decision;
	Decision.bIsStopped = Record.bIsStopped;
	if (not GetIsFiniteState(Actual))
	{
		Decision.Reason = ERTSKeyframeSendReason::RefusedStateNotFinite;
		return Decision;
	}
	if (Actual.TimeSeconds < 0.0 || Actual.TimeSeconds > FRTSKeyframeWire::MaxTimeSeconds)
	{
		Decision.Reason = ERTSKeyframeSendReason::RefusedTimeOutOfRange;
		return Decision;
	}
	Decision.TimeSeconds = Actual.TimeSeconds;
	Decision.YawDegrees = Actual.YawDegrees;
	Decision.ResendAfterSeconds = Settings.ResendAfterSeconds;
	// The client can only hold a position inside the wire box, so that is what its position is compared with.
	const FVector PositionOnWire = Grid.ClampToBox(Actual.Position, Decision.bIsOutsideWireBox);
	Decision.OutsideWireBoxCm = static_cast<float>(FVector::Dist(PositionOnWire, Actual.Position));
	MeasureYawRate(Record, Actual, Settings, Decision);
	const FRTSMoveSample ClientSample = Record.LastSent.Evaluate(Actual.TimeSeconds);
	if (ClientSample.bIsValid)
	{
		Decision.PositionErrorCm = static_cast<float>(FVector::Dist(ClientSample.Position, PositionOnWire));
		Decision.YawErrorDegrees = FMath::Abs(
			FRotator3f::NormalizeAxis(Actual.YawDegrees - ClientSample.YawDegrees));
	}
	const float YawRate = GetYawRate(Record, Actual, Settings, ClientSample, Decision);
	Decision.YawRateDegreesPerSecond = YawRate;
	Decision.bIsStopped = not Actual.bHasConfirmedChassisStart
		&& GetIsStandingStill(Record.bIsStopped, Actual, Settings, YawRate);
	Decision.Reason = ChooseReason(Record, Actual, Settings, Grid, ClientSample.bIsValid, PositionOnWire, Decision);
	if (not Decision.GetShouldSend())
	{
		Decision.Prediction = FRTSMovePrediction();
		return Decision;
	}
	if (Decision.Reason != ERTSKeyframeSendReason::PredictionRunningOut)
	{
		Decision.Prediction = BuildWirePrediction(Actual, Settings, Grid, Decision.bIsStopped, YawRate);
	}
	Decision.Prediction.bIsTeleport = Decision.Reason == ERTSKeyframeSendReason::Teleport
		|| Decision.Reason == ERTSKeyframeSendReason::NoPredictionSent;
	return Decision;
}

FRTSMovePrediction FRTSKeyframeSendRules::Commit(FRTSMoveSendRecord& Record,
                                                 const FRTSKeyframeSendDecision& Decision,
                                                 const FRTSWirePositionGrid& Grid, FRTSKeyframePackReport* OutReport)
{
	const FRTSMovePrediction WirePrediction = PrepareWirePrediction(Record, Decision, Grid, OutReport);
	CommitPrepared(Record, Decision, WirePrediction);
	return WirePrediction;
}

FRTSMovePrediction FRTSKeyframeSendRules::PrepareWirePrediction(const FRTSMoveSendRecord& Record,
	const FRTSKeyframeSendDecision& Decision, const FRTSWirePositionGrid& Grid, FRTSKeyframePackReport* OutReport)
{
	if (not Decision.GetShouldSend() || Decision.Prediction.GetIsEmpty())
	{
		return FRTSMovePrediction();
	}
	FRTSMovePrediction WirePrediction = FRTSKeyframeWire::RoundTripPrediction(Decision.Prediction, Grid, OutReport);
	WirePrediction.Sequence = Record.NextSequence;
	// A teleport starts a new stay even if this packet is lost and a later one arrives first.
	WirePrediction.Epoch = Decision.Reason == ERTSKeyframeSendReason::Teleport
		? static_cast<uint8>(Record.Epoch + 1) : Record.Epoch;
	return WirePrediction;
}

void FRTSKeyframeSendRules::CommitPrepared(FRTSMoveSendRecord& Record, const FRTSKeyframeSendDecision& Decision,
                                           const FRTSMovePrediction& WirePrediction)
{
	if (Decision.GetWasRefused())
	{
		return;
	}
	Record.bIsStopped = Decision.bIsStopped;
	Record.bHasObservedYaw = true;
	Record.ObservedYawTimeSeconds = Decision.TimeSeconds;
	Record.ObservedYawDegrees = Decision.YawDegrees;
	Record.bHasMeasuredYawRate = Decision.bHasMeasuredYawRate;
	Record.MeasuredYawRateDegreesPerSecond = Decision.MeasuredYawRateDegreesPerSecond;
	if (WirePrediction.GetIsEmpty())
	{
		return;
	}
	Record.Epoch = WirePrediction.Epoch;
	Record.LastSent.ApplySentPrediction(WirePrediction);
	Record.bLastSentWasStanding = WirePrediction.NumKeyframes == 1;
	RTSKeyframeSendDecisionPrivate::NoteSent(Record, Decision, WirePrediction.Keyframes[0].TimeSeconds);
	Record.NextSequence = static_cast<uint16>(Record.NextSequence + 1);
}

bool FRTSKeyframeSendRules::NoteAck(FRTSMoveSendRecord& Record, const uint8 Epoch, const uint16 Sequence,
                                    const double NowSeconds)
{
	const bool bIsOfThisStay = Epoch == Record.Epoch && Record.bHasSentPrediction
		&& not FRTSMoveTimeline::GetIsSequenceNewer(Sequence, Record.LastSentSequence);
	if (not bIsOfThisStay || not Record.bHasUnackedPrediction)
	{
		return false;
	}
	if (Sequence == Record.LastSentSequence)
	{
		// Everything sent has arrived. The time it took is the round trip plus the wait for the report.
		const double Sample = FMath::Max(NowSeconds - Record.LastSendTimeSeconds, 0.0);
		const double Smoothed = Record.RoundTripSeconds + (Sample - Record.RoundTripSeconds) * RoundTripBlend;
		Record.RoundTripSeconds = FMath::IsFinite(Sample) ? FMath::Max(Sample, Smoothed) : Record.RoundTripSeconds;
		Record.bHasUnackedPrediction = false;
		return true;
	}
	const uint16 SequenceBeforeLast = static_cast<uint16>(Record.LastSentSequence - 1);
	if (Sequence == SequenceBeforeLast)
	{
		// Only the last prediction sent can still be on its way.
		Record.OldestUnackedSendTimeSeconds = Record.LastSendTimeSeconds;
	}
	return true;
}
