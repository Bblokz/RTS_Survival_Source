// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Game/Net/State/RTSNetUnitId.h"

/**
 * @brief The name a soldier has in the state stream of one client: the id the host gave the soldier's squad for
 * that client and the soldier's slot in the squad. Soldiers are no actors of the network, so they have no net id;
 * a client finds its puppet by squad and slot.
 * As a unit id the two are one number, the slot in the lowest bits, so the entry of a soldier is laid out like
 * the entry of a vehicle. The numbers of the two kinds overlap: a batch says which kind its entries are
 * (ERTSNetBatchEntryKind::SquadSlotPrediction), an entry does not.
 * On the wire the number takes two bytes for a squad id up to LargestTwoByteSquadId, three up to 65,535.
 */
/**
 * @brief Pure. The roster generation of one client: how many roster messages the host sent it, which is how many
 * the client received, since roster messages are reliable and in order. A soldier batch carries the lowest byte
 * of the generation it was built under. The client takes a batch only once it received that many roster
 * messages: an unreliable batch can overtake the reliable message that says what its slots mean.
 */
struct FRTSNetRosterGeneration
{
	/** @return The byte a batch carries for a generation. */
	static uint8 ToWire(const uint32 Generation) { return static_cast<uint8>(Generation); }

	/**
	 * @return The generation a batch was built under, from its byte and the generation the reader is at: the one
	 * with that lowest byte nearest to the reader's. Right while the two are less than 128 messages apart.
	 */
	static int64 FromWire(const uint8 WireGeneration, const uint32 ReaderGeneration)
	{
		const int8 Ahead = static_cast<int8>(static_cast<uint8>(WireGeneration - ToWire(ReaderGeneration)));
		return static_cast<int64>(ReaderGeneration) + Ahead;
	}
};

struct FRTSNetSquadSlotId
{
	static constexpr int32 SlotBits = 5;
	// Slots a squad can hold at one time; a slot number is below this.
	static constexpr int32 MaxSlots = 1 << SlotBits;
	// Zero names no squad: with it the unit id would be one of the two that name no unit.
	static constexpr uint32 FirstSquadId = 1;
	static constexpr uint32 LargestTwoByteSquadId = (1u << (14 - SlotBits)) - 1;
	// With this id the number still takes four bytes on the wire.
	static constexpr uint32 LargestSquadId = (1u << (28 - SlotBits)) - 1;

	uint32 SquadId = 0;
	uint8 Slot = 0;

	bool GetIsValid() const
	{
		return SquadId >= FirstSquadId && SquadId <= LargestSquadId && Slot < MaxSlots;
	}

	/** @return The id as the unit id of a movement entry; an id that names no unit when this one is not valid. */
	FRTSNetUnitId ToUnitId() const
	{
		FRTSNetUnitId UnitId;
		UnitId.Value = GetIsValid() ? (static_cast<uint64>(SquadId) << SlotBits) | Slot : 0;
		return UnitId;
	}

	/** @return False for a number that is no squad and slot; OutId is not to be used then. */
	static bool TryFromUnitId(const FRTSNetUnitId UnitId, FRTSNetSquadSlotId& OutId)
	{
		const uint64 SquadPart = UnitId.Value >> SlotBits;
		if (SquadPart < FirstSquadId || SquadPart > LargestSquadId)
		{
			return false;
		}
		OutId.SquadId = static_cast<uint32>(SquadPart);
		OutId.Slot = static_cast<uint8>(UnitId.Value & (MaxSlots - 1));
		return true;
	}
};
