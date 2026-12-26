// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "WorldBuilderSamples.h"

/**
 * @brief Reads the sound files of the player. The game reads wav and ogg itself; Windows reads mp3, flac, m4a, aac and wma. Only files that
 * the player chooses on their own PC come here: a map file has its sounds as Opus.
 */
namespace WorldBuilderSoundReader
{
	/** @return Such as "wav", without a dot, in the order in which the screen shows them. */
	const TArray<FString>& GetExtensions();
	/** @return Whether the name of a file ends in one of them. */
	bool GetCanRead(const FString& FilePath);

	struct FResult
	{
		// Empty when Error is set.
		FWorldBuilderSamples Samples;
		// Only the first WorldBuilderOwnSoundLimits::MaxSeconds of a longer file were read.
		bool bIsCutOff = false;
		// For the player.
		FText Error;
	};

	/** Any thread but the game thread, which would stand still. More than two channels become two. */
	FResult Read(const FString& FilePath);
	/** The parts of Read, for the tests. @param Rate Of the samples as they are. @param Channels As many as there are. */
	FWorldBuilderSamples Convert(const TArray<float>& Interleaved, int32 Channels, int32 Rate);
	bool ReadWav(const TArray<uint8>& File, FResult& OutResult);
}
