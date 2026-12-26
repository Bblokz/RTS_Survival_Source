// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "WorldBuilderSamples.h"

/** What happens to an imported sound before it goes into the map. Plain functions that know no audio device. */
namespace WorldBuilderSoundEdit
{
	/** @return The part without the silence at both ends, with a little room before and behind it; everything when all of it is silent. */
	FWorldBuilderSampleRange FindSound(const FWorldBuilderSamples& Samples);
	/** @return The loud parts between longer silences, such as the lines of one recording; at most MaxPieces, in their order. */
	TArray<FWorldBuilderSampleRange> FindPieces(const FWorldBuilderSamples& Samples, int32 MaxPieces);
	/** @return The samples of one part; the range is brought within the sound first. */
	FWorldBuilderSamples Cut(const FWorldBuilderSamples& Samples, const FWorldBuilderSampleRange& Range);
	/** Lets the sound come and go, and always for a few milliseconds, because a cut in the middle of a wave clicks. */
	void Fade(FWorldBuilderSamples& Samples, float InSeconds, float OutSeconds);
	/**
	 * @brief How much louder or softer a sound has to be to sit among those of the game. Goes by the loud parts, not by the loudest
	 * moment, and never so loud that it clips.
	 * @return The factor for Amplify; 1 for silence.
	 */
	float GetGainLikeGame(const FWorldBuilderSamples& Samples, EWorldBuilderFilmTrack Track);
	/** Keeps the samples within their limits. */
	void Amplify(FWorldBuilderSamples& Samples, float Gain);
	/** @return A number that tells two recordings apart. */
	uint64 GetFingerprint(const FWorldBuilderSamples& Samples);
	/** @param Count How many parts. @return How loud each part is, as FWorldBuilderSound::Peaks: the square root, the loudest is 255. */
	TArray<uint8> MakePeaks(const FWorldBuilderSamples& Samples, int32 Count);
	/** @return The row that a file most likely belongs on, from words in its name, how long it is and how much of it is silent. */
	EWorldBuilderFilmTrack GuessTrack(const FString& FilePath, const FWorldBuilderSamples& Samples);
	/** @return A name for the player from that of the file: no folders, extension, underscores or track number in front. */
	FString MakeName(const FString& FilePath);
}
