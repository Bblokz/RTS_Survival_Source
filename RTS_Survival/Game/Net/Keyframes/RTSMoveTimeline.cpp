// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSMoveTimeline.h"

namespace RTSMoveTimelinePrivate
{
	// Half of the 16-bit sequence range: a sequence less than this far ahead counts as newer.
	constexpr uint16 SequenceHalfRange = 0x8000;
	constexpr uint8 EpochHalfRange = 0x80;

	bool GetIsFiniteKeyframe(const FRTSMoveKeyframe& Keyframe)
	{
		return FMath::IsFinite(Keyframe.TimeSeconds)
			&& FMath::IsFinite(Keyframe.Position.X)
			&& FMath::IsFinite(Keyframe.Position.Y)
			&& FMath::IsFinite(Keyframe.Position.Z)
			&& FMath::IsFinite(Keyframe.YawDegrees);
	}

	/** @return Whether the prediction has 1 to MaxKeyframes finite keyframes in time order. */
	bool GetIsUsablePrediction(const FRTSMovePrediction& Prediction)
	{
		if (Prediction.NumKeyframes < 1 || Prediction.NumKeyframes > FRTSMovePrediction::MaxKeyframes)
		{
			return false;
		}
		for (int32 Index = 0; Index < Prediction.NumKeyframes; ++Index)
		{
			if (not GetIsFiniteKeyframe(Prediction.Keyframes[Index]))
			{
				return false;
			}
			const bool bIsBeforePrevious = Index > 0
				&& Prediction.Keyframes[Index].TimeSeconds < Prediction.Keyframes[Index - 1].TimeSeconds;
			if (bIsBeforePrevious)
			{
				return false;
			}
		}
		return true;
	}

	FRTSMoveSample MakeHeldSample(const FRTSMoveKeyframe& Keyframe)
	{
		FRTSMoveSample Sample;
		Sample.Position = Keyframe.Position;
		Sample.YawDegrees = FRotator3f::NormalizeAxis(Keyframe.YawDegrees);
		Sample.bIsValid = true;
		return Sample;
	}

	/** Start.TimeSeconds <= TimeSeconds < End.TimeSeconds, so the segment has a length in time. */
	FRTSMoveSample MakeSampleBetween(const FRTSMoveKeyframe& Start, const FRTSMoveKeyframe& End,
	                                 const double TimeSeconds)
	{
		const double Duration = End.TimeSeconds - Start.TimeSeconds;
		const double Alpha = (TimeSeconds - Start.TimeSeconds) / Duration;
		// The short way round: from 350 to 10 degrees is 20 degrees forward, not 340 back. Holds for angles any
		// number of turns apart.
		const float YawDelta = FRotator3f::NormalizeAxis(End.YawDegrees - Start.YawDegrees);

		FRTSMoveSample Sample;
		Sample.Position = Start.Position + (End.Position - Start.Position) * Alpha;
		Sample.YawDegrees = FRotator3f::NormalizeAxis(Start.YawDegrees + YawDelta * static_cast<float>(Alpha));
		Sample.Velocity = (End.Position - Start.Position) / Duration;
		Sample.YawRateDegreesPerSecond = static_cast<float>(static_cast<double>(YawDelta) / Duration);
		Sample.bIsValid = true;
		return Sample;
	}

	FRTSMoveKeyframe MakeKeyframeOf(const double TimeSeconds, const FRTSMoveSample& Sample)
	{
		FRTSMoveKeyframe Keyframe;
		Keyframe.TimeSeconds = TimeSeconds;
		Keyframe.Position = Sample.Position;
		Keyframe.YawDegrees = Sample.YawDegrees;
		return Keyframe;
	}

	/** Where a usable prediction has the unit at a moment, by the rules of FRTSMoveTimeline::Evaluate. */
	FRTSMoveSample EvaluatePrediction(const FRTSMovePrediction& Prediction, const double TimeSeconds)
	{
		int32 StartIndex = INDEX_NONE;
		for (int32 Index = Prediction.NumKeyframes - 1; Index >= 0 && StartIndex == INDEX_NONE; --Index)
		{
			StartIndex = Prediction.Keyframes[Index].TimeSeconds <= TimeSeconds ? Index : INDEX_NONE;
		}
		if (StartIndex == INDEX_NONE)
		{
			return MakeHeldSample(Prediction.Keyframes[0]);
		}
		if (StartIndex == Prediction.NumKeyframes - 1)
		{
			return MakeHeldSample(Prediction.Keyframes[StartIndex]);
		}
		return MakeSampleBetween(Prediction.Keyframes[StartIndex], Prediction.Keyframes[StartIndex + 1], TimeSeconds);
	}
}

