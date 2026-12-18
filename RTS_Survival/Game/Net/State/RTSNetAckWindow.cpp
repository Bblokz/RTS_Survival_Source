// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSNetAckWindow.h"

#include "RTSNetMoveBatch.h"

namespace RTSNetAckWindowPrivate
{
	constexpr int32 KindOffset = 0;
	constexpr int32 NewestOffset = 1;
	constexpr int32 MaskOffset = 3;
	constexpr int32 BitsPerByte = 8;
	constexpr int32 NewestBytes = 2;
	constexpr int32 MaskBytes = 8;
	static_assert(65536 % FRTSNetSentBatchRing::Capacity == 0, "A batch number must keep its slot across the wrap");
	static_assert(FRTSNetAckMessage::MaskBatches == MaskBytes * BitsPerByte, "One mask bit per batch");

	/** @return The mask bit of the batch that lies this many batches before the newest one (1 to 64). */
	uint64 GetMaskBit(const int32 BatchesBehind)
	{
		return static_cast<uint64>(1) << (BatchesBehind - 1);
	}
}

void FRTSNetAckMessage::Write(TArray<uint8>& OutPayload) const
{
	using namespace RTSNetAckWindowPrivate;
	OutPayload.SetNumUninitialized(NumBytes, EAllowShrinking::No);
	uint8* const Bytes = OutPayload.GetData();
	Bytes[KindOffset] = KindBatchAck;
	for (int32 Index = 0; Index < NewestBytes; ++Index)
	{
		Bytes[NewestOffset + Index] = static_cast<uint8>(NewestBatchNumber >> (Index * BitsPerByte));
	}
	for (int32 Index = 0; Index < MaskBytes; ++Index)
	{
		Bytes[MaskOffset + Index] = static_cast<uint8>(EarlierMask >> (Index * BitsPerByte));
	}
}

bool FRTSNetAckMessage::TryRead(const uint8* Payload, const int32 NumPayloadBytes, FRTSNetAckMessage& OutMessage)
{
	using namespace RTSNetAckWindowPrivate;
	if (Payload == nullptr || NumPayloadBytes != NumBytes || Payload[KindOffset] != KindBatchAck)
	{
		return false;
	}
	uint32 Newest = 0;
	for (int32 Index = 0; Index < NewestBytes; ++Index)
	{
		Newest |= static_cast<uint32>(Payload[NewestOffset + Index]) << (Index * BitsPerByte);
	}
	uint64 Mask = 0;
	for (int32 Index = 0; Index < MaskBytes; ++Index)
	{
		Mask |= static_cast<uint64>(Payload[MaskOffset + Index]) << (Index * BitsPerByte);
	}
	OutMessage.NewestBatchNumber = static_cast<uint16>(Newest);
	OutMessage.EarlierMask = Mask;
	return true;
}

bool FRTSNetAckReceiver::NoteBatchReceived(const uint16 BatchNumber)
{
	using namespace RTSNetAckWindowPrivate;
	if (not bM_HasReceived)
	{
		bM_HasReceived = true;
		M_NewestBatchNumber = BatchNumber;
		M_EarlierMask = 0;
		++M_NumUnreported;
		return true;
	}
	const int32 BatchesAhead = FRTSNetMoveBatch::GetBatchesAhead(BatchNumber, M_NewestBatchNumber);
	if (BatchesAhead == 0)
	{
		return false;
	}
	if (BatchesAhead < 0)
	{
		// A batch that was overtaken: it gets its bit when the mask still reaches it.
		const int32 BatchesBehind = -BatchesAhead;
		if (BatchesBehind > FRTSNetAckMessage::MaskBatches || (M_EarlierMask & GetMaskBit(BatchesBehind)) != 0)
		{
			return false;
		}
		M_EarlierMask |= GetMaskBit(BatchesBehind);
		++M_NumUnreported;
		return true;
	}
	// A newer batch: what was held moves back by the distance, and the batch that was newest gets its bit.
	// A shift by the full width of the mask is not defined, so those cases are spelled out.
	if (BatchesAhead > FRTSNetAckMessage::MaskBatches)
	{
		M_EarlierMask = 0;
	}
	else
	{
		const uint64 MovedMask = BatchesAhead < FRTSNetAckMessage::MaskBatches ? M_EarlierMask << BatchesAhead : 0;
		M_EarlierMask = MovedMask | GetMaskBit(BatchesAhead);
	}
	M_NewestBatchNumber = BatchNumber;
	++M_NumUnreported;
	return true;
}

FRTSNetAckMessage FRTSNetAckReceiver::MakeMessage() const
{
	FRTSNetAckMessage Message;
	Message.NewestBatchNumber = M_NewestBatchNumber;
	Message.EarlierMask = M_EarlierMask;
	return Message;
}

