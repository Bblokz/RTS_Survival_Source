// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSNetMoveEntry.h"

namespace RTSNetMoveEntryPrivate
{
	constexpr int32 BitsPerByte = 8;
	constexpr int32 TeleportBits = 1;
	constexpr int32 KeyframeCountBits = 2;
	static_assert(FRTSMovePrediction::MaxKeyframes == 1 << KeyframeCountBits, "The count field holds 1 to 4 keyframes");
	static_assert(FRTSKeyframeWire::PredictionHeaderBits
	              == FRTSKeyframeWire::SequenceBits + FRTSKeyframeWire::EpochBits + TeleportBits + KeyframeCountBits,
	              "The entry header is the core's prediction header");

	int32 GetBytesOfBits(const int32 NumBits)
	{
		return (NumBits + BitsPerByte - 1) / BitsPerByte;
	}

	/** Writes values of up to 32 bits into bytes that were zeroed, lowest bit first. */
	struct FBitSink
	{
		uint8* Bytes = nullptr;
		int32 NumBits = 0;

		void Write(const uint32 Value, const int32 NumValueBits)
		{
			for (int32 Bit = 0; Bit < NumValueBits; ++Bit)
			{
				if (((Value >> Bit) & 1u) != 0)
				{
					Bytes[NumBits / BitsPerByte] |= static_cast<uint8>(1u << (NumBits % BitsPerByte));
				}
				++NumBits;
			}
		}
	};

	/** Reads what FBitSink wrote. The caller makes sure the bytes hold the bits it asks for. */
	struct FBitSource
	{
		const uint8* Bytes = nullptr;
		int32 NumBitsRead = 0;

		uint32 Read(const int32 NumValueBits)
		{
			uint32 Value = 0;
			for (int32 Bit = 0; Bit < NumValueBits; ++Bit)
			{
				const uint32 BitValue = (Bytes[NumBitsRead / BitsPerByte] >> (NumBitsRead % BitsPerByte)) & 1u;
				Value |= BitValue << Bit;
				++NumBitsRead;
			}
			return Value;
		}
	};
}

int32 FRTSNetMoveEntry::GetNumBits(const int32 NumKeyframes, const FRTSWirePositionGrid& Grid)
{
	const int32 Count = FMath::Clamp(NumKeyframes, 1, FRTSMovePrediction::MaxKeyframes);
	const int32 PlaceBits = Grid.GetBitsX() + Grid.GetBitsY() + Grid.GetBitsZ() + FRTSKeyframeWire::YawBits;
	return FRTSKeyframeWire::PredictionHeaderBits + Count * PlaceBits + (Count - 1) * TimeDeltaBits;
}

int32 FRTSNetMoveEntry::GetNumBytes(const FRTSNetUnitId UnitId, const int32 NumKeyframes,
                                    const FRTSWirePositionGrid& Grid)
{
	return FRTSNetUnitIdWire::GetNumBytes(UnitId) + RTSNetMoveEntryPrivate::GetBytesOfBits(GetNumBits(NumKeyframes, Grid));
}

