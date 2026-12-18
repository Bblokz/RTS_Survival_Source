// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

namespace RTSWeaponReplay
{
	constexpr double HoldSeconds = 0.3;
	constexpr double GraceSeconds = 1.0;
	constexpr double UnboundedTimeout = 60.0;

	inline double StopTime(const double LaunchTime, const uint16 FlightMs)
	{
		constexpr double MillisecondsToSeconds = 0.001;
		return LaunchTime + (FlightMs ? FlightMs * MillisecondsToSeconds : UnboundedTimeout);
	}

	inline double DrawTime(const double Now, const double Stop)
	{
		return FMath::Min(Now, Stop);
	}

	inline bool Expired(const double Now, const double Stop)
	{
		return Now > Stop + GraceSeconds;
	}

	inline bool HoldImpact(const bool bKnown, const double Now, const double Deadline)
	{
		return not bKnown && Now < Deadline;
	}

	inline int32 FirstRound(const int32 Count, const float Interval, const float Late)
	{
		return Interval > 0.f ? FMath::Clamp(FMath::FloorToInt(Late / Interval), 0, Count) : 0;
	}

	inline FVector Position(const FVector& Start, const FVector& Velocity, const double Gravity, const double Time)
	{
		return Start + Velocity * Time + FVector::UpVector * (0.5 * Gravity * Time * Time);
	}

	inline bool CorrectYaw(const double Local, const double Host)
	{
		constexpr double Tolerance = 8.0;
		return FMath::Abs(FMath::FindDeltaAngleDegrees(Local, Host)) > Tolerance;
	}
}
