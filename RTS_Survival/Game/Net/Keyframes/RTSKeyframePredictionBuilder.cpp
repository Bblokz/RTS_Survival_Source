// Copyright (C) Bas Blokzijl - All rights reserved.

// FRTSKeyframeSendRules::BuildPrediction and FitPredictionToWireBox: how a unit's state and path become the
// keyframes of one prediction. The decision when to send one is in RTSKeyframeSendDecision.cpp.
#include "RTSKeyframeSendDecision.h"

namespace RTSKeyframePredictionBuilderPrivate
{
	constexpr float HalfOf = 0.5f;
	constexpr int32 NumAxes = 3;

	bool GetIsFiniteVector(const FVector& Vector)
	{
		return FMath::IsFinite(Vector.X) && FMath::IsFinite(Vector.Y) && FMath::IsFinite(Vector.Z);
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

	/** @return The compass heading from one point to the next; Fallback when they lie on top of each other. */
	float GetHeading(const FVector& From, const FVector& To, const float Fallback)
	{
		const FVector Along = To - From;
		if (Along.Size2D() < FRTSKeyframeSendRules::MinPathSegmentCm)
		{
			return Fallback;
		}
		return static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(Along.Y, Along.X)));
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

	/** One stretch of a prediction: from the walk's position straight to a path point, over the points skipped. */
	struct FPathStretch
	{
		int32 FirstIndex = 0;
		int32 EndIndex = 0;
		// Length of the path from the walk's position to the end point, along every skipped point.
		double PathLengthCm = 0.0;
		// How long the unit takes for it, and how much of that lies within the prediction.
		double Seconds = 0.0;
		double DrawnSeconds = 0.0;
	};

	/**
	 * @brief The furthest path point a straight line from the walk's position can go to while every point it
	 * skips lies within MaxDeviationCm of that line. Dense paths become a few long stretches this way. The
	 * length is that of the path, not of the line: the unit drives every skipped segment.
	 */
	FPathStretch FindStretch(const TConstArrayView<FVector> Path, const int32 FirstIndex, const FPathWalk& Walk,
	                         const float MaxDeviationCm)
	{
		const double SecondsLeft = Walk.PredictionSeconds - Walk.SecondsAhead;
		const int32 EndOfSearch = FMath::Min(Path.Num(), FirstIndex + FRTSKeyframeSendRules::MaxPathPointsPerStretch);
		FPathStretch Stretch;
		Stretch.FirstIndex = FirstIndex;
		Stretch.EndIndex = FirstIndex;
		Stretch.PathLengthCm = FVector::Dist(Walk.StretchStart, Path[FirstIndex]);
		for (int32 Candidate = FirstIndex + 1; Candidate < EndOfSearch; ++Candidate)
		{
			const bool bReachesPastPrediction = Stretch.PathLengthCm / Walk.PathSpeed >= SecondsLeft;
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
			Stretch.PathLengthCm += FVector::Dist(Path[Stretch.EndIndex], Path[Candidate]);
			Stretch.EndIndex = Candidate;
		}
		Stretch.Seconds = Stretch.PathLengthCm / Walk.PathSpeed;
		Stretch.DrawnSeconds = FMath::Min(Stretch.Seconds, SecondsLeft);
		return Stretch;
	}

	/**
	 * @brief How far the unit turns while it drives the stretch after it has turned into it: from the heading of
	 * the stretch's first segment to that of its last, plus half of a bend into the segment after it.
	 */
	float GetTurnAlongStretch(const TConstArrayView<FVector> Path, const FPathStretch& Stretch, const FPathWalk& Walk,
	                          const float FirstHeading)
	{
		const FVector& StretchEnd = Path[Stretch.EndIndex];
		const FVector& BeforeEnd = Stretch.EndIndex > Stretch.FirstIndex ? Path[Stretch.EndIndex - 1] : Walk.StretchStart;
		const float LastHeading = GetHeading(BeforeEnd, StretchEnd, FirstHeading);
		float TurnAlong = FRotator3f::NormalizeAxis(LastHeading - FirstHeading);
		const int32 AfterEndIndex = Stretch.EndIndex + 1;
		if (AfterEndIndex >= Path.Num() || not GetIsFiniteVector(Path[AfterEndIndex]))
		{
			return TurnAlong;
		}
		const float Bend = FRotator3f::NormalizeAxis(GetHeading(StretchEnd, Path[AfterEndIndex], LastHeading) - LastHeading);
		if (FMath::Abs(Bend) <= FRTSKeyframeSendRules::MaxSmoothBendDegrees)
		{
			// A unit steering through a bend faces halfway between the two headings at the point between them.
			TurnAlong += Bend * HalfOf;
		}
		return TurnAlong;
	}

