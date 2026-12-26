// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

/**
 * Keeps triggers from filling the disk of the player: a loop without a wait does hundreds of things in each second. The log of a
 * usual match stays whole.
 */
class FWorldBuilderLogLimit
{
public:
	/** @param NowSeconds Of the match. @return Whether one more line may go to the log. */
	bool TryTake(const double NowSeconds)
	{
		constexpr double MostAtOnce = 1000.0;
		constexpr double LinesPerSecond = 2.0;
		M_Left = FMath::Min(M_Left + FMath::Max(NowSeconds - M_LastSeconds, 0.0) * LinesPerSecond, MostAtOnce);
		M_LastSeconds = NowSeconds;
		if (M_Left < 1.0)
		{
			return false;
		}
		M_Left -= 1.0;
		return true;
	}

private:
	double M_Left = 1000.0;
	double M_LastSeconds = 0.0;
};
