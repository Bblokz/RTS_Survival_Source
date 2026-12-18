// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "RTSNetEventSender.h"

struct FRTSNetStateKey
{
	uint64 Address = 0;
	ERTSNetEventType Type = ERTSNetEventType::Look;
	uint8 Field = 0;

	explicit FRTSNetStateKey(const FRTSNetEvent& Event)
		: Address(Event.Address.Key()), Type(Event.Type), Field(Event.SubKey())
	{
	}

	bool operator==(const FRTSNetStateKey& Other) const
	{
		return Address == Other.Address && Type == Other.Type && Field == Other.Field;
	}

	friend uint32 GetTypeHash(const FRTSNetStateKey& Key)
	{
		return HashCombineFast(GetTypeHash(Key.Address), (uint32(Key.Type) << 8) | Key.Field);
	}
};

/** @brief Keep the latest value per mount, soldier or individual Look field until its own batch is confirmed. */
class FRTSNetStateSender
{
public:
	bool Set(const FRTSNetEvent& Event);
	void Forget(FRTSNetAddress Address);
	void MarkAllDirty();
	void Prepare(const FRTSNetEventFrame& Frame);
	bool Stage(ERTSNetBatchEntryKind Kind, FRTSNetMoveBatchWriter& Writer);
	void Commit(uint16 Number, FRTSNetEventStats& Stats);
	void ReleaseBatchSlot(uint16 Number);
	void NoteBatchesAcked(const FRTSNetAckedBatches& Acked);
	int32 Waiting() const;

private:
	struct FRow
	{
		FRTSNetEvent Value;
		uint32 LastStamp = 0;
		uint16 Batch = 0;
		bool bSent = false;
		bool bDirty = true;
		bool bInRing = false;
		bool bDue = false;
	};

	struct FSlot
	{
		TArray<FRTSNetStateKey> Keys;
		uint16 Number = 0;
	};

	void FinishSlot(uint16 Number, bool bAck);
	TMap<FRTSNetStateKey, FRow> M_Rows;
	TArray<FRTSNetStateKey> M_Staged;
	FSlot M_Ring[FRTSNetSentBatchRing::Capacity];
	uint32 M_Stamp = 0;
};
