// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "RTSNetStateSender.h"

struct FRTSNetEventWindow
{
	bool Accept(uint16 Sequence);
private:
	static constexpr int32 Capacity = FRTSNetEventSender::Window;
	uint64 M_Bits[Capacity / 64] = {};
	uint16 M_Newest = 0;
	bool bM_Started = false;
};

/** @brief Resolve twice, at admission for hold capacity and at play for actor lifetime and roster changes. */
struct FRTSNetEventTarget
{
	AActor* Actor = nullptr;
	bool bWait = false;
	bool bGone = false;
	// A roster slot or runtime spawn is known, but its puppet is still being built.
	bool bExpected = false;
};

struct FRTSNetEventPlayout
{
	double RenderSeconds;
	TFunctionRef<FRTSNetEventTarget(const FRTSNetEvent&)> Resolve;
	TFunctionRef<void(const FRTSNetEvent&, AActor*, float, bool)> Play;
};

/** @brief Hold unresolved addresses separately so they cannot stall earlier or later shots. */
class FRTSNetClientEvents
{
public:
	static constexpr int32 Capacity = 2048;
	static constexpr int32 MaxHeld = 256;
	/**
	 * @brief Refuse without consuming sequence numbers when space runs out.
	 * @param Header Parsed by the common batch reader.
	 * @param Bytes Entry area including any generation prefix.
	 * @param Playout Current actor lookup and immediate notice player.
	 * @param Generation Local roster fallback for Look and MountAim.
	 * @return Only Ok may be acknowledged.
	 */
	ERTSNetEventRead Receive(const FRTSNetBatchHeader& Header, TConstArrayView<uint8> Bytes,
	                         const FRTSNetEventPlayout& Playout, uint8 Generation);
	void Draw(const FRTSNetEventPlayout& Playout);
	void Reset(const FRTSNetEventPlayout& Playout);
	int32 Pending() const;
	int64 Duplicates = 0;
	int64 Expired = 0;
	int64 Unresolved = 0;

private:
	struct FEntry
	{
		FRTSNetEvent Event;
		uint64 Order = 0;
		double HoldUntil = 0;
		bool bEndOnly = false;
		bool operator<(const FEntry& Other) const
		{
			return Event.StampMs == Other.Event.StampMs ? Order < Other.Order : Event.StampMs < Other.Event.StampMs;
		}
	};

	void Admit(const FEntry& Entry, const FRTSNetEventPlayout& Playout);
	void Apply(const FEntry& Entry, const FRTSNetEventPlayout& Playout);
	void Retry(const FRTSNetEventPlayout& Playout);
	bool IsStale(const FRTSNetEvent& Event);
	FRTSNetEventWindow M_Window;
	TArray<FRTSNetEvent> M_Decoded;
	TArray<FEntry> M_Staged;
	TArray<FEntry> M_Heap;
	TArray<FEntry> M_Held;
	TMap<FRTSNetStateKey, uint32> M_Applied;
	uint64 M_Order = 0;
};
