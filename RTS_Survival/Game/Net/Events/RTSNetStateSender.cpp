// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTS_Survival/Game/Net/Events/RTSNetStateSender.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetFightPose.h"
#include "RTS_Survival/Game/Net/Smoke/RTSNetSmokeFight.h"

bool FRTSNetStateSender::Set(const FRTSNetEvent& Event, bool* bDeferredTurn)
{
	if (bDeferredTurn)
	{
		*bDeferredTurn = false;
	}
	FRow* Existing = nullptr;
	// An unchanged, previously validated poll result needs no second wire decode.
	if (Event.Size && Event.Size <= Event.Capacity &&
		(Event.Type == ERTSNetEventType::SoldierState || Event.Type == ERTSNetEventType::MountAim ||
		(Event.Type == ERTSNetEventType::Look && Event.SubKey() != uint8(ERTSNetLookField::Timer))))
	{
		Existing = M_Rows.Find(FRTSNetStateKey(Event));
		if (Existing && Existing->Value.Size == Event.Size && Existing->Value.Generation == Event.Generation)
		{
			constexpr uint8 YawFlag = 128;
			const bool bIgnoreYaw = Event.Type == ERTSNetEventType::MountAim && (Event.Body[0] & YawFlag)
				&& (not Existing->bDirty || Existing->bInRing);
			if (FMemory::Memcmp(Existing->Value.Body, Event.Body, Event.Size - int32(bIgnoreYaw)) == 0)
			{
				return true;
			}
		}
	}
	if (Event.Priority() != ERTSNetPriority::State || not FRTSNetEventWire::Valid(Event))
	{
		return false;
	}
	if (Event.Type == ERTSNetEventType::Look && (not FMath::IsPowerOfTwo(Event.Body[0])
		|| (Event.Body[0] == 128 && not FMath::IsPowerOfTwo(Event.Body[1]))))
	{
		return false;
	}
	const FRTSNetStateKey Key(Event);
	FRow& Row = Existing ? *Existing : M_Rows.FindOrAdd(Key);
	const FRTSNetEvent& Previous = Row.Value;
	// Once a change warrants a send, carry even the last few degrees into the waiting batch.
	if ((not Row.bDirty || Row.bInRing) && Previous.Size == Event.Size && Previous.Generation == Event.Generation)
	{
		const bool bTimer = Event.Type == ERTSNetEventType::Look && Event.SubKey() == uint8(ERTSNetLookField::Timer);
		constexpr uint32 CheckMs = 1000;
		constexpr int32 ValueOffset = 4;
		if (bTimer && Event.StampMs - Row.LastStamp < CheckMs
			&& FMemory::Memcmp(Previous.Body, Event.Body, ValueOffset) == 0
			&& FMemory::Memcmp(Previous.Body + ValueOffset + 1, Event.Body + ValueOffset + 1, 2) == 0
			&& (Event.Body[5] || Event.Body[6]))
		{
			Row.Value = Event;
			return true;
		}
		const bool bYaw = Event.Type == ERTSNetEventType::SoldierState && (Event.Body[0] & 4);
		const int32 Turn = int8(uint8(Event.Body[1] - Previous.Body[1]));
		const bool bSmallTurn = bYaw && FMath::Max(M_Stamp, Event.StampMs) - Row.LastStamp < CheckMs
			&& FMath::Abs(Turn) * 360 < 6 * 256 && Previous.Body[0] == Event.Body[0]
			&& FMemory::Memcmp(Previous.Body + 2, Event.Body + 2, Event.Size - 2) == 0;
		if (bSmallTurn && bDeferredTurn)
		{
			*bDeferredTurn = true;
		}
		if (bSmallTurn || ((not bTimer || Event.StampMs - Row.LastStamp < CheckMs || (not Event.Body[5] && not Event.Body[6]))
			&& FMemory::Memcmp(Previous.Body, Event.Body, Event.Size) == 0))
		{
			return true;
		}
	}
	Row.Value = Event;
	Row.Revision = ++M_NextRevision;
	M_Dirty.Add(Key);
	Row.bDirty = true;
	Row.bInRing = false;
	return true;
}

void FRTSNetStateSender::Forget(const FRTSNetAddress Address)
{
	// A volley can remove many sources in one pass. Only visit the bounded keys of this source.
	const auto Erase = [this](const FRTSNetStateKey& StateKey)
	{
		M_Dirty.Remove(StateKey);
		M_Rows.Remove(StateKey);
	};
	const uint64 Key = Address.Key();
	Erase(FRTSNetStateKey(Key, ERTSNetEventType::SoldierState, 0));
	for (uint8 Field = 0; Field < uint8(ERTSNetLookField::Count); ++Field)
	{
		Erase(FRTSNetStateKey(Key, ERTSNetEventType::Look, Field));
	}
	constexpr uint8 MountCount = 8;
	for (uint8 Mount = 0; Mount < MountCount; ++Mount)
	{
		Erase(FRTSNetStateKey(Key, ERTSNetEventType::MountAim, Mount));
	}
}

void FRTSNetStateSender::MarkAllDirty()
{
	for (auto& Pair : M_Rows)
	{
		Pair.Value.Revision = ++M_NextRevision;
		M_Dirty.Add(Pair.Key);
		Pair.Value.bDirty = true;
		Pair.Value.bInRing = false;
	}
}