void FRTSNetAckReceiver::Reset()
{
	*this = FRTSNetAckReceiver();
}

uint16 FRTSNetSentBatchRing::NoteSent(const double NowSeconds, const int32 NumBytes)
{
	const uint16 BatchNumber = M_NextBatchNumber++;
	FSentBatch& Batch = M_Batches[BatchNumber % Capacity];
	if (Batch.bIsInUse)
	{
		++M_NumLeftRing;
		M_NumLeftRingAcked += Batch.bIsAcked ? 1 : 0;
	}
	Batch.SentSeconds = NowSeconds;
	Batch.NumBytes = NumBytes;
	Batch.BatchNumber = BatchNumber;
	Batch.bIsInUse = true;
	Batch.bIsAcked = false;
	++M_NumSent;
	return BatchNumber;
}

FRTSNetSentBatchRing::FSentBatch* FRTSNetSentBatchRing::FindBatch(const uint16 BatchNumber)
{
	FSentBatch& Batch = M_Batches[BatchNumber % Capacity];
	return Batch.bIsInUse && Batch.BatchNumber == BatchNumber ? &Batch : nullptr;
}

const FRTSNetSentBatchRing::FSentBatch* FRTSNetSentBatchRing::FindBatch(const uint16 BatchNumber) const
{
	const FSentBatch& Batch = M_Batches[BatchNumber % Capacity];
	return Batch.bIsInUse && Batch.BatchNumber == BatchNumber ? &Batch : nullptr;
}

bool FRTSNetSentBatchRing::MarkAcked(const uint16 BatchNumber)
{
	FSentBatch* const Batch = FindBatch(BatchNumber);
	if (Batch == nullptr || Batch->bIsAcked)
	{
		return false;
	}
	Batch->bIsAcked = true;
	++M_NumAcked;
	return true;
}

int32 FRTSNetSentBatchRing::NoteAck(const FRTSNetAckMessage& Message, const double NowSeconds,
                                    FRTSNetAckedBatches& OutNewlyAcked)
{
	OutNewlyAcked.Num = 0;
	if (MarkAcked(Message.NewestBatchNumber))
	{
		OutNewlyAcked.BatchNumbers[OutNewlyAcked.Num++] = Message.NewestBatchNumber;
		// Only the batch named as newest was answered at once; one named by the mask may have been answered
		// by a message that got lost.
		const double RoundTripSeconds = FMath::Max(0.0, NowSeconds - FindBatch(Message.NewestBatchNumber)->SentSeconds);
		M_RoundTripSumSeconds += RoundTripSeconds;
		M_MaxRoundTripSeconds = FMath::Max(M_MaxRoundTripSeconds, RoundTripSeconds);
		++M_NumRoundTrips;
	}
	for (int32 BitIndex = 0; BitIndex < FRTSNetAckMessage::MaskBatches; ++BitIndex)
	{
		if ((Message.EarlierMask & (static_cast<uint64>(1) << BitIndex)) == 0)
		{
			continue;
		}
		const uint16 BatchNumber = static_cast<uint16>(Message.NewestBatchNumber - (BitIndex + 1));
		if (MarkAcked(BatchNumber))
		{
			OutNewlyAcked.BatchNumbers[OutNewlyAcked.Num++] = BatchNumber;
		}
	}
	return OutNewlyAcked.Num;
}

bool FRTSNetSentBatchRing::GetIsHeld(const uint16 BatchNumber) const
{
	return FindBatch(BatchNumber) != nullptr;
}

bool FRTSNetSentBatchRing::GetIsAcked(const uint16 BatchNumber) const
{
	const FSentBatch* const Batch = FindBatch(BatchNumber);
	return Batch != nullptr && Batch->bIsAcked;
}

void FRTSNetSentBatchRing::GetSettledCounts(const double NowSeconds, const double SettleSeconds, int64& OutSent,
                                            int64& OutAcked) const
{
	OutSent = M_NumLeftRing;
	OutAcked = M_NumLeftRingAcked;
	for (const FSentBatch& Batch : M_Batches)
	{
		if (not Batch.bIsInUse || NowSeconds - Batch.SentSeconds < SettleSeconds)
		{
			continue;
		}
		++OutSent;
		OutAcked += Batch.bIsAcked ? 1 : 0;
	}
}

double FRTSNetSentBatchRing::GetMeanRoundTripSeconds() const
{
	return M_NumRoundTrips > 0 ? M_RoundTripSumSeconds / static_cast<double>(M_NumRoundTrips) : 0.0;
}

void FRTSNetSentBatchRing::Reset()
{
	*this = FRTSNetSentBatchRing();
}
