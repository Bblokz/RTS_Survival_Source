// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

class AActor;
class UWeaponState;

namespace RTSRackReplay
{
	constexpr int32 MaxBytes = 38;
	constexpr int32 Prefix = 1;
	constexpr int32 BitsPerByte = 8;
	constexpr int32 MaxSlots = (MaxBytes - Prefix) * BitsPerByte;

	inline int32 Size(const int32 Slots)
	{
		return Slots > 0 ? Prefix + FMath::DivideAndRoundUp(FMath::Min(Slots, MaxSlots), BitsPerByte) : 0;
	}

	inline void WriteHidden(const TArrayView<uint8> Bytes, const int32 Slot)
	{
		Bytes[Prefix + Slot / BitsPerByte] |= uint8(1u << (Slot % BitsPerByte));
	}

	inline bool Hidden(const TConstArrayView<uint8> Bytes, const int32 Slot)
	{
		return (Bytes[Prefix + Slot / BitsPerByte] & (1u << (Slot % BitsPerByte))) != 0;
	}

	void Ready(const AActor* Owner);
	void WeaponReady(const UWeaponState& Weapon);
	void Changed(const AActor* Owner);
	void WeaponChanged(const UWeaponState& Weapon);
}
