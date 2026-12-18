// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * @brief What a client tells the host about the batches it received: the newest batch number and, as one bit
 * each, which of the 64 batches before it arrived too. Every message repeats the last 65 batches, so a lost or
 * doubled message costs nothing as long as one of the next 64 arrives. Sized for about 100 batches a second:
 * the mask then reaches back 0.64 s.
 * Layout, little endian: byte 0 message kind, bytes 1-2 newest batch number, bytes 3-10 mask.
 */
struct FRTSNetAckMessage
{
	static constexpr int32 NumBytes = 11;
	static constexpr uint8 KindBatchAck = 1;
	// Batches before the newest one that the mask covers.
	static constexpr int32 MaskBatches = 64;

	uint16 NewestBatchNumber = 0;
	// Bit N set: the batch N + 1 before the newest one was received.
	uint64 EarlierMask = 0;

	/** @brief Writes the message into a buffer the caller keeps; the buffer is NumBytes long after it. */
	void Write(TArray<uint8>& OutPayload) const;

	/** @return False for a payload of another length or kind; OutMessage is not to be used then. */
	static bool TryRead(const uint8* Payload, int32 NumPayloadBytes, FRTSNetAckMessage& OutMessage);
};

/**
 * @brief Client side: remembers which batches arrived and builds the acknowledgement. Note every batch that
 * passed the reader, and send MakeMessage once per frame while GetNumUnreported is above zero: one message
 * names every batch of the frame, and it leaves in the same packet the frame's messages would have left in, so
 * the host hears of each batch no later than with a message per batch. Call NoteReported after sending.
 */
struct FRTSNetAckReceiver
{
	// A frame that takes in this many batches sends at once and counts on: a message names 65 batches, and a
	// client that hung for a second finds more than that waiting. Half the mask, so each is named twice.
	static constexpr int32 MaxUnreportedBatches = 32;

	/**
	 * @return True for a batch that was not counted before. False for a batch that arrived twice and for one
	 * so old that the mask no longer reaches it.
	 */
	bool NoteBatchReceived(uint16 BatchNumber);

	bool GetHasReceived() const { return bM_HasReceived; }
	/** @return How many batches were counted since the last NoteReported. */
	int32 GetNumUnreported() const { return M_NumUnreported; }
	/** @brief The message of MakeMessage was handed to the line. */
	void NoteReported() { M_NumUnreported = 0; }
	/** @return The message for what arrived so far; only meaningful once a batch was noted. */
	FRTSNetAckMessage MakeMessage() const;
	void Reset();

private:
	uint64 M_EarlierMask = 0;
	int32 M_NumUnreported = 0;
	uint16 M_NewestBatchNumber = 0;
	bool bM_HasReceived = false;
};

/** The batches one acknowledgement confirmed for the first time, newest first. */
struct FRTSNetAckedBatches
{
	static constexpr int32 MaxBatches = FRTSNetAckMessage::MaskBatches + 1;

	uint16 BatchNumbers[MaxBatches] = {};
	int32 Num = 0;
};

/**
 * @brief Host side, one per client: hands out the batch numbers, keeps the last 256 batches it sent (about 2.5 s
 * at 100 batches a second) and tells from an acknowledgement which of them arrived. A batch that leaves the ring unacknowledged counts as lost.
 * Reads no clock: every time is passed in, in seconds of one monotonic clock.
 */
struct FRTSNetSentBatchRing
{
	// Must divide 65536, so that a batch number keeps its slot across the wrap.
	static constexpr int32 Capacity = 256;

	/**
	 * @brief Records a batch that goes into a packet now. Call only for a batch that is really sent.
	 * @return The number to write into its header.
	 */
	uint16 NoteSent(double NowSeconds, int32 NumBytes);

	/** @return The number the next NoteSent hands out. */
	uint16 GetNextBatchNumber() const { return M_NextBatchNumber; }

	/**
	 * @brief Takes one acknowledgement. Batches it names that are not in the ring (too old, never sent) and
	 * batches acknowledged before are passed over, so lost, late and doubled messages are harmless.
	 * @param OutNewlyAcked The batches this message confirmed for the first time.
	 * @return How many batches it confirmed for the first time.
	 */
	int32 NoteAck(const FRTSNetAckMessage& Message, double NowSeconds, FRTSNetAckedBatches& OutNewlyAcked);

	/** @return Whether the batch is still in the ring. */
	bool GetIsHeld(uint16 BatchNumber) const;
	/** @return Whether the batch is in the ring and was acknowledged; false for a batch that left the ring. */
	bool GetIsAcked(uint16 BatchNumber) const;

	int64 GetNumSent() const { return M_NumSent; }
	int64 GetNumAcked() const { return M_NumAcked; }

	/**
	 * @brief Counts the batches whose fate is known: those that left the ring and those sent at least
	 * SettleSeconds ago. A batch younger than that may still be on its way and says nothing about loss.
	 */
	void GetSettledCounts(double NowSeconds, double SettleSeconds, int64& OutSent, int64& OutAcked) const;

	/** @return Mean seconds between sending a batch and the acknowledgement that named it as newest; 0 without one. */
	double GetMeanRoundTripSeconds() const;
	double GetMaxRoundTripSeconds() const { return M_MaxRoundTripSeconds; }
	/** The sum and the count the mean is made of; cumulative, so a reader can take the mean of a stretch of time. */
	double GetRoundTripSumSeconds() const { return M_RoundTripSumSeconds; }
	int64 GetNumRoundTrips() const { return M_NumRoundTrips; }

	void Reset();

private:
	struct FSentBatch
	{
		double SentSeconds = 0.0;
		int32 NumBytes = 0;
		uint16 BatchNumber = 0;
		bool bIsInUse = false;
		bool bIsAcked = false;
	};

	/** @return The slot that holds the batch, or null when it is not in the ring. */
	FSentBatch* FindBatch(uint16 BatchNumber);
	const FSentBatch* FindBatch(uint16 BatchNumber) const;
	/** @return Whether the batch was in the ring and not acknowledged before. */
	bool MarkAcked(uint16 BatchNumber);

	// Numbers are handed out in order, so a batch always sits at its number modulo the capacity.
	FSentBatch M_Batches[Capacity];
	int64 M_NumSent = 0;
	int64 M_NumAcked = 0;
	// Batches that left the ring, and how many of them were acknowledged while they were in it.
	int64 M_NumLeftRing = 0;
	int64 M_NumLeftRingAcked = 0;
	double M_RoundTripSumSeconds = 0.0;
	double M_MaxRoundTripSeconds = 0.0;
	int64 M_NumRoundTrips = 0;
	uint16 M_NextBatchNumber = 0;
};
