// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Game/Net/Keyframes/RTSKeyframeRing.h"

/**
 * @brief A value that changes in steps at host times and is never interpolated (ammo, stance, a flag): the client
 * reads it at the same render time as movement, so a step shows together with the movement it belongs to.
 * ValueType needs a default constructor and a copy. Holds its steps inline and never allocates.
 */
template <typename ValueType, int32 InCapacity = 4>
struct TRTSStepTimeline
{
	struct FStep
	{
		double TimeSeconds = 0.0;
		ValueType Value = ValueType();
	};

	/** @return Whether the step was stored; a step older than the newest is refused and reported. */
	ERTSKeyframeAddResult AddStep(const double TimeSeconds, const ValueType& Value)
	{
		FStep Step;
		Step.TimeSeconds = TimeSeconds;
		Step.Value = Value;
		return M_Steps.Add(Step);
	}

	/** Drops every step at or after TimeSeconds, then adds this one. A time that is not finite drops nothing. */
	ERTSKeyframeAddResult CorrectFrom(const double TimeSeconds, const ValueType& Value)
	{
		if (not FMath::IsFinite(TimeSeconds))
		{
			return ERTSKeyframeAddResult::RejectedInvalid;
		}
		M_Steps.RemoveAtOrAfter(TimeSeconds);
		return AddStep(TimeSeconds, Value);
	}

	/**
	 * @brief The value of the newest step at or before TimeSeconds; before the oldest step the oldest value.
	 * @return False when no step is held; OutValue is left alone then.
	 */
	bool Evaluate(const double TimeSeconds, ValueType& OutValue) const
	{
		if (M_Steps.IsEmpty())
		{
			return false;
		}
		const int32 StepIndex = M_Steps.FindLastAtOrBefore(TimeSeconds);
		OutValue = M_Steps[FMath::Max(StepIndex, 0)].Value;
		return true;
	}

	/** Drops the steps no moment from TimeSeconds - MarginSeconds on can need. @return How many were dropped. */
	int32 PruneOlderThan(const double TimeSeconds, const double MarginSeconds)
	{
		const int32 CurrentStepIndex = M_Steps.FindLastAtOrBefore(TimeSeconds - FMath::Max(MarginSeconds, 0.0));
		if (CurrentStepIndex == INDEX_NONE || CurrentStepIndex == 0)
		{
			return 0;
		}
		M_Steps.RemoveOldest(CurrentStepIndex);
		return CurrentStepIndex;
	}

	void Reset() { M_Steps.Reset(); }
	int32 GetNumSteps() const { return M_Steps.Num(); }

private:
	TRTSKeyframeRing<FStep, InCapacity> M_Steps;
};
