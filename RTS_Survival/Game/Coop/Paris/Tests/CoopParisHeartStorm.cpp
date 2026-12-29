// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoopParisHeartStorm.h"

namespace CoopParisHeartStormPrivate
{
	constexpr double PatienceSeconds = 120.0;
	constexpr int32 AfterPatience = 4;
	constexpr double LongestWaitSeconds = 240.0;
	constexpr int32 LeastRest = 3;
	// Tanks drove about this fast through the cover in the match of 26 December, turns included.
	constexpr double WayOutCmPerSecond = 350.0;
	// The clock of a medium tank that drives: 45 s standing, a third as fast while driving.
	constexpr double DrivingSeconds = 135.0;
	// From 0.6 on the growth slows a tank; a little later it still gets out.
	constexpr double OutsideAtShare = 0.65;
}

bool FCoopParisHeartStorm::GetSetsOut(const FCoopParisHeartCount& Count, const double WaitedSeconds)
{
	using namespace CoopParisHeartStormPrivate;
	return Count.Ready >= WantedTanks || (WaitedSeconds >= PatienceSeconds && Count.Ready >= AfterPatience)
		|| (WaitedSeconds >= LongestWaitSeconds && Count.Ready > 0);
}

bool FCoopParisHeartStorm::GetIsOver(const FCoopParisHeartCount& Count, const int32 Began)
{
	return Count.Fighting < FMath::Clamp(Began, 1, CoopParisHeartStormPrivate::LeastRest);
}

bool FCoopParisHeartStorm::GetMustLeave(const float ClockShare, const double WayOutCm)
{
	using namespace CoopParisHeartStormPrivate;
	return ClockShare > 0.f && ClockShare + WayOutCm / WayOutCmPerSecond / DrivingSeconds >= OutsideAtShare;
}

bool FCoopParisHeartStorm::Step(const FCoopParisHeartCount& Count, const double Now)
{
	if (not bM_IsOn)
	{
		bM_IsOn = true;
		M_Since = Now;
	}
	const bool bChanges = bM_IsAttacking ? GetIsOver(Count, M_Began) : GetSetsOut(Count, Now - M_Since);
	if (not bChanges)
	{
		return false;
	}
	bM_IsAttacking = not bM_IsAttacking;
	M_Since = Now;
	M_Wave += bM_IsAttacking ? 1 : 0;
	M_Began = bM_IsAttacking ? Count.Ready : 0;
	return true;
}