	/**
	 * @brief The yaw at the end of a stretch (or at the cut-off on it) for a unit that faces along its path. A
	 * bend is turned through evenly over the stretch. A corner into the stretch, with a known turn rate, is
	 * turned at that rate and gets a keyframe of its own where the turn ends, if there is room for it and the end
	 * of the stretch.
	 */
	float PlanYawAlongStretch(const FRTSUnitMoveState& Actual, const FPathStretch& Stretch, const FPathWalk& Walk,
	                          FRTSMovePrediction& OutPrediction)
	{
		const TConstArrayView<FVector> Path = Actual.PathPointsAhead;
		const float FirstHeading = GetHeading(Walk.StretchStart, Path[Stretch.FirstIndex], Walk.YawDegrees);
		const float TurnIn = FRotator3f::NormalizeAxis(FirstHeading - Walk.YawDegrees);
		const float TurnAlong = GetTurnAlongStretch(Path, Stretch, Walk, FirstHeading);
		const float TurnRate = Actual.MaxTurnRateDegreesPerSecond;
		const bool bIsCorner = TurnRate > 0.f && FMath::Abs(TurnIn) > FRTSKeyframeSendRules::MaxSmoothBendDegrees;
		if (not bIsCorner)
		{
			return Walk.YawDegrees + (TurnIn + TurnAlong) * static_cast<float>(Stretch.DrawnSeconds / Stretch.Seconds);
		}
		const double TurnSeconds = static_cast<double>(FMath::Abs(TurnIn)) / static_cast<double>(TurnRate);
		if (TurnSeconds >= Stretch.DrawnSeconds)
		{
			// Still turning where the stretch, or the prediction, ends.
			const float Turned = TurnRate * static_cast<float>(Stretch.DrawnSeconds);
			return Walk.YawDegrees + (TurnIn < 0.f ? -Turned : Turned);
		}
		const float TurnedYaw = Walk.YawDegrees + TurnIn;
		const bool bTurnGetsKeyframe = TurnSeconds
			< Stretch.DrawnSeconds - FRTSKeyframeSendRules::MinSecondsBetweenTurnAndLegEnd
			&& OutPrediction.NumKeyframes <= FRTSMovePrediction::MaxKeyframes - 2;
		if (bTurnGetsKeyframe)
		{
			const FVector TurnDonePosition = Walk.StretchStart
				+ (Path[Stretch.EndIndex] - Walk.StretchStart) * (TurnSeconds / Stretch.Seconds);
			OutPrediction.AddKeyframe(MakeKeyframeAhead(Actual, Walk.SecondsAhead + TurnSeconds, TurnDonePosition,
			                                            TurnedYaw));
		}
		const double ShareOfRest = (Stretch.DrawnSeconds - TurnSeconds) / (Stretch.Seconds - TurnSeconds);
		return TurnedYaw + TurnAlong * static_cast<float>(ShareOfRest);
	}

