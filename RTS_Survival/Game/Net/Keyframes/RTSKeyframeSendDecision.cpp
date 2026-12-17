// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSKeyframeSendDecision.h"

namespace RTSKeyframeSendDecisionPrivate
{
	constexpr float HalfOf = 0.5f;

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
	 * @brief The turn rate to work with: the caller's, else measured against the newest keyframe sent when that
	 * is fresh, else the rate of the prediction the unit is evidently still following.
	 */
	float GetYawRate(const FRTSMoveSendRecord& Record, const FRTSUnitMoveState& Actual,
	                 const FRTSKeyframeSendSettings& Settings, const FRTSMoveSample& ClientSample,
	                 const float YawErrorDegrees)
	{
		if (Actual.bHasYawRate)
		{
			return Actual.YawRateDegreesPerSecond;
		}
		if (not ClientSample.bIsValid)
		{
			return 0.f;
		}
		const int32 ReferenceIndex = Record.LastSent.FindKeyframeAtOrBefore(Actual.TimeSeconds);
		if (ReferenceIndex != INDEX_NONE)
		{
			const FRTSMoveKeyframe& Reference = Record.LastSent.GetKeyframe(ReferenceIndex);
			const double Age = Actual.TimeSeconds - Reference.TimeSeconds;
			if (Age >= Settings.MinYawRateMeasureSeconds && Age <= Settings.MaxYawRateMeasureSeconds)
			{
				const float Turned = FRotator3f::NormalizeAxis(Actual.YawDegrees - Reference.YawDegrees);
				return static_cast<float>(static_cast<double>(Turned) / Age);
			}
		}
		return YawErrorDegrees <= Settings.YawToleranceDegrees ? ClientSample.YawRateDegreesPerSecond : 0.f;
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

	/** @return Seconds one prediction reaches ahead: the setting, shortened for a unit that turns fast. */
	double GetPredictionSeconds(const FRTSKeyframeSendSettings& Settings, const float YawRate)
	{
		const double TurnSpeed = FMath::Abs(static_cast<double>(YawRate));
		double PredictionSeconds = FMath::Max(Settings.MaxPredictionSeconds, 0.0);
		if (TurnSpeed > static_cast<double>(Settings.StoppedYawRateDegreesPerSecond))
		{
			const double SecondsToMaxTurn = static_cast<double>(FRTSKeyframeSendRules::MaxPredictedTurnDegrees)
				/ TurnSpeed;
			PredictionSeconds = FMath::Min(PredictionSeconds, SecondsToMaxTurn);
		}
		return PredictionSeconds;
	}

	FRTSMoveKeyframe MakeKeyframeAhead(const FRTSUnitMoveState& Actual, const double SecondsAhead,
	                                   const FVector& Position, const float YawDegrees)
	{
		FRTSMoveKeyframe Keyframe;
		Keyframe.TimeSeconds = Actual.TimeSeconds + SecondsAhead;
		Keyframe.Position = Position;
		Keyframe.YawDegrees = YawDegrees;
		return Keyframe;
	}

	/** Where the walk along the path has come to while a prediction is built. */
	struct FPathWalk
	{
		FVector StretchStart = FVector::ZeroVector;
		double SecondsAhead = 0.0;
		float YawDegrees = 0.f;
		// Seconds ahead at which the prediction ends.
		double PredictionSeconds = 0.0;
		double PathSpeed = 0.0;
		// Yaw rate used where the yaw does not follow the path.
		float YawRate = 0.f;
	};

	/**
	 * @brief The furthest path point a straight line from the walk's position can go to while every point it
	 * skips lies within MaxDeviationCm of that line. Dense paths become a few long stretches this way.
	 * @return Index of that point; FirstIndex when the next point is a real corner.
	 */
	int32 FindStretchEnd(const TConstArrayView<FVector> Path, const int32 FirstIndex, const FPathWalk& Walk,
	                     const float MaxDeviationCm)
	{
		const double SecondsLeft = Walk.PredictionSeconds - Walk.SecondsAhead;
		const int32 EndOfSearch = FMath::Min(Path.Num(), FirstIndex + FRTSKeyframeSendRules::MaxPathPointsPerStretch);
		int32 StretchEnd = FirstIndex;
		for (int32 Candidate = FirstIndex + 1; Candidate < EndOfSearch; ++Candidate)
		{
			const bool bReachesPastPrediction = FVector::Dist(Walk.StretchStart, Path[StretchEnd]) / Walk.PathSpeed
				>= SecondsLeft;
			if (bReachesPastPrediction || not GetIsFiniteVector(Path[Candidate]))
			{
				break;
			}
			bool bSkippedPointsLieOnLine = true;
			for (int32 Skipped = FirstIndex; Skipped < Candidate && bSkippedPointsLieOnLine; ++Skipped)
			{
				bSkippedPointsLieOnLine = FMath::PointDistToSegment(Path[Skipped], Walk.StretchStart, Path[Candidate])
					<= MaxDeviationCm;
			}
			if (not bSkippedPointsLieOnLine)
			{
				break;
			}
			StretchEnd = Candidate;
		}
		return StretchEnd;
	}

	/**
	 * @brief The yaw at the end of a stretch (or at the cut-off on it) for a unit that faces along its path. With
	 * a known turn rate the turn into the stretch gets a keyframe of its own where the turn ends, if there is
	 * room for it and the end of the stretch.
	 */
	float PlanYawAlongStretch(const FRTSUnitMoveState& Actual, const FVector& StretchEnd, const double StretchSeconds,
	                          const double DrawnSeconds, const FPathWalk& Walk, FRTSMovePrediction& OutPrediction)
	{
		const FVector Along = StretchEnd - Walk.StretchStart;
		const bool bHasHeading = Along.Size2D() >= FRTSKeyframeSendRules::MinPathSegmentCm;
		const float Heading = bHasHeading
			                      ? static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(Along.Y, Along.X)))
			                      : Walk.YawDegrees;
		const float Turn = FRotator3f::NormalizeAxis(Heading - Walk.YawDegrees);
		const float TurnRate = Actual.MaxTurnRateDegreesPerSecond;
		if (not (TurnRate > 0.f))
		{
			// Turn rate unknown: turn evenly over the whole stretch.
			return Walk.YawDegrees + Turn * static_cast<float>(DrawnSeconds / StretchSeconds);
		}
		const double TurnSeconds = static_cast<double>(FMath::Abs(Turn)) / static_cast<double>(TurnRate);
		if (TurnSeconds >= DrawnSeconds)
		{
			// Still turning where the stretch, or the prediction, ends.
			const float Turned = TurnRate * static_cast<float>(DrawnSeconds);
			return Walk.YawDegrees + (Turn < 0.f ? -Turned : Turned);
		}
		const bool bTurnGetsKeyframe = FMath::Abs(Turn) > FRTSKeyframeSendRules::MinTurnForKeyframeDegrees
			&& TurnSeconds < DrawnSeconds - FRTSKeyframeSendRules::MinSecondsBetweenTurnAndLegEnd
			&& OutPrediction.NumKeyframes <= FRTSMovePrediction::MaxKeyframes - 2;
		if (bTurnGetsKeyframe)
		{
			const FVector TurnDonePosition = Walk.StretchStart + Along * (TurnSeconds / StretchSeconds);
			OutPrediction.AddKeyframe(MakeKeyframeAhead(Actual, Walk.SecondsAhead + TurnSeconds, TurnDonePosition,
			                                            Walk.YawDegrees + Turn));
		}
		return Walk.YawDegrees + Turn;
	}

	/**
	 * @brief Adds the keyframe at the end of one straight stretch, or at the cut-off when the stretch reaches
	 * past the prediction length.
	 * @return False when the prediction length was reached: the walk is over.
	 */
	bool AppendStretch(const FRTSUnitMoveState& Actual, const FVector& StretchEnd, FPathWalk& Walk,
	                   FRTSMovePrediction& OutPrediction)
	{
		const double StretchSeconds = FVector::Dist(Walk.StretchStart, StretchEnd) / Walk.PathSpeed;
		const double SecondsLeft = Walk.PredictionSeconds - Walk.SecondsAhead;
		const double DrawnSeconds = FMath::Min(StretchSeconds, SecondsLeft);
		const float EndYaw = Actual.bYawFollowsPath
			                     ? PlanYawAlongStretch(Actual, StretchEnd, StretchSeconds, DrawnSeconds, Walk,
			                                           OutPrediction)
			                     : Actual.YawDegrees + Walk.YawRate * static_cast<float>(Walk.SecondsAhead + DrawnSeconds);
		if (StretchSeconds >= SecondsLeft)
		{
			const FVector CutPoint = Walk.StretchStart
				+ (StretchEnd - Walk.StretchStart) * (SecondsLeft / StretchSeconds);
			OutPrediction.AddKeyframe(MakeKeyframeAhead(Actual, Walk.PredictionSeconds, CutPoint, EndYaw));
			return false;
		}
		Walk.SecondsAhead += StretchSeconds;
		OutPrediction.AddKeyframe(MakeKeyframeAhead(Actual, Walk.SecondsAhead, StretchEnd, EndYaw));
		Walk.StretchStart = StretchEnd;
		Walk.YawDegrees = EndYaw;
		return true;
	}

	/** Adds a keyframe per corner of the path the unit reaches within the prediction length. */
	void AppendPathKeyframes(const FRTSUnitMoveState& Actual, const FRTSKeyframeSendSettings& Settings,
	                         const double PathSpeed, const float YawRate, FRTSMovePrediction& OutPrediction)
	{
		FPathWalk Walk;
		Walk.StretchStart = Actual.Position;
		Walk.YawDegrees = Actual.YawDegrees;
		Walk.PathSpeed = PathSpeed;
		Walk.YawRate = YawRate;
		// A unit that faces along its path turns with the path, not at a rate that could overrun the arc limit.
		Walk.PredictionSeconds = Actual.bYawFollowsPath
			                         ? FMath::Max(Settings.MaxPredictionSeconds, 0.0)
			                         : GetPredictionSeconds(Settings, YawRate);
		if (Walk.PredictionSeconds <= 0.0)
		{
			return;
		}
		const TConstArrayView<FVector> Path = Actual.PathPointsAhead;
		const float MaxDeviationCm = Settings.PositionToleranceCm * HalfOf;
		int32 Index = 0;
		while (Index < Path.Num() && OutPrediction.NumKeyframes < FRTSMovePrediction::MaxKeyframes)
		{
			if (not GetIsFiniteVector(Path[Index]))
			{
				return;
			}
			if (FVector::Dist(Walk.StretchStart, Path[Index]) < FRTSKeyframeSendRules::MinPathSegmentCm)
			{
				++Index;
				continue;
			}
			const int32 StretchEndIndex = FindStretchEnd(Path, Index, Walk, MaxDeviationCm);
			if (not AppendStretch(Actual, Path[StretchEndIndex], Walk, OutPrediction))
			{
				return;
			}
			Index = StretchEndIndex + 1;
		}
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

	/**
	 * @brief A moving unit the client draws within tolerance: is its prediction about to end, and would a new one
	 * reach further? Builds the new prediction only when the first is true.
	 */
	bool GetNeedsLongerPrediction(const FRTSMoveSendRecord& Record, const FRTSUnitMoveState& Actual,
	                              const FRTSKeyframeSendSettings& Settings, const float YawRate,
	                              FRTSMovePrediction& OutPrediction)
	{
		const double SecondsLeft = Record.LastSent.GetLastTime() - Actual.TimeSeconds;
		if (SecondsLeft >= Settings.MinPredictionLeadSeconds)
		{
			return false;
		}
		OutPrediction = FRTSKeyframeSendRules::BuildPrediction(Actual, Settings, false, YawRate);
		const double SecondsGained = OutPrediction.GetEndTime() - Record.LastSent.GetLastTime();
		return SecondsGained >= Settings.MinPredictionExtensionSeconds;
	}

	/**
	 * @brief The rules of Decide for a state that is usable, in their order. Fills the decision's prediction only
	 * for a prediction that is running out, where it had to be built to decide.
	 */
	ERTSKeyframeSendReason ChooseReason(const FRTSMoveSendRecord& Record, const FRTSUnitMoveState& Actual,
	                                    const FRTSKeyframeSendSettings& Settings, const FRTSMoveSample& ClientSample,
	                                    const FVector& PositionOnWire, FRTSKeyframeSendDecision& InOutDecision)
	{
		if (Actual.bIsTeleport)
		{
			return ERTSKeyframeSendReason::Teleport;
		}
		if (not ClientSample.bIsValid)
		{
			return ERTSKeyframeSendReason::NoPredictionSent;
		}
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
		const bool bNeedsLonger = GetNeedsLongerPrediction(Record, Actual, Settings,
		                                                   InOutDecision.YawRateDegreesPerSecond,
		                                                   InOutDecision.Prediction);
		return bNeedsLonger ? ERTSKeyframeSendReason::PredictionRunningOut : ERTSKeyframeSendReason::Nothing;
	}
}

