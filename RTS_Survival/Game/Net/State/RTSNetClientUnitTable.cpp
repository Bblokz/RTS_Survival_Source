// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSNetClientUnitTable.h"

ERTSPredictionApplyResult FRTSNetClientUnitTable::ApplyPrediction(const FRTSNetUnitId UnitId,
                                                                  const FRTSMovePrediction& Prediction,
                                                                  const bool bHasRenderTime, const double RenderTime,
                                                                  const double NowSeconds)
{
	if (not UnitId.GetIsValid() || Prediction.GetIsEmpty())
	{
		++M_Stats.PredictionsRejected;
		return ERTSPredictionApplyResult::RejectedInvalid;
	}
	int32 UnitIndex = FindUnitIndex(UnitId);
	if (UnitIndex == INDEX_NONE)
	{
		UnitIndex = M_Units.AddDefaulted();
		FRTSNetClientUnit& NewUnit = M_Units[UnitIndex];
		NewUnit.UnitId = UnitId;
		NewUnit.UnboundSinceSeconds = NowSeconds;
		M_IndexOfUnit.Add(UnitId, UnitIndex);
		++M_NumNeverBound;
	}
	FRTSNetClientUnit& Unit = M_Units[UnitIndex];
	const bool bIsNewStay = Unit.Timeline.GetIsEmpty() || Prediction.Epoch != Unit.Timeline.GetLastEpoch();
	const double AppliedRenderTime = bHasRenderTime ? RenderTime : Prediction.Keyframes[0].TimeSeconds;
	const ERTSPredictionApplyResult Result = Unit.Timeline.ApplyPrediction(Prediction, AppliedRenderTime);
	const bool bWasTakenOver = Result == ERTSPredictionApplyResult::Applied
		|| Result == ERTSPredictionApplyResult::AppliedDroppedNeeded;
	if (bWasTakenOver && (Prediction.bIsTeleport || bIsNewStay))
	{
		Unit.bHasJumpPending = true;
		Unit.JumpAtHostSeconds = Prediction.Keyframes[0].TimeSeconds;
	}
	M_Stats.PredictionsApplied += Result == ERTSPredictionApplyResult::Applied ? 1 : 0;
	M_Stats.PredictionsDroppedNeeded += Result == ERTSPredictionApplyResult::AppliedDroppedNeeded ? 1 : 0;
	M_Stats.PredictionsStale += Result == ERTSPredictionApplyResult::IgnoredStale ? 1 : 0;
	M_Stats.PredictionsRejected += Result == ERTSPredictionApplyResult::RejectedInvalid ? 1 : 0;
	return Result;
}

ERTSNetClientBindChange FRTSNetClientUnitTable::NoteActorLookup(const int32 UnitIndex, const bool bIsActorThere,
                                                                const double NowSeconds)
{
	if (not M_Units.IsValidIndex(UnitIndex))
	{
		return ERTSNetClientBindChange::None;
	}
	FRTSNetClientUnit& Unit = M_Units[UnitIndex];
	if (Unit.bIsBound == bIsActorThere)
	{
		return ERTSNetClientBindChange::None;
	}
	Unit.bIsBound = bIsActorThere;
	if (bIsActorThere)
	{
		M_NumNeverBound -= Unit.bWasEverBound ? 0 : 1;
		Unit.bWasEverBound = true;
		++M_Stats.UnitsBound;
		return ERTSNetClientBindChange::Bound;
	}
	Unit.UnboundSinceSeconds = NowSeconds;
	Unit.BoundObject.Reset();
	++M_Stats.UnitsLost;
	return ERTSNetClientBindChange::Lost;
}

void FRTSNetClientUnitTable::RemoveUnitAt(const int32 UnitIndex)
{
	const FRTSNetClientUnit& Unit = M_Units[UnitIndex];
	M_NumNeverBound -= Unit.bWasEverBound ? 0 : 1;
	M_IndexOfUnit.Remove(Unit.UnitId);
	const int32 LastIndex = M_Units.Num() - 1;
	if (UnitIndex != LastIndex)
	{
		// The last unit takes the place of the removed one.
		M_IndexOfUnit.Add(M_Units[LastIndex].UnitId, UnitIndex);
	}
	M_Units.RemoveAtSwap(UnitIndex, 1, EAllowShrinking::No);
}

int32 FRTSNetClientUnitTable::RemoveExpired(const double NowSeconds)
{
	int32 NumRemoved = 0;
	for (int32 UnitIndex = M_Units.Num() - 1; UnitIndex >= 0; --UnitIndex)
	{
		const FRTSNetClientUnit& Unit = M_Units[UnitIndex];
		// Only a unit whose actor was there and went away: one that never had an actor may still get it.
		const bool bIsExpired = not Unit.bIsBound && Unit.bWasEverBound
			&& NowSeconds - Unit.UnboundSinceSeconds > UnboundExpirySeconds;
		if (not bIsExpired)
		{
			continue;
		}
		RemoveUnitAt(UnitIndex);
		++NumRemoved;
		++M_Stats.UnitsExpired;
	}
	while (M_NumNeverBound > MaxUnitsNeverBound)
	{
		int32 LongestWaiting = INDEX_NONE;
		for (int32 UnitIndex = 0; UnitIndex < M_Units.Num(); ++UnitIndex)
		{
			const FRTSNetClientUnit& Unit = M_Units[UnitIndex];
			const bool bWaitsLonger = LongestWaiting == INDEX_NONE
				|| Unit.UnboundSinceSeconds < M_Units[LongestWaiting].UnboundSinceSeconds;
			if (not Unit.bWasEverBound && bWaitsLonger)
			{
				LongestWaiting = UnitIndex;
			}
		}
		if (LongestWaiting == INDEX_NONE)
		{
			break;
		}
		RemoveUnitAt(LongestWaiting);
		++NumRemoved;
		++M_Stats.UnitsPushedOut;
	}
	return NumRemoved;
}

void FRTSNetClientUnitTable::ResetTimelines()
{
	for (FRTSNetClientUnit& Unit : M_Units)
	{
		Unit.Timeline.Reset();
		Unit.bHasJumpPending = false;
	}
}

int32 FRTSNetClientUnitTable::FindUnitIndex(const FRTSNetUnitId UnitId) const
{
	const int32* const UnitIndex = M_IndexOfUnit.Find(UnitId);
	return UnitIndex != nullptr ? *UnitIndex : INDEX_NONE;
}
