// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderCaptureWatch.h"

int32 FWorldBuilderCaptureWatch::Look(const FWorldBuilderCaptureSight& Now, const float PassedSeconds)
{
	const int32 Capturer = FindCapturer(Now, PassedSeconds);
	bM_SaysHolder |= Now.bSaysHolder;
	M_Holder = bM_SaysHolder ? Now.HoldingPlayer : Capturer != INDEX_NONE ? Capturer : M_Holder;
	M_Last = Now;
	return Capturer;
}

int32 FWorldBuilderCaptureWatch::FindCapturer(const FWorldBuilderCaptureSight& Now, const float PassedSeconds) const
{
	// The clocks of the game run in whole frames.
	constexpr float FrameSeconds = 0.1f;
	if (Now.bSaysHolder)
	{
		return Now.HoldingPlayer != M_Last.HoldingPlayer ? Now.HoldingPlayer : INDEX_NONE;
	}
	const bool bHasEnded = M_Last.CapturingPlayer != INDEX_NONE && Now.CapturingPlayer == INDEX_NONE;
	// One that was destroyed during the capture had more time left.
	const bool bWasAlmostDone = M_Last.SecondsLeft <= PassedSeconds + FrameSeconds;
	return bHasEnded && not Now.bIsUntaken && not M_Last.bSaysHolder && bWasAlmostDone ? M_Last.CapturingPlayer : INDEX_NONE;
}
