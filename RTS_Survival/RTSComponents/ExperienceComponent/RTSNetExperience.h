// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

namespace RTSNetExperience
{
	// A promotion can leave the fraction unchanged. Tag the fraction so that it still travels
	// and a delayed packet can never paint the previous rank's bar on an ordinary promotion.
	constexpr int32 ProgressBits = 5;
	constexpr int32 Full = (1 << ProgressBits) - 1;
	constexpr int32 RankMask = MAX_uint8 >> ProgressBits;

	inline uint8 Pack(const int32 Level, const float Fraction)
	{
		const int32 Rank = (Level + 1) & RankMask;
		return uint8((Rank << ProgressBits) | FMath::RoundToInt(FMath::Clamp(Fraction, 0.f, 1.f) * Full));
	}

	inline int32 LevelOf(const uint8 Packed)
	{
		return (Packed >> ProgressBits) - 1;
	}

	inline bool Matches(const uint8 Packed, const int32 Level)
	{
		return ((Level + 1) & RankMask) == (Packed >> ProgressBits);
	}

	inline float FractionOf(const uint8 Packed, const int32 Level)
	{
		return Matches(Packed, Level) ? float(Packed & Full) / Full : 0.f;
	}
}