bool FRTSMovePrediction::AddKeyframe(const FRTSMoveKeyframe& Keyframe)
{
	if (NumKeyframes >= MaxKeyframes)
	{
		return false;
	}
	Keyframes[NumKeyframes] = Keyframe;
	++NumKeyframes;
	return true;
}

bool FRTSMoveTimeline::GetIsSequenceNewer(const uint16 Sequence, const uint16 Than)
{
	const uint16 Ahead = static_cast<uint16>(Sequence - Than);
	return Ahead != 0 && Ahead < RTSMoveTimelinePrivate::SequenceHalfRange;
}

bool FRTSMoveTimeline::GetIsEpochNewer(const uint8 Epoch, const uint8 Than)
{
	const uint8 Ahead = static_cast<uint8>(Epoch - Than);
	return Ahead != 0 && Ahead < RTSMoveTimelinePrivate::EpochHalfRange;
}

void FRTSMoveTimeline::Reset()
{
	M_Keyframes.Reset();
	M_RenderTime = 0.0;
	M_LastSequence = 0;
	M_LastEpoch = 0;
	bM_HasRenderTime = false;
	bM_HasSequence = false;
}

void FRTSMoveTimeline::NoteRenderTime(const double RenderTime)
{
	if (not FMath::IsFinite(RenderTime))
	{
		return;
	}
	// As given, not the latest seen: after a reset of the clock the drawn moment lies earlier than before.
	M_RenderTime = RenderTime;
	bM_HasRenderTime = true;
}

int32 FRTSMoveTimeline::RemoveKeyframesBeforeSegmentOf(const double TimeSeconds)
{
	const int32 SegmentStartIndex = M_Keyframes.FindLastAtOrBefore(TimeSeconds);
	if (SegmentStartIndex == INDEX_NONE || SegmentStartIndex == 0)
	{
		return 0;
	}
	M_Keyframes.RemoveOldest(SegmentStartIndex);
	return SegmentStartIndex;
}

ERTSKeyframeAddResult FRTSMoveTimeline::AddKeyframe(const FRTSMoveKeyframe& Keyframe)
{
	if (not RTSMoveTimelinePrivate::GetIsFiniteKeyframe(Keyframe))
	{
		return ERTSKeyframeAddResult::RejectedInvalid;
	}
	if (M_Keyframes.Num() < Capacity)
	{
		return M_Keyframes.Add(Keyframe);
	}
	if (M_Keyframes.Last().TimeSeconds > Keyframe.TimeSeconds)
	{
		return ERTSKeyframeAddResult::RejectedOutOfOrder;
	}
	// Full: the oldest keyframe goes. It is still needed when the drawn moment lies in the segment it starts, or
	// before it. The newest data wins all the same: refusing it would leave this timeline behind the host's
	// copy without the host knowing.
	const bool bOldestIsDrawn = bM_HasRenderTime && M_Keyframes.FindLastAtOrBefore(M_RenderTime) <= 0;
	M_Keyframes.Add(Keyframe);
	return bOldestIsDrawn ? ERTSKeyframeAddResult::AddedDroppedNeeded : ERTSKeyframeAddResult::AddedDroppedOldest;
}

ERTSKeyframeAddResult FRTSMoveTimeline::CorrectFrom(const FRTSMoveKeyframe& Keyframe)
{
	if (not RTSMoveTimelinePrivate::GetIsFiniteKeyframe(Keyframe))
	{
		return ERTSKeyframeAddResult::RejectedInvalid;
	}
	M_Keyframes.RemoveAtOrAfter(Keyframe.TimeSeconds);
	return AddKeyframe(Keyframe);
}

