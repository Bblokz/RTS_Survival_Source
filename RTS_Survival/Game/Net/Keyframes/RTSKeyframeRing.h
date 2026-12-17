// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

/** How an add to a keyframe ring ended. */
enum class ERTSKeyframeAddResult : uint8
{
	Added,
	// The ring was full: the oldest entry made room. Nothing drawn needed it, or it is not known what is drawn.
	AddedDroppedOldest,
	// The ring was full of entries the drawn moment still needs: the oldest of them made room all the same.
	AddedDroppedNeeded,
	// Older than the newest entry held: not stored.
	RejectedOutOfOrder,
	// A time, position or angle that is not a finite number: not stored.
	RejectedInvalid
};

/**
 * @brief Fixed-size ring of entries in time order, oldest first; the storage of the move and step timelines.
 * EntryType needs a public `double TimeSeconds` and a default constructor. Never allocates.
 */
template <typename EntryType, int32 InCapacity>
struct TRTSKeyframeRing
{
	static_assert(InCapacity >= 2 && InCapacity <= 255, "A keyframe ring holds 2 to 255 entries.");

	static constexpr int32 Capacity = InCapacity;

	int32 Num() const { return M_Num; }
	bool IsEmpty() const { return M_Num == 0; }
	void Reset()
	{
		M_First = 0;
		M_Num = 0;
	}

	/** @param Index 0 is the oldest entry; must be below Num(). */
	const EntryType& operator[](const int32 Index) const
	{
		return M_Entries[(static_cast<int32>(M_First) + Index) % Capacity];
	}

	/** Only valid when the ring is not empty. */
	const EntryType& Last() const { return (*this)[M_Num - 1]; }

	/**
	 * @brief Appends an entry that is not older than the newest one held. An equal time is stored behind it.
	 * @return Whether it was stored, and whether the oldest entry was dropped for it.
	 */
	ERTSKeyframeAddResult Add(const EntryType& Entry)
	{
		if (not FMath::IsFinite(Entry.TimeSeconds))
		{
			return ERTSKeyframeAddResult::RejectedInvalid;
		}
		if (M_Num > 0 && Entry.TimeSeconds < Last().TimeSeconds)
		{
			return ERTSKeyframeAddResult::RejectedOutOfOrder;
		}
		if (M_Num < Capacity)
		{
			M_Entries[(static_cast<int32>(M_First) + M_Num) % Capacity] = Entry;
			++M_Num;
			return ERTSKeyframeAddResult::Added;
		}
		// Full: the slot of the oldest entry becomes the slot of the newest.
		M_Entries[M_First] = Entry;
		M_First = static_cast<uint8>((static_cast<int32>(M_First) + 1) % Capacity);
		return ERTSKeyframeAddResult::AddedDroppedOldest;
	}

	/** @return How many entries with a time at or after TimeSeconds were dropped. */
	int32 RemoveAtOrAfter(const double TimeSeconds)
	{
		int32 Removed = 0;
		while (M_Num > 0 && Last().TimeSeconds >= TimeSeconds)
		{
			--M_Num;
			++Removed;
		}
		return Removed;
	}

	/** Drops the Count oldest entries. */
	void RemoveOldest(const int32 Count)
	{
		const int32 ClampedCount = FMath::Clamp(Count, 0, static_cast<int32>(M_Num));
		M_First = static_cast<uint8>((static_cast<int32>(M_First) + ClampedCount) % Capacity);
		M_Num = static_cast<uint8>(static_cast<int32>(M_Num) - ClampedCount);
	}

	/**
	 * @return Index of the newest entry with a time at or before TimeSeconds; of two entries with the same time
	 * the one added last. INDEX_NONE when every entry is later or the ring is empty.
	 */
	int32 FindLastAtOrBefore(const double TimeSeconds) const
	{
		for (int32 Index = M_Num - 1; Index >= 0; --Index)
		{
			if ((*this)[Index].TimeSeconds <= TimeSeconds)
			{
				return Index;
			}
		}
		return INDEX_NONE;
	}

private:
	EntryType M_Entries[InCapacity];
	// Slot of the oldest entry.
	uint8 M_First = 0;
	uint8 M_Num = 0;
};
