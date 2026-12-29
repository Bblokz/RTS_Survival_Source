// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

/** @brief Adds the milliseconds of its scope to a number. */
class FPurpleDeathPartTimer
{
public:
	explicit FPurpleDeathPartTimer(double& Ms) : M_Ms(Ms), M_Start(FPlatformTime::Seconds()) {}

	~FPurpleDeathPartTimer()
	{
		constexpr double MsPerSecond = 1000.0;
		M_Ms += (FPlatformTime::Seconds() - M_Start) * MsPerSecond;
	}

	FPurpleDeathPartTimer(const FPurpleDeathPartTimer&) = delete;
	FPurpleDeathPartTimer& operator=(const FPurpleDeathPartTimer&) = delete;

private:
	double& M_Ms;
	double M_Start;
};