	/**
	 * @brief Adds the keyframe at the end of one stretch, or at the cut-off when the stretch reaches past the
	 * prediction length.
	 * @return False when the prediction length was reached: the walk is over.
	 */
	bool AppendStretch(const FRTSUnitMoveState& Actual, const FPathStretch& Stretch, FPathWalk& Walk,
	                   FRTSMovePrediction& OutPrediction)
	{
		const FVector& StretchEnd = Actual.PathPointsAhead[Stretch.EndIndex];
		const double SecondsLeft = Walk.PredictionSeconds - Walk.SecondsAhead;
		const float EndYaw = Actual.bYawFollowsPath
			                     ? PlanYawAlongStretch(Actual, Stretch, Walk, OutPrediction)
			                     : Actual.YawDegrees
			                     + Walk.YawRate * static_cast<float>(Walk.SecondsAhead + Stretch.DrawnSeconds);
		if (Stretch.Seconds >= SecondsLeft)
		{
			const FVector CutPoint = Walk.StretchStart
				+ (StretchEnd - Walk.StretchStart) * (SecondsLeft / Stretch.Seconds);
			OutPrediction.AddKeyframe(MakeKeyframeAhead(Actual, Walk.PredictionSeconds, CutPoint, EndYaw));
			return false;
		}
		Walk.SecondsAhead += Stretch.Seconds;
		OutPrediction.AddKeyframe(MakeKeyframeAhead(Actual, Walk.SecondsAhead, StretchEnd, EndYaw));
		Walk.StretchStart = StretchEnd;
		Walk.YawDegrees = EndYaw;
		return true;
	}

	/**
	 * @brief Adds a keyframe per corner of the path the unit reaches within the prediction length.
	 * @return Whether the walk came to the end of the path: with no keyframe added, the path ends on the unit.
	 */
	bool AppendPathKeyframes(const FRTSUnitMoveState& Actual, const FRTSKeyframeSendSettings& Settings,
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
			return false;
		}
		const TConstArrayView<FVector> Path = Actual.PathPointsAhead;
		int32 Index = 0;
		while (Index < Path.Num() && OutPrediction.NumKeyframes < FRTSMovePrediction::MaxKeyframes)
		{
			if (not GetIsFiniteVector(Path[Index]))
			{
				return false;
			}
			if (FVector::Dist(Walk.StretchStart, Path[Index]) < FRTSKeyframeSendRules::MinPathSegmentCm)
			{
				++Index;
				continue;
			}
			// The last keyframe there is room for may leave the path by the whole tolerance: a path too crooked
			// for the keyframes of one prediction then costs error within tolerance, not a prediction per tick.
			const bool bIsLastKeyframe = OutPrediction.NumKeyframes == FRTSMovePrediction::MaxKeyframes - 1;
			const float MaxDeviationCm = bIsLastKeyframe ? Settings.PositionToleranceCm : Settings.PositionToleranceCm * HalfOf;
			const FPathStretch Stretch = FindStretch(Path, Index, Walk, MaxDeviationCm);
			// A stretch that takes no time (a speed past what a double can divide by) has nothing to draw.
			if (Stretch.Seconds > 0.0 && not AppendStretch(Actual, Stretch, Walk, OutPrediction))
			{
				return false;
			}
			Index = Stretch.EndIndex + 1;
		}
		return Index >= Path.Num();
	}

	/**
	 * @brief Where a segment between a point inside the box and one outside it meets the box surface.
	 * @return The share of the way from Start to End, 0..1.
	 */
	double GetBoxCrossingFraction(const FRTSWirePositionGrid& Grid, const FVector& Start, const FVector& End,
	                              const bool bStartsOutside)
	{
		const FVector MinCorner = Grid.GetMinCorner();
		const FVector MaxCorner = Grid.GetMaxCorner();
		const double Low[NumAxes] = {MinCorner.X, MinCorner.Y, MinCorner.Z};
		const double High[NumAxes] = {MaxCorner.X, MaxCorner.Y, MaxCorner.Z};
		const double From[NumAxes] = {Start.X, Start.Y, Start.Z};
		const double To[NumAxes] = {End.X, End.Y, End.Z};
		double EnterFraction = 0.0;
		double LeaveFraction = 1.0;
		for (int32 Axis = 0; Axis < NumAxes; ++Axis)
		{
			const double Along = To[Axis] - From[Axis];
			if (Along == 0.0)
			{
				continue;
			}
			const double AtLow = (Low[Axis] - From[Axis]) / Along;
			const double AtHigh = (High[Axis] - From[Axis]) / Along;
			EnterFraction = FMath::Max(EnterFraction, FMath::Min(AtLow, AtHigh));
			LeaveFraction = FMath::Min(LeaveFraction, FMath::Max(AtLow, AtHigh));
		}
		return FMath::Clamp(bStartsOutside ? EnterFraction : LeaveFraction, 0.0, 1.0);
	}

	/** Puts a keyframe before the one at Index; a full prediction ends with it instead. */
	void InsertOrEndWith(FRTSMovePrediction& InOutPrediction, const int32 Index, const FRTSMoveKeyframe& Keyframe)
	{
		if (InOutPrediction.NumKeyframes >= FRTSMovePrediction::MaxKeyframes)
		{
			InOutPrediction.Keyframes[Index] = Keyframe;
			InOutPrediction.NumKeyframes = Index + 1;
			return;
		}
		for (int32 Moved = InOutPrediction.NumKeyframes; Moved > Index; --Moved)
		{
			InOutPrediction.Keyframes[Moved] = InOutPrediction.Keyframes[Moved - 1];
		}
		InOutPrediction.Keyframes[Index] = Keyframe;
		++InOutPrediction.NumKeyframes;
	}
}

