// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "PortraitSubtitleTypes.h"

/** Gives typed text the times that a voice line has, so the subtitle box can reveal it word by word. */
namespace SubtitleTextTiming
{
	/**
	 * @return The text in pieces that fit the subtitle box, with a pause to read after each; empty for blank text.
	 * The first word waits for the portrait to fade in.
	 */
	TArray<FCinematicTranscriptSentence> MakeSentences(const FString& Text);
	/** @return How long the text stays on the screen in seconds. */
	float GetSeconds(const TArray<FCinematicTranscriptSentence>& Sentences);
}
