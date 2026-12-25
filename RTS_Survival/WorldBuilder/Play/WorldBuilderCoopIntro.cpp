// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderCoopIntro.h"

void FWorldBuilderCoopIntroClock::Begin(const double Seconds, const float LengthSeconds)
{
	// The second PC hears of the intro a moment later, and its camera may still have to come to rest.
	constexpr double SpareSeconds = 2.0;
	M_EndSeconds = Seconds + LengthSeconds + SpareSeconds;
}

bool FWorldBuilderCoopIntroClock::GetIsOver(const double Seconds) const
{
	return M_EndSeconds.IsSet() && Seconds >= M_EndSeconds.GetValue();
}

bool FWorldBuilderCoopIntroReader::GetBeginsNow(const bool bIsFromHost, const bool bHasBegun)
{
	if (not bIsFromHost)
	{
		return false;
	}
	const bool bIsNews = bHasBegun && not bM_HasBegun;
	const bool bWasHere = bM_HasLooked;
	bM_HasLooked = true;
	bM_HasBegun |= bHasBegun;
	return bIsNews && bWasHere;
}
