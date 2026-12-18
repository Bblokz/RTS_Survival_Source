// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Game/Net/State/RTSNetMoveBatch.h"

/** Counters of the soldier batches a client kept for later. */
struct FRTSNetHeldSoldierBatchesStats
{
	int64 Held = 0;
	// Left because the time was up, or because a newer batch needed the place of the oldest.
	int64 Expired = 0;
	int64 PushedOut = 0;
	// Too large to be a batch, or without bytes: never kept.
	int64 Refused = 0;
};

/**
 * @brief Client side: the newest soldier movement batches that arrived before the roster message they were
 * built under (FRTSNetRosterGeneration). Such a batch cannot be read yet: what its slots mean is still under
 * way. It is kept here, and its owner reads it once that message arrived, so a soldier that was just shown or
 * added stands where the host has it without waiting for the host to send it again.
 * The batches are kept in the order they arrived, at most MaxBatches of them and each for at most HoldSeconds:
 * by then the host has sent their soldiers again, since a batch that is kept is not acknowledged.
 * Pure. Takes no memory before the first batch is kept.
 */
class FRTSNetHeldSoldierBatches
{
public:
	static constexpr int32 MaxBatches = 8;
	static constexpr double HoldSeconds = 1.0;

	struct FBatch
	{
		// As the batch came off the network behind its header: the generation byte, then the entries.
		uint8 EntryBytes[FRTSNetMoveBatch::MaxBatchBytes] = {};
		int32 NumEntryBytes = 0;
		int32 NumEntries = 0;
		uint32 StampMs = 0;
		// The host's time base the stamp is of, from the header of the batch.
		uint8 ClockEpoch = 0;
		double HeldAtSeconds = 0.0;
	};

	/**
	 * @brief Keeps a copy of one batch. When MaxBatches are kept, the oldest leaves for it.
	 * @return False for bytes that are no batch; nothing is kept then.
	 */
	bool Hold(const uint8* EntryBytes, int32 NumEntryBytes, int32 NumEntries, uint32 StampMs, double NowSeconds,
	          uint8 ClockEpoch = 0);
	/** @brief Drops the batches that were kept for longer than HoldSeconds. */
	void Expire(double NowSeconds);
	/** @brief Drops every batch: the roster or the clock started anew. */
	void Reset() { M_Batches.Reset(); }

	int32 Num() const { return M_Batches.Num(); }
	/** @param Index From zero for the batch that arrived first. */
	const FBatch& Get(const int32 Index) const { return M_Batches[Index]; }
	void RemoveAt(const int32 Index) { M_Batches.RemoveAt(Index, 1, EAllowShrinking::No); }
	const FRTSNetHeldSoldierBatchesStats& GetStats() const { return M_Stats; }

private:
	TArray<FBatch> M_Batches;
	FRTSNetHeldSoldierBatchesStats M_Stats;
};