void FRTSNetStateSender::Restart()
{
	M_Sources.Reset();
	M_Rows.Reset();
	M_Dirty.Reset();
	M_Staged.Reset();
	for (auto& Keys : M_Due)
	{
		Keys.Reset();
	}
	FMemory::Memzero(M_Cursor);
	M_StagedEnd = 0;
	// Revisions keep counting: a late ACK of a dropped row may never confirm its replacement.
	M_Pass = 0;
}

void FRTSNetStateSender::Prepare(const FRTSNetEventFrame& Frame)
{
	M_Stamp = Frame.StampMs;
	FMemory::Memzero(M_Cursor);
	for (auto& Keys : M_Due)
	{
		Keys.Reset();
	}
	for (const FRTSNetStateKey& Key : M_Dirty)
	{
		FRow& Row = M_Rows.FindChecked(Key);
		const bool bLook = Key.Type == ERTSNetEventType::Look;
		const bool bSlow = bLook && Key.Field == uint8(ERTSNetLookField::Shield);
		const bool bLimited = Key.Type == ERTSNetEventType::SoldierState
			|| (bLook && Key.Field == uint8(ERTSNetLookField::Health));
		const uint32 MinimumMs = bSlow ? 200 : (bLimited ? 100 : 0);
		const uint32 Interval = Row.bInRing ? FMath::Max(MinimumMs, Frame.ResendMs) : MinimumMs;
		Row.bDue = not Row.bSent || M_Stamp - Row.LastStamp >= Interval;
		if (Row.bDue)
		{
			M_Due[int32(Row.Value.BatchKind()) - FirstStateKind].Add(Key);
		}
	}
}

bool FRTSNetStateSender::Stage(const ERTSNetBatchEntryKind Kind, FRTSNetMoveBatchWriter& Writer)
{
	M_Staged.Reset();
	uint8 Bytes[FRTSNetEventWire::MaxEntryBytes];
	if (not HasDue(Kind))
	{
		return false;
	}
	M_StagedKind = int32(Kind) - FirstStateKind;
	const auto& Keys = M_Due[M_StagedKind];
	for (int32 Index = M_Cursor[M_StagedKind]; Index < Keys.Num(); ++Index)
	{
		const auto& Key = Keys[Index];
		const auto* const Row = M_Rows.Find(Key);
		if (not Row || not Row->bDue)
		{
			continue;
		}
		const int32 Size = FRTSNetEventWire::WriteValidated(Row->Value, M_Stamp, Bytes);
		if (not Writer.TryAppendEntry(Bytes, Size))
		{
			break;
		}
		M_Staged.Add(Key);
		M_StagedEnd = Index + 1;
	}
	return not M_Staged.IsEmpty();
}

void FRTSNetStateSender::Commit(const uint16 Number, FRTSNetEventStats& Stats)
{
	FSlot& Slot = M_Ring[Number % FRTSNetSentBatchRing::Capacity];
	if (M_Staged.IsEmpty())
	{
		return;
	}
	M_Cursor[M_StagedKind] = M_StagedEnd;
	Slot.Keys.Reset(M_Staged.Num());
	Slot.Number = Number;
	for (const FRTSNetStateKey& Key : M_Staged)
	{
		FRow& Row = M_Rows.FindChecked(Key);
		Slot.Keys.Add(FSent{Key, Row.Revision});
		Row.bDue = false;
		Row.bSent = true;
		Row.bInRing = true;
		Row.Batch = Number;
		Row.LastStamp = M_Stamp;
#if RTS_WITH_MAP_TESTS
		if (FRTSNetSmokeFight::bLoadCease && Row.Value.Type == ERTSNetEventType::SoldierState)
		{
			UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE SETTLE_SEND key=%llu stamp_ms=%u batch=%u combat=%s"),
				Row.Value.Address.Key(), M_Stamp, uint32(Number), *BytesToHex(Row.Value.Body, Row.Value.Size));
		}
		FRTSNetSmokeFight::ScenarioEvent(Row.Value);
		if (RTSNetFightPose::bTracing)
		{
			RTSNetFightPose::Sent(Row.Value, M_Stamp);
		}
#endif
		++Stats.Entries[uint8(Key.Type)];
		Stats.Bytes[uint8(Key.Type)] += Row.Value.Size + FRTSNetUnitIdWire::GetNumBytes(FRTSNetUnitId{Key.Address});
	}
	M_Staged.Reset();
}

void FRTSNetStateSender::FinishSlot(const uint16 Number, const bool bAck)
{
	FSlot& Slot = M_Ring[Number % FRTSNetSentBatchRing::Capacity];
	if (bAck && Slot.Number != Number)
	{
		return;
	}
	for (const FSent& Sent : Slot.Keys)
	{
		FRow* const Row = M_Rows.Find(Sent.Key);
		if (Row && Row->bInRing && Row->Revision == Sent.Revision && (bAck || Row->Batch == Slot.Number))
		{
			Row->bInRing = false;
			Row->bDirty = not bAck;
			if (bAck)
			{
				M_Dirty.Remove(Sent.Key);
			}
		}
	}
	Slot.Keys.Reset();
}

void FRTSNetStateSender::ReleaseBatchSlot(const uint16 Number)
{
	FinishSlot(Number, false);
}

void FRTSNetStateSender::NoteBatchesAcked(const FRTSNetAckedBatches& Acked)
{
	for (int32 Index = 0; Index < FMath::Min(Acked.Num, Acked.MaxBatches); ++Index)
	{
		FinishSlot(Acked.BatchNumbers[Index], true);
	}
}

int32 FRTSNetStateSender::Waiting() const
{
	return M_Dirty.Num();
}
