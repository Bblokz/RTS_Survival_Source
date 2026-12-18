// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * What the entries of one batch are. Every entry of a batch is of the same kind; a second stream gets its own
 * batches. A receiver passes over a batch of a kind it does not know.
 */
enum class ERTSNetBatchEntryKind : uint8
{
	// Unit id and predicted keyframes of a unit's movement.
	MovePrediction = 0,
	// Pitch and roll of aircraft.
	AircraftAttitude = 1,
	// Predicted keyframes of soldiers. Laid out like MovePrediction, but the id of an entry is a squad and a slot
	// of its roster (FRTSNetSquadSlotId), not the id of a replicated actor. One byte comes before the first
	// entry: the roster generation the batch was built under (FRTSNetRosterGeneration::ToWire).
	SquadSlotPrediction = 2,
	Events = 3,
	SoldierState = 4,
	MountAim = 5,
	Look = 6
};

/** The fixed start of every state batch the host sends to one client. */
struct FRTSNetBatchHeader
{
	// Counts the host's time bases, wrapping at 256; goes to FRTSHostClockEstimate::AddSample with the stamp.
	uint8 ClockEpoch = 0;
	// Host wall time since its clock start in whole milliseconds, wrapping after 49.7 days.
	uint32 HostStampMs = 0;
	// Counts the batches to this client, wrapping at 65536; what the client's acknowledgement names.
	uint16 BatchNumber = 0;
	// Entries that follow the header. Zero: a heartbeat, which carries the clock stamp only.
	uint8 EntryCount = 0;
	// What the entries are, as ERTSNetBatchEntryKind; kept as the byte that was sent, which may be a kind this
	// build does not know. Without entries it says nothing.
	uint8 EntryKind = 0;
};

/**
 * @brief Sizes and number rules of a state batch. A batch is the byte payload of one unreliable RPC and must fit
 * one packet: a bunch that the engine has to split over packets is sent reliably. The engine may put several
 * batches of one frame into one packet, so the loss of a packet can lose more than one batch.
 * Layout, little endian: byte 0 clock epoch, bytes 1-4 host stamp, bytes 5-6 batch number, byte 7 entry count,
 * byte 8 entry kind, then the entries back to back. The same bytes a bit writer gives for these five fields in
 * this order.
 */
struct FRTSNetMoveBatch
{
	// Largest payload: one packet of 1024 bytes less the room the engine needs for its own headers.
	static constexpr int32 MaxBatchBytes = 900;
	static constexpr int32 HeaderBytes = 9;
	static constexpr int32 MaxEntries = 255;
	// No entry is shorter than this; a payload that claims more entries than it has bytes for is refused.
	static constexpr int32 MinEntryBytes = 1;

	/** @return The stamp of a host time; a time that is negative or not finite gives zero. */
	static uint32 MakeHostStampMs(double HostSeconds);
	static double GetHostSeconds(uint32 HostStampMs);

	/**
	 * @return How many batches Number lies after From, counted across the wrap of the 16-bit number: negative
	 * when it lies before it. Right while the two are less than 32768 batches apart.
	 */
	static int32 GetBatchesAhead(uint16 Number, uint16 From);
};

/**
 * @brief Builds one batch in a buffer it keeps between batches. Begin, append entries until one is refused, send
 * GetPayload. A refused entry leaves the batch as it was: it belongs in the next batch.
 */
struct FRTSNetMoveBatchWriter
{
	/** @param EntryKind What every entry of this batch will be; of no meaning for a heartbeat. */
	void Begin(uint8 ClockEpoch, uint32 HostStampMs, uint16 BatchNumber,
	           ERTSNetBatchEntryKind EntryKind = ERTSNetBatchEntryKind::MovePrediction);

	/**
	 * @brief Adds one entry when the batch stays within MaxBatchBytes and MaxEntries.
	 * @param EntryBytes The entry as whole bytes.
	 * @return False when the entry does not fit, is empty or Begin was not called; nothing is written then.
	 */
	bool TryAppendEntry(const uint8* EntryBytes, int32 NumEntryBytes);

	/**
	 * @brief Adds the byte a batch of soldier entries starts with; not counted as an entry.
	 * @return False when Begin was not called or something was appended since; nothing is written then.
	 */
	bool TryAppendRosterGeneration(uint8 WireGeneration);

	/** @return The batch as it goes into the RPC; empty before the first Begin. */
	const TArray<uint8>& GetPayload() const { return M_Payload; }
	int32 GetNumEntries() const { return M_NumEntries; }
	int32 GetBytesLeft() const { return FRTSNetMoveBatch::MaxBatchBytes - M_Payload.Num(); }

private:
	TArray<uint8> M_Payload;
	int32 M_NumEntries = 0;
};

struct FRTSNetMoveBatchReader
{
	/**
	 * @brief Reads the header of a received payload and gives the bytes of its entries. A payload is refused
	 * whole: shorter than a header, longer than a batch may be, a heartbeat with bytes after its header, or
	 * fewer bytes than its entry count needs. The entry kind is not judged here: the caller passes over a batch
	 * of a kind it does not know.
	 * @param OutEntryBytes Start of the entries inside Payload; null for a heartbeat.
	 * @return False for a refused payload; the out values are not to be used then.
	 */
	static bool TryRead(const uint8* Payload, int32 NumPayloadBytes, FRTSNetBatchHeader& OutHeader,
	                    const uint8*& OutEntryBytes, int32& OutNumEntryBytes);
};