void FRTSMoveSendRecord::Reset()
{
	LastSent.Reset();
	bIsStopped = false;
	bLastSentWasStanding = false;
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

FRTSMovePrediction FRTSKeyframeSendRules::BuildPrediction(const FRTSUnitMoveState& Actual,
                                                          const FRTSKeyframeSendSettings& Settings,
                                                          const bool bIsStopped, const float YawRateDegreesPerSecond)
{
	using namespace RTSKeyframeSendDecisionPrivate;
	FRTSMovePrediction Prediction;
	Prediction.AddKeyframe(MakeKeyframeAhead(Actual, 0.0, Actual.Position, Actual.YawDegrees));
	if (bIsStopped)
	{
		return Prediction;
	}
	const double PathSpeed = Actual.PathSpeedCmPerSecond > 0.f
		                         ? static_cast<double>(Actual.PathSpeedCmPerSecond)
		                         : Actual.Velocity.Size();
	const bool bFollowsKnownPath = Actual.PathPointsAhead.Num() > 0
		&& PathSpeed > static_cast<double>(Settings.StoppedSpeedCmPerSecond);
	if (bFollowsKnownPath)
	{
		AppendPathKeyframes(Actual, Settings, PathSpeed, YawRateDegreesPerSecond, Prediction);
	}
	// No path, or every path point lies on top of the unit: straight on along the velocity.
	const double PredictionSeconds = GetPredictionSeconds(Settings, YawRateDegreesPerSecond);
	if (Prediction.NumKeyframes == 1 && PredictionSeconds > 0.0)
	{
		const FVector StraightAhead = Actual.Position + Actual.Velocity * PredictionSeconds;
		const float YawAhead = Actual.YawDegrees + YawRateDegreesPerSecond * static_cast<float>(PredictionSeconds);
		Prediction.AddKeyframe(MakeKeyframeAhead(Actual, PredictionSeconds, StraightAhead, YawAhead));
	}
	return Prediction;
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
	// The client can only hold a position inside the wire box, so that is what its position is compared with.
	const FVector PositionOnWire = Grid.ClampToBox(Actual.Position, Decision.bIsOutsideWireBox);
	const FRTSMoveSample ClientSample = Record.LastSent.Evaluate(Actual.TimeSeconds);
	if (ClientSample.bIsValid)
	{
		Decision.PositionErrorCm = static_cast<float>(FVector::Dist(ClientSample.Position, PositionOnWire));
		Decision.YawErrorDegrees = FMath::Abs(
			FRotator3f::NormalizeAxis(Actual.YawDegrees - ClientSample.YawDegrees));
	}
	const float YawRate = GetYawRate(Record, Actual, Settings, ClientSample, Decision.YawErrorDegrees);
	Decision.YawRateDegreesPerSecond = YawRate;
	Decision.bIsStopped = GetIsStandingStill(Record.bIsStopped, Actual, Settings, YawRate);
	Decision.Reason = ChooseReason(Record, Actual, Settings, ClientSample, PositionOnWire, Decision);

	if (not Decision.GetShouldSend())
	{
		Decision.Prediction = FRTSMovePrediction();
		return Decision;
	}
	if (Decision.Reason != ERTSKeyframeSendReason::PredictionRunningOut)
	{
		Decision.Prediction = BuildPrediction(Actual, Settings, Decision.bIsStopped, YawRate);
	}
	Decision.Prediction.bIsTeleport = Decision.Reason == ERTSKeyframeSendReason::Teleport
		|| Decision.Reason == ERTSKeyframeSendReason::NoPredictionSent;
	return Decision;
}

FRTSMovePrediction FRTSKeyframeSendRules::Commit(FRTSMoveSendRecord& Record,
                                                 const FRTSKeyframeSendDecision& Decision,
                                                 const FRTSWirePositionGrid& Grid, FRTSKeyframePackReport* OutReport)
{
	if (Decision.GetWasRefused())
	{
		return FRTSMovePrediction();
	}
	Record.bIsStopped = Decision.bIsStopped;
	if (not Decision.GetShouldSend() || Decision.Prediction.GetIsEmpty())
	{
		return FRTSMovePrediction();
	}
	FRTSMovePrediction WirePrediction = FRTSKeyframeWire::RoundTripPrediction(Decision.Prediction, Grid, OutReport);
	WirePrediction.Sequence = Record.NextSequence;
	// The host's copy draws nothing: its "render time" is the moment of sending, so nothing is pinned.
	Record.LastSent.ApplyPrediction(WirePrediction, WirePrediction.Keyframes[0].TimeSeconds);
	Record.NextSequence = static_cast<uint16>(Record.NextSequence + 1);
	Record.bLastSentWasStanding = WirePrediction.NumKeyframes == 1;
	return WirePrediction;
}
