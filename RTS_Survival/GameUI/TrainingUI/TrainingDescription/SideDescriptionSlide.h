// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * Slides a description out from under the panel on its right and back again. Moving from one training option to the next
 * closes and opens it within a frame or two, so it goes on from where it is instead of starting over. No widgets in here,
 * so the timing can be tested on its own.
 */
struct FSideDescriptionSlide
{
	static constexpr float OpenSeconds = 0.2f;
	static constexpr float CloseSeconds = 0.12f;
	// UI units to the right of its resting place where the description starts.
	static constexpr float SlideDistance = 70.f;

	void Open() { bM_IsOpen = true; }
	void Close() { bM_IsOpen = false; }

	/**
	 * @brief Moves the slide on.
	 * @param DeltaSeconds Real time, so it also runs while the game is paused.
	 * @return Whether the description has moved and has to be placed again.
	 */
	bool Advance(const float DeltaSeconds)
	{
		const float TargetAlpha = bM_IsOpen ? 1.f : 0.f;
		if (M_OpenAlpha == TargetAlpha)
		{
			return false;
		}
		const float Step = DeltaSeconds / (bM_IsOpen ? OpenSeconds : CloseSeconds);
		M_OpenAlpha = bM_IsOpen ? FMath::Min(M_OpenAlpha + Step, 1.f) : FMath::Max(M_OpenAlpha - Step, 0.f);
		return true;
	}

	bool GetIsFullyClosed() const { return not bM_IsOpen && M_OpenAlpha <= 0.f; }

	/** @return 0 while closed, 1 at rest; fast at first and slowing down at the end. */
	float GetEasedAlpha() const
	{
		const float Remaining = 1.f - M_OpenAlpha;
		return 1.f - Remaining * Remaining * Remaining;
	}

	/** @return How far right of its resting place the description is; exactly 0 at rest, which keeps the text sharp. */
	float GetOffset() const { return (1.f - GetEasedAlpha()) * SlideDistance; }

private:
	bool bM_IsOpen = false;
	float M_OpenAlpha = 0.f;
};