bool FRTSMoveTimeline::GetCorrectionRewritesDrawnSegment(const double CorrectionTime) const
{
	if (not bM_HasRenderTime || not (M_RenderTime < CorrectionTime))
	{
		return false;
	}
	const int32 DrawnStartIndex = M_Keyframes.FindLastAtOrBefore(M_RenderTime);
	// Nothing drawn yet, or the drawn moment sits on a keyframe that stays.
	if (DrawnStartIndex == INDEX_NONE || M_Keyframes[DrawnStartIndex].TimeSeconds == M_RenderTime)
	{
		return false;
	}
	// The drawn segment ends before the correction: the correction leaves it alone. Otherwise the correction
	// replaces the segment's end, or gives a held value a new place to go to.
	const bool bHasNext = DrawnStartIndex < M_Keyframes.Num() - 1;
	return not (bHasNext && M_Keyframes[DrawnStartIndex + 1].TimeSeconds < CorrectionTime);
}

ERTSPredictionApplyResult FRTSMoveTimeline::CheckPrediction(const FRTSMovePrediction& Prediction) const
{
	if (not RTSMoveTimelinePrivate::GetIsUsablePrediction(Prediction))
	{
		return ERTSPredictionApplyResult::RejectedInvalid;
	}
	if (not bM_HasSequence)
	{
		return ERTSPredictionApplyResult::Applied;
	}
	// The epoch goes before the sequence number, and before the teleport flag: a late prediction of an older
	// stay must not wipe a newer one, flagged or not.
	const bool bIsNewer = Prediction.Epoch == M_LastEpoch
		                      ? GetIsSequenceNewer(Prediction.Sequence, M_LastSequence)
		                      : GetIsEpochNewer(Prediction.Epoch, M_LastEpoch);
	return bIsNewer ? ERTSPredictionApplyResult::Applied : ERTSPredictionApplyResult::IgnoredStale;
}

bool FRTSMoveTimeline::GetStartsAfresh(const FRTSMovePrediction& Prediction) const
{
	return Prediction.bIsTeleport || (bM_HasSequence && Prediction.Epoch != M_LastEpoch);
}

ERTSPredictionApplyResult FRTSMoveTimeline::StorePrediction(const FRTSMovePrediction& Prediction)
{
	bool bDroppedNeeded = false;
	for (int32 Index = 0; Index < Prediction.NumKeyframes; ++Index)
	{
		const ERTSKeyframeAddResult Result = Index == 0
			                                     ? CorrectFrom(Prediction.Keyframes[Index])
			                                     : AddKeyframe(Prediction.Keyframes[Index]);
		bDroppedNeeded = bDroppedNeeded || Result == ERTSKeyframeAddResult::AddedDroppedNeeded;
	}
	M_LastSequence = Prediction.Sequence;
	M_LastEpoch = Prediction.Epoch;
	bM_HasSequence = true;
	return bDroppedNeeded ? ERTSPredictionApplyResult::AppliedDroppedNeeded : ERTSPredictionApplyResult::Applied;
}

bool FRTSMoveTimeline::GetNeedsBlend(const FRTSMovePrediction& Prediction, const double BlendEndTime) const
{
	const double FirstTime = Prediction.Keyframes[0].TimeSeconds;
	if (not (FirstTime < BlendEndTime))
	{
		return false;
	}
	// The moment the prediction takes over from what is held: where a jump would show.
	const double JumpTime = FMath::Max(FirstTime, M_RenderTime);
	const FRTSMoveSample Held = Evaluate(JumpTime);
	const FRTSMoveSample Corrected = RTSMoveTimelinePrivate::EvaluatePrediction(Prediction, JumpTime);
	const double JumpCm = FVector::Dist(Corrected.Position, Held.Position);
	const float TurnDegrees = FMath::Abs(FRotator3f::NormalizeAxis(Corrected.YawDegrees - Held.YawDegrees));
	return JumpCm > BlendMinJumpCm || TurnDegrees > BlendMinTurnDegrees;
}

