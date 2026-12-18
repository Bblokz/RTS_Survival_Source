// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSNetClientSoldierTable.h"

#include "RTS_Survival/Game/Net/State/RTSNetMoveEntry.h"

bool FRTSNetClientSoldierTable::AddSoldier(const FRTSNetSquadSlotId SlotId, const uint16 ClassIndex)
{
	const FRTSNetUnitId UnitId = SlotId.ToUnitId();
	if (not UnitId.GetIsValid() || M_IndexOfSoldier.Contains(UnitId))
	{
		return false;
	}
	const int32 Index = M_Soldiers.AddDefaulted();
	M_Soldiers[Index].SlotId = SlotId;
	M_Soldiers[Index].ClassIndex = ClassIndex;
	M_IndexOfSoldier.Add(UnitId, Index);
	return true;
}

bool FRTSNetClientSoldierTable::RemoveSoldier(const FRTSNetSquadSlotId SlotId)
{
	const int32 Index = FindIndex(SlotId);
	if (Index == INDEX_NONE)
	{
		return false;
	}
	M_IndexOfSoldier.Remove(SlotId.ToUnitId());
	const int32 LastIndex = M_Soldiers.Num() - 1;
	if (Index != LastIndex)
	{
		// The last soldier takes the place of the removed one.
		M_IndexOfSoldier.Add(M_Soldiers[LastIndex].SlotId.ToUnitId(), Index);
	}
	M_Soldiers.RemoveAtSwap(Index, 1, EAllowShrinking::No);
	return true;
}

int32 FRTSNetClientSoldierTable::FindIndex(const FRTSNetSquadSlotId SlotId) const
{
	const int32* const Index = M_IndexOfSoldier.Find(SlotId.ToUnitId());
	return Index != nullptr ? *Index : INDEX_NONE;
}

void FRTSNetClientSoldierTable::ApplyPrediction(FRTSNetClientSoldier& Soldier, const FRTSMovePrediction& Prediction,
                                                const bool bHasRenderTime, const double RenderTime)
{
	if (Prediction.GetIsEmpty())
	{
		++M_Stats.PredictionsRejected;
		return;
	}
	const bool bIsNewStay = Soldier.Timeline.GetIsEmpty() || Prediction.Epoch != Soldier.Timeline.GetLastEpoch();
	const double AppliedRenderTime = bHasRenderTime ? RenderTime : Prediction.Keyframes[0].TimeSeconds;
	const ERTSPredictionApplyResult Result = Soldier.Timeline.ApplyPrediction(Prediction, AppliedRenderTime);
	const bool bWasTakenOver = Result == ERTSPredictionApplyResult::Applied
		|| Result == ERTSPredictionApplyResult::AppliedDroppedNeeded;
	if (bWasTakenOver && (Prediction.bIsTeleport || bIsNewStay))
	{
		Soldier.bHasJumpPending = true;
		Soldier.JumpAtHostSeconds = Prediction.Keyframes[0].TimeSeconds;
	}
	M_Stats.PredictionsApplied += Result == ERTSPredictionApplyResult::Applied ? 1 : 0;
	M_Stats.PredictionsDroppedNeeded += Result == ERTSPredictionApplyResult::AppliedDroppedNeeded ? 1 : 0;
	M_Stats.PredictionsStale += Result == ERTSPredictionApplyResult::IgnoredStale ? 1 : 0;
	M_Stats.PredictionsRejected += Result == ERTSPredictionApplyResult::RejectedInvalid ? 1 : 0;
}

bool FRTSNetClientSoldierTable::ReadMoveBatch(const uint8* EntryBytes, const int32 NumEntryBytes, const int32 NumEntries,
                                              const FRTSWirePositionGrid& Grid, const uint32 BatchStampMs,
                                              const bool bHasRenderTime, const double RenderTime,
                                              const int64 BatchGeneration, const uint32 HeldGeneration)
{
	if (EntryBytes == nullptr || not Grid.GetIsInitialized())
	{
		++M_Stats.BatchesUnreadable;
		return false;
	}
	if (BatchGeneration > static_cast<int64>(HeldGeneration))
	{
		++M_Stats.BatchesAheadOfRoster;
		return false;
	}
	M_NumUnknownSquadIds = 0;
	bool bIsEverySlotHeld = true;
	int32 Offset = 0;
	for (int32 EntryIndex = 0; EntryIndex < NumEntries; ++EntryIndex)
	{
		FRTSNetUnitId UnitId;
		FRTSMovePrediction Prediction;
		int32 NumBytesRead = 0;
		// The reader never looks past the bytes it is given, whatever the entry claims to hold.
		if (not FRTSNetMoveEntry::TryRead(EntryBytes + Offset, NumEntryBytes - Offset, Grid, BatchStampMs, UnitId,
		                                  Prediction, NumBytesRead))
		{
			++M_Stats.BatchesUnreadable;
			return false;
		}
		Offset += NumBytesRead;
		++M_Stats.EntriesRead;
		FRTSNetSquadSlotId SlotId;
		const int32 Index = FRTSNetSquadSlotId::TryFromUnitId(UnitId, SlotId) ? FindIndex(SlotId) : INDEX_NONE;
		if (Index == INDEX_NONE)
		{
			++M_Stats.EntriesForUnknownSlot;
			NoteUnknownSquad(SlotId.SquadId);
			bIsEverySlotHeld = false;
			continue;
		}
		FRTSNetClientSoldier& Soldier = M_Soldiers[Index];
		if (Soldier.bIsHidden || BatchGeneration < static_cast<int64>(Soldier.SinceGeneration))
		{
			++M_Stats.EntriesOfEarlierRoster;
			continue;
		}
		ApplyPrediction(Soldier, Prediction, bHasRenderTime, RenderTime);
	}
	// Bytes behind the last entry: the header counted fewer entries than were written. Whose keyframes those
	// bytes hold is not known, so the batch stays unanswered and the host sends all its soldiers again.
	const bool bEndsWithLastEntry = Offset == NumEntryBytes;
	M_Stats.BatchesWithTrailingBytes += bEndsWithLastEntry ? 0 : 1;
	M_Stats.BatchesWithUnknownSlot += bIsEverySlotHeld ? 0 : 1;
	const bool bMayBeAcknowledged = bIsEverySlotHeld && bEndsWithLastEntry;
	M_Stats.BatchesRead += bMayBeAcknowledged ? 1 : 0;
	return bMayBeAcknowledged;
}

void FRTSNetClientSoldierTable::NoteUnknownSquad(const uint32 SquadId)
{
	const bool bIsNoted = MakeArrayView(M_UnknownSquadIds, M_NumUnknownSquadIds).Contains(SquadId);
	if (bIsNoted || M_NumUnknownSquadIds >= MaxUnknownSquadsOfBatch)
	{
		return;
	}
	M_UnknownSquadIds[M_NumUnknownSquadIds] = SquadId;
	++M_NumUnknownSquadIds;
}

void FRTSNetClientSoldierTable::ResetTimelines()
{
	for (FRTSNetClientSoldier& Soldier : M_Soldiers)
	{
		Soldier.Timeline.Reset();
		Soldier.bHasJumpPending = false;
	}
}
