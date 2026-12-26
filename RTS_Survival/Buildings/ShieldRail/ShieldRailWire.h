// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "ShieldRailBaseState.h"

/** @brief One platform or one stretch of track as bytes, small enough for one record of a co-op match. */
struct FShieldRailWirePart
{
	// The region id of a platform, below zero; the id of a stretch.
	int32 Key = 0;
	TArray<uint8> Bytes;
};

/** Writes a rail base for another machine in parts, so that growth and cuts only send what changed. */
namespace ShieldRailWire
{
	// Below FRTSNetRuntimeActorWire::MaxExtraBytes.
	constexpr int32 LargestPartSize = 620;

	TArray<FShieldRailWirePart> Write(const FShieldRailBaseState& State);
	/**
	 * @brief Puts parts together again; parts that are no valid bytes are left out.
	 * @param Parts The bytes of all parts there are now, in any order.
	 */
	void Read(const TArray<TArray<uint8>>& Parts, TArray<FShieldRailPlatform>& OutPlatforms, FShieldRailNetwork& OutNetwork);
}
