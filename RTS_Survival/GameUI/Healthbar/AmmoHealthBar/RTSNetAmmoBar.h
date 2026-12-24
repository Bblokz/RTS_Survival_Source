// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

class AActor;
class UW_AmmoHealthBar;

/** The rounds or bombs shown above a unit. Co-op copies never fire, so the host tells what its own bar shows. */
namespace RTSNetAmmoBar
{
	constexpr int32 Size = 2;

	/** @brief One byte each. A larger magazine keeps its share of rounds. */
	inline void Pack(const TArrayView<uint8> Out, const int32 Rounds, const int32 Capacity)
	{
		const int32 Told = FMath::Clamp(Capacity, 1, int32(MAX_uint8));
		const int32 Left = Capacity > Told ? FMath::DivideAndRoundUp(Rounds * Told, Capacity) : Rounds;
		Out[0] = uint8(FMath::Clamp(Left, 0, Told));
		Out[1] = uint8(Told);
	}

	/**
	 * @brief Client: gives a bar that has just got its icon the count that arrived before it.
	 * @param Bar The bar, with its icon.
	 * @param Owner Unit below the bar.
	 */
	void Ready(UW_AmmoHealthBar& Bar, const AActor* Owner);
}
