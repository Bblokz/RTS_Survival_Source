// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

/** The part of a film that the timeline shows, and how its times become places on the screen. Pixels are slate units. */
class FWorldBuilderTimelineView
{
public:
	static constexpr float MinSecondsWide = 1.f;
	static constexpr float MaxSecondsWide = 1200.f;

	/** @param Pixels Of the rows without their names. */
	void SetWidth(float Pixels);
	float GetWidth() const { return M_Width; }
	float GetStart() const { return M_Start; }
	float GetSecondsWide() const { return M_SecondsWide; }
	float GetEnd() const { return M_Start + M_SecondsWide; }

	float ToPixels(float Seconds) const;
	float ToSeconds(float Pixels) const;
	/** @return How many seconds a distance on the screen is. */
	float GetSecondsFor(float Pixels) const;

	/** Never shows anything from before the start of the film. */
	void SetStart(float Seconds);
	void Scroll(float Seconds) { SetStart(M_Start + Seconds); }
	/**
	 * @brief Shows more or less at a time.
	 * @param Factor Above 1 zooms in.
	 * @param AnchorSeconds The time that stays where it is on the screen, as far as the start of the film allows.
	 */
	void Zoom(float Factor, float AnchorSeconds);
	/** The same as a slider from 0, everything, to 1, as near as it goes; each step feels as large as the one before. */
	void SetZoomShare(float Share, float AnchorSeconds);
	float GetZoomShare() const;
	/** Shows the whole film with a little room behind it. */
	void ShowAll(float FilmSeconds);
	/** Scrolls as little as needed to have a time on the screen, with some room beside it. */
	void Reveal(float Seconds);

	/** @return The time between two numbers on the ruler: 0.1, 0.2, 0.5, 1, 2, 5, 10, 15, 30, 60, 120 or 300, with at least this room. */
	float GetRulerStep(float MinPixels) const;
	/** @return How many parts the small lines make of such a step: 5, or 4 for 60, 120 and 300 (15 s, 30 s, 75 s apart), 3 for 15 and 30. */
	static int32 GetRulerParts(float Step);
	/** @return Such as 0:12.4, or 1:05 when a step is whole seconds. */
	static FString GetTimeText(float Seconds, bool bWithTenths);

private:
	float M_Width = 1000.f;
	float M_Start = 0.f;
	float M_SecondsWide = 30.f;
};
