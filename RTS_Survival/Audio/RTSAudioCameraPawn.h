// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

class APawn;
class APlayerController;

namespace RTSAudioCameraPawn
{
	/**
	 * @brief The camera pawn sounds are heard from. The guest of a co-op match possesses no pawn (ARTSMatchGameMode
	 * gives a remote player none), so asking the controller for its possessed pawn finds nothing there.
	 * @param PlayerController Local player; may be null.
	 * @return ACPPController's camera pawn, else the possessed pawn; null without either.
	 */
	const APawn* Find(const APlayerController* PlayerController);
}
