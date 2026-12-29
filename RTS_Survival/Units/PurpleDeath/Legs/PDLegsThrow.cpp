// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDLegsThrow.h"

namespace PDLegsThrowPrivate
{
	constexpr double ShortestThrow = 0.5;

	constexpr double GatherEnd = 0.5;
	constexpr double NumPumps = 3.0;
	constexpr double PumpEnd = 0.54;
	constexpr double PumpDepth = 0.42;
	constexpr double PumpPress = 0.12;
	// The body gives a last push right before the pod leaves.
	constexpr double LastPushStart = 0.55;
	constexpr double LastPush = 0.2;

	constexpr double EmptySeconds = 0.05;
	constexpr double FillStart = 0.12;
	constexpr double SnapSeconds = 0.045;
	constexpr double SnapOut = 0.45;
	constexpr double RingRate = 17.0;
	constexpr double RingFade = 5.0;
	constexpr double RiseSeconds = 0.26;
	constexpr double RiseRate = 7.0;
	constexpr double RiseFade = 4.2;
	constexpr double RiseSize = 0.5;

	/** @return 1 until the end of the throw comes near, then down to 0, so that nothing jumps when it stops. */
	double GetEnd(const double Share)
	{
		return 1.0 - FMath::SmoothStep(0.85, 1.0, Share);
	}

	/** @return The pumps of the sac before the throw, each harder than the last, from 0 to 1. */
	double GetPump(const double Share)
	{
		const double Pumping = FMath::Clamp(Share / PumpEnd, 0.0, 1.0);
		return FMath::Square(FMath::Sin(UE_DOUBLE_PI * NumPumps * Pumping)) * (0.45 + 0.55 * Pumping);
	}
}

void FPDLegsThrow::Start(const double Seconds)
{
	M_Seconds = FMath::Max(Seconds, PDLegsThrowPrivate::ShortestThrow);
	M_Elapsed = 0.0;
}

bool FPDLegsThrow::Update(const double Seconds)
{
	if (not GetIsActive())
	{
		return false;
	}
	const bool bWasLoaded = GetSinceRelease() < 0.0;
	M_Elapsed += Seconds;
	const bool bReleases = bWasLoaded && GetSinceRelease() >= 0.0;
	if (M_Elapsed >= M_Seconds)
	{
		Stop();
	}
	return bReleases;
}

double FPDLegsThrow::GetPress() const
{
	using namespace PDLegsThrowPrivate;
	if (not GetIsActive())
	{
		return 0.0;
	}
	const double Share = GetShare();
	const double Pressed = (1.0 - LastPush) * FMath::SmoothStep(0.0, GatherEnd, Share) + PumpPress * GetPump(Share) +
		LastPush * FMath::SmoothStep(LastPushStart, ReleaseShare, Share);
	const double Since = GetSinceRelease();
	if (Since < 0.0)
	{
		return Pressed;
	}
	const double Rising = -RiseSize * FMath::Sin(RiseRate * Since) * FMath::Exp(-RiseFade * Since);
	return FMath::Lerp(1.0, Rising, FMath::SmoothStep(0.0, RiseSeconds, Since)) * GetEnd(Share);
}

double FPDLegsThrow::GetSqueeze() const
{
	using namespace PDLegsThrowPrivate;
	const double Since = GetSinceRelease();
	if (not GetIsActive() || Since < -EmptySeconds)
	{
		return GetIsActive() ? PumpDepth * GetPump(GetShare()) : 0.0;
	}
	const double Emptied = FMath::SmoothStep(-EmptySeconds, 0.0, Since);
	return Emptied * (1.0 - FMath::SmoothStep(FillStart, (1.0 - ReleaseShare) * M_Seconds, Since));
}

double FPDLegsThrow::GetTravel() const
{
	using namespace PDLegsThrowPrivate;
	if (not GetIsActive())
	{
		return 0.0;
	}
	const double Share = GetShare();
	const double Since = GetSinceRelease();
	if (Since < 0.0)
	{
		return -FMath::SmoothStep(0.0, GatherEnd, Share) * (0.85 + 0.15 * GetPump(Share));
	}
	const double Ringing = SnapOut * FMath::Cos(RingRate * Since) * FMath::Exp(-RingFade * Since);
	return FMath::Lerp(-0.85, Ringing, FMath::SmoothStep(0.0, SnapSeconds, Since)) * GetEnd(Share);
}
