// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

/**
 * @brief When a long test match gets help, so that one run always shows the nests and the finale.
 * -ParisHoldHelp=1500/2000/2500/3000 and -ParisHeartHelp=4200, in seconds since the match began.
 */
class FCoopParisMatchHelp
{
public:
	FCoopParisMatchHelp();
	FCoopParisMatchHelp(const TArray<double>& HoldTimes, double HeartTime);

	/**
	 * @brief The hold may not be above this share any more. Each step opens one nest, so that they are fought one after another.
	 * @return 1 before the first step; 0 after the last one.
	 */
	float GetHoldCeiling(double Seconds) const;
	bool GetHelpsAgainstHeart(const double Seconds) const { return Seconds > M_HeartTime; }

private:
	TArray<double> M_HoldTimes;
	double M_HeartTime = 0.0;
};