FRTSMovePrediction FRTSKeyframeSendRules::BuildPrediction(const FRTSUnitMoveState& Actual,
                                                          const FRTSKeyframeSendSettings& Settings,
                                                          const bool bIsStopped, const float YawRateDegreesPerSecond)
{
	using namespace RTSKeyframePredictionBuilderPrivate;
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
	const bool bPathEndsHere = bFollowsKnownPath
		&& AppendPathKeyframes(Actual, Settings, PathSpeed, YawRateDegreesPerSecond, Prediction)
		&& Prediction.NumKeyframes == 1;
	if (bPathEndsHere)
	{
		// The unit has arrived, whatever its velocity still says: it is held where it is, not sent on past its goal.
		const double HoldSeconds = FMath::Max(Settings.MaxPredictionSeconds, 0.0);
		if (HoldSeconds > 0.0)
		{
			Prediction.AddKeyframe(MakeKeyframeAhead(Actual, HoldSeconds, Actual.Position, Actual.YawDegrees));
		}
		return Prediction;
	}
	// No path, or one that could not be walked: straight on along the velocity.
	const double PredictionSeconds = GetPredictionSeconds(Settings, YawRateDegreesPerSecond);
	if (Prediction.NumKeyframes == 1 && PredictionSeconds > 0.0)
	{
		const FVector StraightAhead = Actual.Position + Actual.Velocity * PredictionSeconds;
		const float YawAhead = Actual.YawDegrees + YawRateDegreesPerSecond * static_cast<float>(PredictionSeconds);
		Prediction.AddKeyframe(MakeKeyframeAhead(Actual, PredictionSeconds, StraightAhead, YawAhead));
	}
	return Prediction;
}

void FRTSKeyframeSendRules::FitPredictionToWireBox(FRTSMovePrediction& InOutPrediction,
                                                   const FRTSWirePositionGrid& Grid)
{
	using namespace RTSKeyframePredictionBuilderPrivate;
	if (not Grid.GetIsInitialized())
	{
		return;
	}
	for (int32 Index = 1; Index < InOutPrediction.NumKeyframes; ++Index)
	{
		const FRTSMoveKeyframe Start = InOutPrediction.Keyframes[Index - 1];
		const FRTSMoveKeyframe End = InOutPrediction.Keyframes[Index];
		bool bStartsOutside = false;
		bool bEndsOutside = false;
		Grid.ClampToBox(Start.Position, bStartsOutside);
		Grid.ClampToBox(End.Position, bEndsOutside);
		if (bStartsOutside == bEndsOutside)
		{
			continue;
		}
		const double Fraction = GetBoxCrossingFraction(Grid, Start.Position, End.Position, bStartsOutside);
		if (Fraction > 0.0 && Fraction < 1.0)
		{
			const float Turn = FRotator3f::NormalizeAxis(End.YawDegrees - Start.YawDegrees);
			FRTSMoveKeyframe Crossing;
			Crossing.TimeSeconds = Start.TimeSeconds + (End.TimeSeconds - Start.TimeSeconds) * Fraction;
			Crossing.Position = Start.Position + (End.Position - Start.Position) * Fraction;
			Crossing.YawDegrees = Start.YawDegrees + Turn * static_cast<float>(Fraction);
			InsertOrEndWith(InOutPrediction, Index, Crossing);
		}
		return;
	}
}
