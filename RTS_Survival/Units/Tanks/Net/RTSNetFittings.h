#pragma once

#include "CoreMinimal.h"

class AActor;
class ACPPTurretsMaster;

namespace RTSNetFittings
{
	constexpr uint8 Original = 0;
	constexpr uint8 Alternate = 1;
	constexpr uint8 Unknown = MAX_uint8;
	inline const FName ArmorTag(TEXT("RTS_RadixiteArmor"));
	inline const FName FlameTag(TEXT("RTS_ResearchedFlame"));

	// An ordered list follows the vehicle flags. A rider names its Blueprint mount and the class actually picked.
	constexpr uint8 Armor = 1;
	constexpr uint8 HullFlame = 2;
	constexpr uint8 Swapped = 4;
	constexpr uint8 Cell = 8;
	constexpr uint8 RecoveryYard = 16;
	constexpr uint8 HarvestRate = 32;
	constexpr uint8 Skirts = 64;
	inline const FName HarvestTag(TEXT("RTS_HarvestRate"));
	constexpr uint8 Lamp = 1;
	constexpr uint8 Flame = 2;
	constexpr uint8 Rider = 4;
	constexpr int32 Header = 2;
	constexpr int32 Entry = 3;
	constexpr int32 Capacity = 38;
	constexpr int32 MaxTurrets = (Capacity - Header) / Entry;

	/** @brief Identify a mounted gun independently of the position it occupies in the weapon list. */
	struct FSlot
	{
		uint8 Index = 0;
		uint8 Flags = 0;
		uint8 ClassIndex = 0;
	};

	/** @brief Preserve the host order when swaps and gunner replacements arrive in separate updates. */
	struct FLayout
	{
		uint8 Flags = 0;
		TArray<FSlot> Slots;

		int32 Pack(const TArrayView<uint8> Out) const
		{
			const int32 Size = Header + Entry * Slots.Num();
			if (Slots.Num() > MaxTurrets || Size > Out.Num())
			{
				return 0;
			}
			Out[0] = uint8(Size - 1);
			Out[1] = Flags;
			int32 Offset = Header;
			for (const FSlot Slot : Slots)
			{
				Out[Offset++] = Slot.Index;
				Out[Offset++] = Slot.Flags;
				Out[Offset++] = Slot.ClassIndex;
			}
			return Size;
		}

		bool Unpack(const TConstArrayView<uint8> Bytes)
		{
			if (Bytes.Num() < Header || Bytes.Num() > Capacity || Bytes[0] != Bytes.Num() - 1
				|| (Bytes.Num() - Header) % Entry || (Bytes[1] & ~(Armor | HullFlame | Swapped | Cell | RecoveryYard | HarvestRate | Skirts)))
			{
				return false;
			}
			Flags = Bytes[1];
			Slots.Reset();
			for (int32 Offset = Header; Offset < Bytes.Num(); Offset += Entry)
			{
				const FSlot Slot{Bytes[Offset], Bytes[Offset + 1], Bytes[Offset + 2]};
				if ((Slot.Flags & ~(Lamp | Flame | Rider)) || FindSlot(Slot.Index, Slot.Flags))
				{
					return false;
				}
				Slots.Add(Slot);
			}
			return true;
		}

		const FSlot* FindSlot(const int32 Index, const uint8 Kind) const
		{
			return Slots.FindByPredicate([Index, Kind](const FSlot Slot)
			{
				return Slot.Index == Index && ((Slot.Flags ^ Kind) & Rider) == 0;
			});
		}
	};

	bool CanShare(const AActor& Actor);
	void Silence(ACPPTurretsMaster& Turret);
	void PrepareCopy(ACPPTurretsMaster& Turret, AActor& Owner);
	/**
	 * @brief Client: skirts of a rack bring armour zones that install with the vehicle's modules, so a tank that can
	 * carry them finalizes its modules after its fittings came. Without this the module states of host and client
	 * would count different modules and none would be shown.
	 */
	bool GetWaitsForSkirts(const AActor& Tank);

	/**
	 * @brief Restore mounts before weapon replay resolves their indices, even when the world is paused.
	 * @param Actor Vehicle, expansion or squad copy.
	 * @param Bytes Length-prefixed fittings from the host.
	 * @param Late Unused for persistent state.
	 */
	void Apply(AActor& Actor, TConstArrayView<uint8> Bytes, float Late);
}
