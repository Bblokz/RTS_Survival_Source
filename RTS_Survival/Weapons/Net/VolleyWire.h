// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

namespace RTSVolleyWire
{
	constexpr int32 PitchShift = 16;
	constexpr int32 YawShift = 24;
	constexpr uint8 RedTrail = 128;

	// Leave the low word for a shot id or the height above the target.
	inline int32 Pack(const FRotator& Direction, const uint16 Value)
	{
		return int32(uint32(Value) | (uint32(FRotator::CompressAxisToByte(Direction.Pitch)) << PitchShift)
			| (uint32(FRotator::CompressAxisToByte(Direction.Yaw)) << YawShift));
	}

	inline FRotator Rotation(const int32 Packed)
	{
		return FRotator(FRotator::DecompressAxisFromByte(uint8(uint32(Packed) >> PitchShift)),
			FRotator::DecompressAxisFromByte(uint8(uint32(Packed) >> YawShift)), 0.);
	}

	inline uint16 Payload(const int32 Packed)
	{
		return uint16(Packed);
	}
}
