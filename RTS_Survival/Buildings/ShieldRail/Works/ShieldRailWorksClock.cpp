// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailWorksClock.h"

float ShieldRailWorksClock::GetPhase(const float Clock, const double Now, const float LoopSeconds)
{
	if (Clock < 0.f)
	{
		return FMath::Clamp(-1.f - Clock, 0.f, 1.f);
	}
	if (LoopSeconds <= UE_KINDA_SMALL_NUMBER)
	{
		return 0.f;
	}
	return static_cast<float>(FMath::Frac(FMath::Max(Now - Clock, 0.0) / LoopSeconds));
}

float ShieldRailWorksClock::Stop(const float Clock, const double Now, const float LoopSeconds)
{
	return Clock < 0.f ? Clock : -1.f - GetPhase(Clock, Now, LoopSeconds);
}

float ShieldRailWorksClock::Run(const float Clock, const double Now, const float LoopSeconds)
{
	if (Clock >= 0.f)
	{
		return Clock;
	}
	// A loop that has run for a while cannot be older than the world.
	return static_cast<float>(FMath::Max(Now - GetPhase(Clock, Now, LoopSeconds) * LoopSeconds, 0.0));
}
