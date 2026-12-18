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

	constexpr uint32 YawFormSame = 0;
	constexpr uint32 YawFormChange = 1;
	constexpr uint32 YawFormFull = 2;

	/** @return Whether the number can be written as a signed number of this many bits. */
	bool GetFitsSigned(const int64 Value, const int32 NumValueBits)
	{
		const int64 Limit = int64(1) << (NumValueBits - 1);
		return Value >= -Limit && Value < Limit;
	}

	uint32 ToSignedBits(const int64 Value, const int32 NumValueBits)
	{
		return static_cast<uint32>(Value) & ((1u << NumValueBits) - 1u);
	}

	int64 FromSignedBits(const uint32 Bits, const int32 NumValueBits)
	{
		const int64 Limit = int64(1) << (NumValueBits - 1);
		return static_cast<int64>(Bits) >= Limit ? static_cast<int64>(Bits) - 2 * Limit : static_cast<int64>(Bits);
	}

	/** @return One axis of a near position: the axis of the keyframe before plus the change, kept within the axis's bits. */
	uint32 AddSteps(const uint32 Before, const int64 Change, const int32 NumAxisBits)
	{
		const int64 Largest = (int64(1) << NumAxisBits) - 1;
		return static_cast<uint32>(FMath::Clamp<int64>(static_cast<int64>(Before) + Change, 0, Largest));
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

	/**
	 * Reads what FBitSink wrote. An entry's length shows only as it is read (each later keyframe says its own
	 * form), so the source knows how many bits there are: a read past them gives zero and sets bHasOverrun.
	 */
	struct FBitSource
	{
		const uint8* Bytes = nullptr;
		int32 NumBitsHeld = 0;
		int32 NumBitsRead = 0;
		bool bHasOverrun = false;

		uint32 Read(const int32 NumValueBits)
		{
			if (bHasOverrun || NumBitsRead + NumValueBits > NumBitsHeld)
			{
				bHasOverrun = true;
				return 0;
			}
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
	// The longest form of a later keyframe: not near, the yaw in full.
	const int32 LaterBits = TimeDeltaBits + NearFlagBits + YawFormBits + PlaceBits;
	return FRTSKeyframeWire::PredictionHeaderBits + PlaceBits + (Count - 1) * LaterBits;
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
	// Zeroed to the longest the entry can get; what is written is counted by the sink.
	FMemory::Memzero(OutBytes + NumIdBytes, GetBytesOfBits(GetNumBits(Prediction.NumKeyframes, Grid)));
	// The near form only where it is the shorter one: a grid of very few bits has nothing to gain.
	const bool bNearIsShorter = 2 * NearBitsXY + NearBitsZ < Grid.GetPositionBits();
	FBitSink Sink;
	Sink.Bytes = OutBytes + NumIdBytes;
	Sink.Write(Prediction.Sequence, FRTSKeyframeWire::SequenceBits);
	Sink.Write(Prediction.Epoch, FRTSKeyframeWire::EpochBits);
	Sink.Write(Prediction.bIsTeleport ? 1u : 0u, TeleportBits);
	Sink.Write(static_cast<uint32>(Prediction.NumKeyframes - 1), KeyframeCountBits);
	for (int32 Index = 0; Index < Prediction.NumKeyframes; ++Index)
	{
		const FRTSPackedMoveKeyframe& Keyframe = Packed[Index];
		if (Index == 0)
		{
			Sink.Write(Keyframe.Position.X, Grid.GetBitsX());
			Sink.Write(Keyframe.Position.Y, Grid.GetBitsY());
			Sink.Write(Keyframe.Position.Z, Grid.GetBitsZ());
			Sink.Write(Keyframe.Yaw, FRTSKeyframeWire::YawBits);
			continue;
		}
		const FRTSPackedMoveKeyframe& Before = Packed[Index - 1];
		Sink.Write(Keyframe.TimeMilliseconds - Before.TimeMilliseconds, TimeDeltaBits);
		const int64 ChangeX = static_cast<int64>(Keyframe.Position.X) - static_cast<int64>(Before.Position.X);
		const int64 ChangeY = static_cast<int64>(Keyframe.Position.Y) - static_cast<int64>(Before.Position.Y);
		const int64 ChangeZ = static_cast<int64>(Keyframe.Position.Z) - static_cast<int64>(Before.Position.Z);
		const bool bIsNear = bNearIsShorter && GetFitsSigned(ChangeX, NearBitsXY) && GetFitsSigned(ChangeY, NearBitsXY)
			&& GetFitsSigned(ChangeZ, NearBitsZ);
		Sink.Write(bIsNear ? 1u : 0u, NearFlagBits);
		if (bIsNear)
		{
			Sink.Write(ToSignedBits(ChangeX, NearBitsXY), NearBitsXY);
			Sink.Write(ToSignedBits(ChangeY, NearBitsXY), NearBitsXY);
			Sink.Write(ToSignedBits(ChangeZ, NearBitsZ), NearBitsZ);
		}
		else
		{
			Sink.Write(Keyframe.Position.X, Grid.GetBitsX());
			Sink.Write(Keyframe.Position.Y, Grid.GetBitsY());
			Sink.Write(Keyframe.Position.Z, Grid.GetBitsZ());
		}
		// The shorter way round the circle: the 16 bits of a yaw wrap as the angle does.
		const int64 YawChange = static_cast<int16>(static_cast<uint16>(Keyframe.Yaw - Before.Yaw));
		if (YawChange == 0)
		{
			Sink.Write(YawFormSame, YawFormBits);
		}
		else if (GetFitsSigned(YawChange, YawChangeBits))
		{
			Sink.Write(YawFormChange, YawFormBits);
			Sink.Write(ToSignedBits(YawChange, YawChangeBits), YawChangeBits);
		}
		else
		{
			Sink.Write(YawFormFull, YawFormBits);
			Sink.Write(Keyframe.Yaw, FRTSKeyframeWire::YawBits);
		}
	}
	return NumIdBytes + GetBytesOfBits(Sink.NumBits);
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
	Source.NumBitsHeld = NumBytesAfterId * BitsPerByte;
	OutPrediction = FRTSMovePrediction();
	OutPrediction.Sequence = static_cast<uint16>(Source.Read(FRTSKeyframeWire::SequenceBits));
	OutPrediction.Epoch = static_cast<uint8>(Source.Read(FRTSKeyframeWire::EpochBits));
	OutPrediction.bIsTeleport = Source.Read(TeleportBits) != 0;
	const int32 NumKeyframes = static_cast<int32>(Source.Read(KeyframeCountBits)) + 1;
	// 64 bits: stamps near the end of the 32 bits must not wrap into an early time.
	uint64 TimeMs = BatchStampMs;
	FRTSPackedMoveKeyframe Packed;
	for (int32 Index = 0; Index < NumKeyframes; ++Index)
	{
		if (Index == 0)
		{
			Packed.Position.X = Source.Read(Grid.GetBitsX());
			Packed.Position.Y = Source.Read(Grid.GetBitsY());
			Packed.Position.Z = Source.Read(Grid.GetBitsZ());
			Packed.Yaw = static_cast<uint16>(Source.Read(FRTSKeyframeWire::YawBits));
		}
		else
		{
			// Packed still holds the keyframe before: the near position and the yaw forms build on it.
			TimeMs += Source.Read(TimeDeltaBits);
			if (Source.Read(NearFlagBits) != 0)
			{
				const int64 ChangeX = FromSignedBits(Source.Read(NearBitsXY), NearBitsXY);
				const int64 ChangeY = FromSignedBits(Source.Read(NearBitsXY), NearBitsXY);
				const int64 ChangeZ = FromSignedBits(Source.Read(NearBitsZ), NearBitsZ);
				Packed.Position.X = AddSteps(Packed.Position.X, ChangeX, Grid.GetBitsX());
				Packed.Position.Y = AddSteps(Packed.Position.Y, ChangeY, Grid.GetBitsY());
				Packed.Position.Z = AddSteps(Packed.Position.Z, ChangeZ, Grid.GetBitsZ());
			}
			else
			{
				Packed.Position.X = Source.Read(Grid.GetBitsX());
				Packed.Position.Y = Source.Read(Grid.GetBitsY());
				Packed.Position.Z = Source.Read(Grid.GetBitsZ());
			}
			const uint32 YawForm = Source.Read(YawFormBits);
			if (YawForm == YawFormChange)
			{
				const int64 YawChange = FromSignedBits(Source.Read(YawChangeBits), YawChangeBits);
				Packed.Yaw = static_cast<uint16>(static_cast<int64>(Packed.Yaw) + YawChange);
			}
			else if (YawForm == YawFormFull)
			{
				Packed.Yaw = static_cast<uint16>(Source.Read(FRTSKeyframeWire::YawBits));
			}
			else if (YawForm != YawFormSame)
			{
				// The fourth value of the two bits is no form: bytes of another build, or damaged ones.
				return false;
			}
		}
		if (Source.bHasOverrun)
		{
			return false;
		}
		Packed.TimeMilliseconds = static_cast<uint32>(FMath::Min<uint64>(TimeMs, MAX_uint32));
		OutPrediction.AddKeyframe(FRTSKeyframeWire::UnpackKeyframe(Packed, Grid));
	}
	OutNumBytesRead = NumIdBytes + GetBytesOfBits(Source.NumBitsRead);
	return true;
}