ERTSPredictionApplyResult FRTSMoveTimeline::BlendIn(const FRTSMovePrediction& Prediction, const double BlendEndTime)
{
	using namespace RTSMoveTimelinePrivate;
	const FRTSMoveKeyframe DrawnKeyframe = MakeKeyframeOf(M_RenderTime, Evaluate(M_RenderTime));
	const FRTSMoveKeyframe BlendEndKeyframe = MakeKeyframeOf(BlendEndTime,
	                                                         EvaluatePrediction(Prediction, BlendEndTime));
	bool bDroppedNeeded = CorrectFrom(DrawnKeyframe) == ERTSKeyframeAddResult::AddedDroppedNeeded;
	bDroppedNeeded = AddKeyframe(BlendEndKeyframe) == ERTSKeyframeAddResult::AddedDroppedNeeded || bDroppedNeeded;
	for (int32 Index = 0; Index < Prediction.NumKeyframes; ++Index)
	{
		if (Prediction.Keyframes[Index].TimeSeconds > BlendEndTime)
		{
			bDroppedNeeded = AddKeyframe(Prediction.Keyframes[Index]) == ERTSKeyframeAddResult::AddedDroppedNeeded
				|| bDroppedNeeded;
		}
	}
	M_LastSequence = Prediction.Sequence;
	M_LastEpoch = Prediction.Epoch;
	bM_HasSequence = true;
	return bDroppedNeeded ? ERTSPredictionApplyResult::AppliedDroppedNeeded : ERTSPredictionApplyResult::Applied;
}

ERTSPredictionApplyResult FRTSMoveTimeline::ApplyPrediction(const FRTSMovePrediction& Prediction,
                                                            const double RenderTime, const double MinBlendSeconds)
{
	const ERTSPredictionApplyResult CheckResult = CheckPrediction(Prediction);
	if (CheckResult != ERTSPredictionApplyResult::Applied)
	{
		return CheckResult;
	}
	NoteRenderTime(RenderTime);
	if (GetStartsAfresh(Prediction))
	{
		M_Keyframes.Reset();
	}
	if (M_Keyframes.IsEmpty() || not bM_HasRenderTime)
	{
		return StorePrediction(Prediction);
	}
	const bool bCanBlend = MinBlendSeconds > 0.0 && FMath::IsFinite(MinBlendSeconds);
	if (bCanBlend && GetNeedsBlend(Prediction, M_RenderTime + MinBlendSeconds))
	{
		return BlendIn(Prediction, M_RenderTime + MinBlendSeconds);
	}
	if (GetCorrectionRewritesDrawnSegment(Prediction.Keyframes[0].TimeSeconds))
	{
		// Pin what is drawn right now as a keyframe, so the past of the drawn path stays where it was shown.
		CorrectFrom(RTSMoveTimelinePrivate::MakeKeyframeOf(M_RenderTime, Evaluate(M_RenderTime)));
	}
	return StorePrediction(Prediction);
}

ERTSPredictionApplyResult FRTSMoveTimeline::ApplySentPrediction(const FRTSMovePrediction& Prediction)
{
	const ERTSPredictionApplyResult CheckResult = CheckPrediction(Prediction);
	if (CheckResult != ERTSPredictionApplyResult::Applied)
	{
		return CheckResult;
	}
	if (GetStartsAfresh(Prediction))
	{
		M_Keyframes.Reset();
	}
	return StorePrediction(Prediction);
}

FRTSMoveSample FRTSMoveTimeline::Evaluate(const double TimeSeconds) const
{
	if (M_Keyframes.IsEmpty() || not FMath::IsFinite(TimeSeconds))
	{
		return FRTSMoveSample();
	}
	const int32 StartIndex = M_Keyframes.FindLastAtOrBefore(TimeSeconds);
	if (StartIndex == INDEX_NONE)
	{
		FRTSMoveSample Sample = RTSMoveTimelinePrivate::MakeHeldSample(M_Keyframes[0]);
		Sample.bIsBeforeFirst = true;
		return Sample;
	}
	const int32 LastIndex = M_Keyframes.Num() - 1;
	if (StartIndex == LastIndex)
	{
		// The prediction ends here. The unit is held, not moved on along its last velocity: the end is where the
		// host expects the unit to stop or turn, and a guess past it would have to be pulled back.
		FRTSMoveSample Sample = RTSMoveTimelinePrivate::MakeHeldSample(M_Keyframes[LastIndex]);
		Sample.bIsPastLast = TimeSeconds > M_Keyframes[LastIndex].TimeSeconds;
		return Sample;
	}
	return RTSMoveTimelinePrivate::MakeSampleBetween(M_Keyframes[StartIndex], M_Keyframes[StartIndex + 1],
	                                                 TimeSeconds);
}

int32 FRTSMoveTimeline::PruneOlderThan(const double TimeSeconds, const double MarginSeconds)
{
	NoteRenderTime(TimeSeconds);
	return RemoveKeyframesBeforeSegmentOf(TimeSeconds - FMath::Max(MarginSeconds, 0.0));
}
