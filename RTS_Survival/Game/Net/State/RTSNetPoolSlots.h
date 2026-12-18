// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "RTSNetWorldRecords.h"

/** @brief Retains one snapshot per changed slot so a new connection can skip the harvest history. */
class FRTSNetPoolSlots
{
public:
	static FName CrystalTag()
	{
		static const FName Tag(TEXT("RTSPoolCrystal"));
		return Tag;
	}

	/**
	 * @brief Keep the game-time anchor until a connection can translate it to its match clock.
	 * @param Pool Stable map key of the pool.
	 * @param Slot Current generation and remaining amount.
	 * @param GrowthStartSeconds World time at successful respawn.
	 */
	void Note(const FRTSNetMapActorKey& Pool, const FRTSNetPoolSlot& Slot, double GrowthStartSeconds);

private:
	friend class FRTSNetHostWorldRecords;
	struct FChange
	{
		FRTSNetWorldRecord Record;
		double GrowthStartSeconds = 0;
		uint64 Revision = 0;
	};
	TMap<FString, FChange> M_Changes;
	uint64 M_Revision = 0;
};
