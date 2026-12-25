// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

/** What a capture point shows at one moment. */
struct FWorldBuilderCaptureSight
{
	// Who is capturing it, or INDEX_NONE.
	int32 CapturingPlayer = INDEX_NONE;
	float SecondsLeft = 0.f;
	// Towers and stations stay and say who holds them; bunkers and guns are gone once they are captured.
	bool bSaysHolder = false;
	int32 HoldingPlayer = INDEX_NONE;
	// It still stands there, and nobody has completed a capture of it.
	bool bIsUntaken = false;
};

/**
 * Tells when a capture point is captured. The game only tells its Blueprint, which puts something else in its place, so
 * this looks again and again and remembers how far the capture was.
 */
class FWorldBuilderCaptureWatch
{
public:
	/**
	 * @param Now Nothing in it when the capture point is gone.
	 * @param PassedSeconds Of the match, since the last look.
	 * @return The player who has captured it since the last look, or INDEX_NONE.
	 */
	int32 Look(const FWorldBuilderCaptureSight& Now, float PassedSeconds);
	/** @return Who has captured it, or INDEX_NONE; also when a tower or station was knocked out or is gone. */
	int32 GetHolder() const { return M_Holder; }

private:
	int32 FindCapturer(const FWorldBuilderCaptureSight& Now, float PassedSeconds) const;

	FWorldBuilderCaptureSight M_Last;
	int32 M_Holder = INDEX_NONE;
	// One that says who holds it never becomes something else.
	bool bM_SaysHolder = false;
};
