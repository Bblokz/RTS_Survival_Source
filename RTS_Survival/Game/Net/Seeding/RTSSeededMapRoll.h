// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * @brief Random picks at map start that the host and a joined client must make the same way without sending them
 * (design decision D17): the pick depends only on the seed of the match and on where the picking actor stands.
 * @note No shared random stream: a stream gives different results as soon as the two sides ask in a different
 * order, for example when their assets finish loading in a different order.
 * @note Only for actors whose place is map data. Never for anything that depends on the state of the game.
 */
struct FRTSSeededMapRoll
{
	/** @return A seed for one actor, the same in every process for the same match seed and place (to the cm). */
	static FORCEINLINE uint32 MakeSeedOfPlace(const int32 MatchSeed, const FVector& Location)
	{
		uint32 Hash = Mix(static_cast<uint32>(MatchSeed) ^ 0x9E3779B9u);
		Hash = Mix(Hash ^ static_cast<uint32>(FMath::RoundToInt32(Location.X)));
		Hash = Mix(Hash ^ static_cast<uint32>(FMath::RoundToInt32(Location.Y)));
		Hash = Mix(Hash ^ static_cast<uint32>(FMath::RoundToInt32(Location.Z)));
		return Hash;
	}

	/** @return An index in [0, NumOptions), or INDEX_NONE without options. */
	static FORCEINLINE int32 RollOption(const int32 MatchSeed, const FVector& Location, const int32 NumOptions)
	{
		if (NumOptions <= 0)
		{
			return INDEX_NONE;
		}
		// Max: NumOptions is above 0 here, but MSVC cannot see that once inlined (C4724, potential mod by 0).
		const uint32 OptionCount = FMath::Max(static_cast<uint32>(NumOptions), 1u);
		return static_cast<int32>(MakeSeedOfPlace(MatchSeed, Location) % OptionCount);
	}

	/** @return The tag on an actor that the host and the client each built from the seed of the match. */
	static FORCEINLINE FName SeededSpawnTag()
	{
		return FName(TEXT("RTSSeededMapSpawn"));
	}

private:
	// Integer mixing with fixed constants: no engine hash, so the result cannot differ between builds.
	static FORCEINLINE uint32 Mix(uint32 Value)
	{
		Value ^= Value >> 16;
		Value *= 0x85EBCA6Bu;
		Value ^= Value >> 13;
		Value *= 0xC2B2AE35u;
		Value ^= Value >> 16;
		return Value;
	}
};
