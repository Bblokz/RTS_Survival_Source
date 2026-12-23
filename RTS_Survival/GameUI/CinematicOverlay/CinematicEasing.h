// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

/** Easing shared by the mission location intro, the camera tour and the co-op films, so they move the same way. */
namespace CinematicEasing
{
	inline float EaseInOutSine(const float Alpha)
	{
		return 0.5f - 0.5f * FMath::Cos(PI * FMath::Clamp(Alpha, 0.f, 1.f));
	}

	inline float EaseOutCubic(const float Alpha)
	{
		return 1.f - FMath::Pow(1.f - FMath::Clamp(Alpha, 0.f, 1.f), 3.f);
	}

	/** @return How far ElapsedSeconds is through the phase, 0..1; a phase without length is a step. */
	inline float GetPhase(const float ElapsedSeconds, const float StartSeconds, const float LengthSeconds)
	{
		if (LengthSeconds <= KINDA_SMALL_NUMBER)
		{
			return ElapsedSeconds >= StartSeconds ? 1.f : 0.f;
		}
		return FMath::Clamp((ElapsedSeconds - StartSeconds) / LengthSeconds, 0.f, 1.f);
	}
}