int32 FRTSNetMoveEntry::Write(const FRTSNetUnitId UnitId, const FRTSMovePrediction& Prediction,
                              const FRTSWirePositionGrid& Grid, const uint32 BatchStampMs, uint8* OutBytes)
{
	using namespace RTSNetMoveEntryPrivate;
	const bool bHasKeyframes = Prediction.NumKeyframes >= 1 && Prediction.NumKeyframes <= FRTSMovePrediction::MaxKeyframes;
	if (OutBytes == nullptr || not bHasKeyframes || not Grid.GetIsInitialized())
	{
		return 0;
	}
	FRTSPackedMoveKeyframe Packed[FRTSMovePrediction::MaxKeyframes];
	for (int32 Index = 0; Index < Prediction.NumKeyframes; ++Index)
	{
		FRTSKeyframeWire::PackKeyframe(Prediction.Keyframes[Index], Grid, Packed[Index]);
		// Only times the entry can say exactly are written: see the struct.
		const uint32 TimeBefore = Index == 0 ? BatchStampMs : Packed[Index - 1].TimeMilliseconds;
		const bool bIsWritable = Index == 0
			                         ? Packed[Index].TimeMilliseconds == BatchStampMs
			                         : Packed[Index].TimeMilliseconds >= TimeBefore
			                         && Packed[Index].TimeMilliseconds - TimeBefore <= MaxKeyframeGapMs;
		if (not bIsWritable)
		{
			return 0;
		}
	}
	const int32 NumIdBytes = FRTSNetUnitIdWire::Write(UnitId, OutBytes);
	const int32 NumBitBytes = GetBytesOfBits(GetNumBits(Prediction.NumKeyframes, Grid));
	FMemory::Memzero(OutBytes + NumIdBytes, NumBitBytes);
	FBitSink Sink;
	Sink.Bytes = OutBytes + NumIdBytes;
	Sink.Write(Prediction.Sequence, FRTSKeyframeWire::SequenceBits);
	Sink.Write(Prediction.Epoch, FRTSKeyframeWire::EpochBits);
	Sink.Write(Prediction.bIsTeleport ? 1u : 0u, TeleportBits);
	Sink.Write(static_cast<uint32>(Prediction.NumKeyframes - 1), KeyframeCountBits);
	for (int32 Index = 0; Index < Prediction.NumKeyframes; ++Index)
	{
		if (Index > 0)
		{
			Sink.Write(Packed[Index].TimeMilliseconds - Packed[Index - 1].TimeMilliseconds, TimeDeltaBits);
		}
		Sink.Write(Packed[Index].Position.X, Grid.GetBitsX());
		Sink.Write(Packed[Index].Position.Y, Grid.GetBitsY());
		Sink.Write(Packed[Index].Position.Z, Grid.GetBitsZ());
		Sink.Write(Packed[Index].Yaw, FRTSKeyframeWire::YawBits);
	}
	return NumIdBytes + NumBitBytes;
}

bool FRTSNetMoveEntry::TryRead(const uint8* Bytes, const int32 NumBytes, const FRTSWirePositionGrid& Grid,
                               const uint32 BatchStampMs, FRTSNetUnitId& OutUnitId,
                               FRTSMovePrediction& OutPrediction, int32& OutNumBytesRead)
{
	using namespace RTSNetMoveEntryPrivate;
	if (not Grid.GetIsInitialized())
	{
		return false;
	}
	int32 NumIdBytes = 0;
	if (not FRTSNetUnitIdWire::TryRead(Bytes, NumBytes, OutUnitId, NumIdBytes))
	{
		return false;
	}
	// The header says how many keyframes follow, so it is read before the length of the entry is known.
	const int32 NumBytesAfterId = NumBytes - NumIdBytes;
	if (NumBytesAfterId < GetBytesOfBits(FRTSKeyframeWire::PredictionHeaderBits))
	{
		return false;
	}
	FBitSource Source;
	Source.Bytes = Bytes + NumIdBytes;
	OutPrediction = FRTSMovePrediction();
	OutPrediction.Sequence = static_cast<uint16>(Source.Read(FRTSKeyframeWire::SequenceBits));
	OutPrediction.Epoch = static_cast<uint8>(Source.Read(FRTSKeyframeWire::EpochBits));
	OutPrediction.bIsTeleport = Source.Read(TeleportBits) != 0;
	const int32 NumKeyframes = static_cast<int32>(Source.Read(KeyframeCountBits)) + 1;
	const int32 NumBitBytes = GetBytesOfBits(GetNumBits(NumKeyframes, Grid));
	if (NumBytesAfterId < NumBitBytes)
	{
		return false;
	}
	// 64 bits: stamps near the end of the 32 bits must not wrap into an early time.
	uint64 TimeMs = BatchStampMs;
	for (int32 Index = 0; Index < NumKeyframes; ++Index)
	{
		TimeMs += Index > 0 ? Source.Read(TimeDeltaBits) : 0u;
		FRTSPackedMoveKeyframe Packed;
		Packed.TimeMilliseconds = static_cast<uint32>(FMath::Min<uint64>(TimeMs, MAX_uint32));
		Packed.Position.X = Source.Read(Grid.GetBitsX());
		Packed.Position.Y = Source.Read(Grid.GetBitsY());
		Packed.Position.Z = Source.Read(Grid.GetBitsZ());
		Packed.Yaw = static_cast<uint16>(Source.Read(FRTSKeyframeWire::YawBits));
		OutPrediction.AddKeyframe(FRTSKeyframeWire::UnpackKeyframe(Packed, Grid));
	}
	OutNumBytesRead = NumIdBytes + NumBitBytes;
	return true;
}
