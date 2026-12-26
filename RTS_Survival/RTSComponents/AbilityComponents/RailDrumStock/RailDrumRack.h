// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

/** @brief Which places of a drum rack are filled. Places empty in their order and fill up again the other way round. */
struct FRailDrumRack
{
	// The clients hear about the rack in one byte.
	static constexpr int32 MaxPlaces = 8;

	void Fill(const int32 NumPlaces)
	{
		M_NumPlaces = FMath::Clamp(NumPlaces, 0, MaxPlaces);
		M_NumTaken = 0;
	}

	int32 GetDrumsLeft() const { return M_NumPlaces - M_NumTaken; }
	bool GetIsEmpty() const { return GetDrumsLeft() <= 0; }
	bool GetIsFull() const { return M_NumTaken == 0; }
	/** @return Place of the drum that goes next; not a valid place when the rack is empty. */
	int32 GetNextPlace() const { return M_NumTaken; }

	void Take() { M_NumTaken = FMath::Min(M_NumTaken + 1, M_NumPlaces); }
	void Refill() { M_NumTaken = FMath::Max(M_NumTaken - 1, 0); }

	/** @return One bit per empty place. */
	uint8 GetEmptyPlaces() const { return static_cast<uint8>((1 << M_NumTaken) - 1); }
	/** @brief The client's rack, read from what the host tells. */
	void SetEmptyPlaces(const uint8 EmptyPlaces)
	{
		M_NumTaken = FMath::Min(FMath::CountBits(static_cast<uint64>(EmptyPlaces)), M_NumPlaces);
	}

private:
	int32 M_NumPlaces = 0;
	int32 M_NumTaken = 0;
};
