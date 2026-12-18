// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSNetHeldSoldierBatches.h"

bool FRTSNetHeldSoldierBatches::Hold(const uint8* EntryBytes, const int32 NumEntryBytes, const int32 NumEntries,
                                     const uint32 StampMs, const double NowSeconds, const uint8 ClockEpoch)
{
	if (EntryBytes == nullptr || NumEntryBytes <= 0 || NumEntryBytes > FRTSNetMoveBatch::MaxBatchBytes)
	{
		++M_Stats.Refused;
		return false;
	}
	Expire(NowSeconds);
	if (M_Batches.Num() >= MaxBatches)
	{
		// The newest batches are the ones worth reading later: the oldest leaves.
		M_Batches.RemoveAt(0, 1, EAllowShrinking::No);
		++M_Stats.PushedOut;
	}
	if (M_Batches.Max() < MaxBatches)
	{
		M_Batches.Reserve(MaxBatches);
	}
	FBatch& Batch = M_Batches.AddDefaulted_GetRef();
	FMemory::Memcpy(Batch.EntryBytes, EntryBytes, NumEntryBytes);
	Batch.NumEntryBytes = NumEntryBytes;
	Batch.NumEntries = NumEntries;
	Batch.StampMs = StampMs;
	Batch.ClockEpoch = ClockEpoch;
	Batch.HeldAtSeconds = NowSeconds;
	++M_Stats.Held;
	return true;
}

void FRTSNetHeldSoldierBatches::Expire(const double NowSeconds)
{
	// In the order they arrived: the first that may stay ends the search.
	int32 NumExpired = 0;
	while (NumExpired < M_Batches.Num() && NowSeconds - M_Batches[NumExpired].HeldAtSeconds > HoldSeconds)
	{
		++NumExpired;
	}
	if (NumExpired == 0)
	{
		return;
	}
	M_Batches.RemoveAt(0, NumExpired, EAllowShrinking::No);
	M_Stats.Expired += NumExpired;
}
