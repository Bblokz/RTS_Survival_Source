// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

/** @brief When searchlight shutters open and close, and how far they are. Knows no world, so tests can run it. */
struct FSearchlightShutterMotion
{
	/** @return 0 closed, 1 open. */
	float GetOpenAlpha() const { return M_OpenAlpha; }
	bool GetIsAtRest() const { return M_OpenAlpha == M_WantedAlpha; }

	/**
	 * @brief Call every tick, also at rest.
	 * @param bIsFighting Whether the turret has a target now.
	 * @param DeltaTime Time since the previous call.
	 * @param MoveSeconds Time from closed to open.
	 * @param StayOpenSeconds How long the shutters wait for a new target.
	 * @return Whether the slats moved.
	 */
	bool Advance(const bool bIsFighting, const float DeltaTime, const float MoveSeconds, const float StayOpenSeconds)
	{
		M_SecondsLeftOpen = bIsFighting ? StayOpenSeconds : FMath::Max(M_SecondsLeftOpen - DeltaTime, 0.f);
		const bool bWasAtRest = GetIsAtRest();
		M_WantedAlpha = bIsFighting || M_SecondsLeftOpen > 0.f ? 1.f : 0.f;
		if (GetIsAtRest())
		{
			return false;
		}
		// At rest the time between two calls is long; the slats start to move only now.
		constexpr float FirstStepSeconds = 0.02f;
		constexpr float ShortestMoveSeconds = 0.05f;
		const float StepSeconds = bWasAtRest ? FMath::Min(DeltaTime, FirstStepSeconds) : DeltaTime;
		M_OpenAlpha = FMath::FInterpConstantTo(M_OpenAlpha, M_WantedAlpha, StepSeconds,
		                                       1.f / FMath::Max(MoveSeconds, ShortestMoveSeconds));
		if (FMath::IsNearlyEqual(M_OpenAlpha, M_WantedAlpha))
		{
			M_OpenAlpha = M_WantedAlpha;
		}
		return true;
	}

private:
	float M_OpenAlpha = 0.f;
	float M_WantedAlpha = 0.f;
	float M_SecondsLeftOpen = 0.f;
};
