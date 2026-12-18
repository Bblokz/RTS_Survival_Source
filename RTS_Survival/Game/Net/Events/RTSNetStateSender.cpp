// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSNetStateSender.h"

bool FRTSNetStateSender::Set(const FRTSNetEvent& Event)
{
	if (Event.Priority() != ERTSNetPriority::State || not FRTSNetEventWire::Valid(Event))
	{
		return false;
	}
	if (Event.Type == ERTSNetEventType::Look && (not FMath::IsPowerOfTwo(Event.Body[0])
		|| (Event.Body[0] == 128 && Event.Body[1] == 3)))
	{
		return false;
	}
	FRow& Row = M_Rows.FindOrAdd(FRTSNetStateKey(Event));
	const FRTSNetEvent& Previous = Row.Value;
	if (Previous.Size == Event.Size && Previous.Generation == Event.Generation)
	{
		const bool bYaw = Event.Type == ERTSNetEventType::SoldierState && (Event.Body[0] & 4);
		const int32 Turn = int8(uint8(Event.Body[1] - Previous.Body[1]));
		const bool bSmallTurn = bYaw && FMath::Abs(Turn) * 360 < 6 * 256 && Previous.Body[0] == Event.Body[0]
			&& FMemory::Memcmp(Previous.Body + 2, Event.Body + 2, Event.Size - 2) == 0;
		if (bSmallTurn || FMemory::Memcmp(Previous.Body, Event.Body, Event.Size) == 0)
		{
			return true;
		}
	}
	Row.Value = Event;
	Row.bDirty = true;
	Row.bInRing = false;
	return true;
}

void FRTSNetStateSender::Forget(const FRTSNetAddress Address)
{
	for (auto Iterator = M_Rows.CreateIterator(); Iterator; ++Iterator)
	{
		if (Iterator.Key().Address == Address.Key())
		{
			Iterator.RemoveCurrent();
		}
	}
}

void FRTSNetStateSender::MarkAllDirty()
{
	for (auto& Pair : M_Rows)
	{
		Pair.Value.bDirty = true;
		Pair.Value.bInRing = false;
	}
}

void FRTSNetStateSender::Prepare(const FRTSNetEventFrame& Frame)
{
	M_Stamp = Frame.StampMs;
	for (auto& Pair : M_Rows)
	{
		FRow& Row = Pair.Value;
		const bool bLook = Pair.Key.Type == ERTSNetEventType::Look;
		const bool bSlow = bLook && Pair.Key.Field == uint8(ERTSNetLookField::Shield);
		const bool bLimited = Pair.Key.Type == ERTSNetEventType::SoldierState
			|| (bLook && Pair.Key.Field == uint8(ERTSNetLookField::Health));
		const uint32 MinimumMs = bSlow ? 200 : (bLimited ? 100 : 0);
		const uint32 Interval = Row.bInRing ? FMath::Max(MinimumMs, Frame.ResendMs) : MinimumMs;
		Row.bDue = Row.bDirty && (not Row.bSent || M_Stamp - Row.LastStamp >= Interval);
	}
}

bool FRTSNetStateSender::Stage(const ERTSNetBatchEntryKind Kind, FRTSNetMoveBatchWriter& Writer)
{
	M_Staged.Reset();
	uint8 Bytes[FRTSNetEventWire::MaxEntryBytes];
	for (const auto& Pair : M_Rows)
	{
		if (not Pair.Value.bDue || Pair.Value.Value.BatchKind() != Kind)
		{
			continue;
		}
		const int32 Size = FRTSNetEventWire::Write(Pair.Value.Value, M_Stamp, Bytes);
		if (not Writer.TryAppendEntry(Bytes, Size))
		{
			break;
		}
		M_Staged.Add(Pair.Key);
	}
	return not M_Staged.IsEmpty();
}

void FRTSNetStateSender::Commit(const uint16 Number, FRTSNetEventStats& Stats)
{
	FSlot& Slot = M_Ring[Number % FRTSNetSentBatchRing::Capacity];
	Slot.Keys = M_Staged;
	Slot.Number = Number;
	for (const FRTSNetStateKey& Key : M_Staged)
	{
		FRow& Row = M_Rows.FindChecked(Key);
		Row.bDue = false;
		Row.bSent = true;
		Row.bInRing = true;
		Row.Batch = Number;
		Row.LastStamp = M_Stamp;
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
	for (const FRTSNetStateKey& Key : Slot.Keys)
	{
		FRow* const Row = M_Rows.Find(Key);
		if (Row != nullptr && Row->bInRing && Row->Batch == Slot.Number)
		{
			Row->bInRing = false;
			Row->bDirty = not bAck;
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
	int32 Count = 0;
	for (const auto& Pair : M_Rows)
	{
		Count += Pair.Value.bDirty ? 1 : 0;
	}
	return Count;
}
