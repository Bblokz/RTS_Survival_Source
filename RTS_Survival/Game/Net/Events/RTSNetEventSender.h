// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "RTS_Survival/Game/Net/Events/RTSNetEventWire.h"
#include "RTS_Survival/Game/Net/State/RTSNetAckWindow.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

struct FRTSNetEventStats
{
	int64 Bytes[uint8(ERTSNetEventType::Count)] = {};
	int64 Entries[uint8(ERTSNetEventType::Count)] = {};
	int64 BudgetBytes = 0;
	int64 BurstCopyBytes = 0;
	double PollSeconds = 0.;
#if RTS_WITH_MAP_TESTS
	double PostMovementSeconds = 0.;
	double CopySeconds = 0.;
#endif
	double UnitSeconds = 0.;
	double SquadSeconds = 0.;
	int64 Expired = 0;
	int64 Resends = 0;
	int64 Resets = 0;
};

struct FRTSNetEventFrame
{
	uint32 StampMs = 0;
	uint64 Frame = 0;
	uint32 ResendMs = 60;
	uint8 Generation = 0;
	int32 Copies = 2;

	static uint32 RetryMs(const double RoundTripSeconds)
	{
		return uint32(FMath::Clamp(FMath::RoundToInt(1500 * RoundTripSeconds + 30), 60, 400));
	}
};

/** @brief A refused batch changes no delivery state. Commit only after the channel takes the entire payload. */
class FRTSNetEventSender
{
public:
	static constexpr int32 MaxWaiting = 4096;
	static constexpr int32 MaxSequences = 24;
	static constexpr int32 Window = 2048;

	bool Add(FRTSNetEvent Event);
	void BeginFrame(const FRTSNetEventFrame& Frame);
	uint8 BatchGeneration(ERTSNetPriority Priority) const;
	/**
	 * @brief Fill an already numbered batch with one priority.
	 * @param Priority Pass relative to movement and LW.
	 * @param Writer Channel scratch including generation.
	 * @return Whether anything was staged.
	 */
	bool Stage(ERTSNetPriority Priority, FRTSNetMoveBatchWriter& Writer);
	void Commit(uint16 BatchNumber);
	void ReleaseBatchSlot(uint16 Number);
	void NoteBatchesAcked(const FRTSNetAckedBatches& Acked);
	bool NeedsReset() const;
	void Reset(bool bKeepDeaths = false);
	void RequestReset() { bM_Reset = not bM_DrainingDeaths; }
	int32 Waiting() const;
	bool HasDue(ERTSNetPriority Priority) const { return M_Ready[uint8(Priority)].Count > 0; }
	FRTSNetEventStats Stats;
	TArray<FRTSNetEvent> DeliveredFacets;
	TArray<FRTSNetEvent> ExpiredFacets;

private:
	struct FPending
	{
		FRTSNetEvent Event;
		uint64 LastFrame = 0;
		uint32 LastStamp = 0;
		uint32 Serial = 0;
		int32 Sends = 0;
		uint32 Lifetime = 0;
		ERTSNetPriority Priority = ERTSNetPriority::Assured;
		bool bAcked = false;
	};

	struct FBatch
	{
		uint32 Serials[MaxSequences] = {};
		uint16 Number = 0;
		int32 Count = 0;
	};

	struct FStaged
	{
		int32 Index = 0;
		int32 Bytes = 0;
	};

	// Rebuilt alongside compaction. Only Commit advances a pass, so refusal needs no rollback.
	struct FReady
	{
		int32 First = 0;
		int32 Count = 0;
	};
	FReady M_Ready[uint8(ERTSNetPriority::Cosmetic) + 1];
	void ScheduleCheck(const FPending& Pending);
	void IncludeIfDue(const FPending& Pending, int32 Index);
	bool Due(const FPending& Pending) const;
	void Ack(const FBatch& Batch);
	FRTSNetEventFrame M_Frame;
	TArray<FPending> M_Pending;
	TArray<FStaged> M_Staged;
	FBatch M_Ring[FRTSNetSentBatchRing::Capacity];
	uint32 M_NextSerial = 0;
	uint32 M_FirstSerial = 0;
	// Sleep only when every remaining entry is waiting for its retry or expiration.
	uint32 M_LastCheckMs = 0;
	uint32 M_NextCheckInMs = 0;
	int32 M_Assured = 0;
	bool bM_Reset = false;
	bool bM_DrainingDeaths = false;
};
