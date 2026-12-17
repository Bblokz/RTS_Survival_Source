// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * @brief The name a unit has in the state stream, the same number on the host and on the client it is sent to.
 * Opaque on purpose: today it is the engine's net id of the unit's actor, and only the code that makes ids from
 * actors and actors from ids knows that. Zero and one name no unit: they are the engine's "no id" and its
 * default id, which no spawned actor has.
 */
struct FRTSNetUnitId
{
	static constexpr uint64 LargestReservedValue = 1;

	uint64 Value = 0;

	bool GetIsValid() const { return Value > LargestReservedValue; }

	friend bool operator==(const FRTSNetUnitId& Left, const FRTSNetUnitId& Right) { return Left.Value == Right.Value; }
	friend bool operator!=(const FRTSNetUnitId& Left, const FRTSNetUnitId& Right) { return Left.Value != Right.Value; }
	friend uint32 GetTypeHash(const FRTSNetUnitId& Id) { return GetTypeHash(Id.Value); }
};

/**
 * @brief A unit id on the wire: 7 bits per byte, lowest first, the top bit of a byte says another byte follows.
 * Ids below 128 take one byte, below 16384 two, below 2097152 three.
 */
struct FRTSNetUnitIdWire
{
	// A 64-bit number needs at most this many bytes.
	static constexpr int32 MaxBytes = 10;

	/** @return How many bytes the id takes. */
	static int32 GetNumBytes(const FRTSNetUnitId Id)
	{
		int32 NumBytes = 1;
		for (uint64 Rest = Id.Value >> 7; Rest != 0; Rest >>= 7)
		{
			++NumBytes;
		}
		return NumBytes;
	}

	/**
	 * @param OutBytes Room for MaxBytes.
	 * @return How many bytes were written.
	 */
	static int32 Write(const FRTSNetUnitId Id, uint8* OutBytes)
	{
		int32 NumBytes = 0;
		uint64 Rest = Id.Value;
		do
		{
			const uint8 Low = static_cast<uint8>(Rest & 0x7F);
			Rest >>= 7;
			OutBytes[NumBytes++] = Rest != 0 ? static_cast<uint8>(Low | 0x80) : Low;
		}
		while (Rest != 0);
		return NumBytes;
	}

	/**
	 * @brief Reads an id from bytes that came off the network.
	 * @param OutNumBytesRead How many bytes the id took.
	 * @return False when the bytes end inside the id or the id runs on past MaxBytes; the out values are not to
	 * be used then.
	 */
	static bool TryRead(const uint8* Bytes, const int32 NumBytes, FRTSNetUnitId& OutId, int32& OutNumBytesRead)
	{
		uint64 Value = 0;
		for (int32 Index = 0; Index < MaxBytes; ++Index)
		{
			if (Bytes == nullptr || Index >= NumBytes)
			{
				return false;
			}
			const uint8 Byte = Bytes[Index];
			// The tenth byte holds the one bit that is left of 64.
			if (Index == MaxBytes - 1 && Byte > 1)
			{
				return false;
			}
			Value |= static_cast<uint64>(Byte & 0x7F) << (7 * Index);
			if ((Byte & 0x80) == 0)
			{
				OutId.Value = Value;
				OutNumBytesRead = Index + 1;
				return true;
			}
		}
		return false;
	}
};
