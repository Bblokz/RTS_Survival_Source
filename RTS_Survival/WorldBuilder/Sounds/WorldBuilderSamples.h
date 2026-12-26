// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderOwnSound.h"

/** A sound file in memory, unpacked: always 48 kHz, one or two channels. */
struct FWorldBuilderSamples
{
	// The channels take turns.
	TArray<int16> Samples;
	int32 Channels = 1;

	int32 GetFrames() const { return Channels > 0 ? Samples.Num() / Channels : 0; }
	float GetSeconds() const { return static_cast<float>(GetFrames()) / WorldBuilderOwnSoundLimits::SampleRate; }
};

/** A part of a sound, in frames; End is the first one behind it. */
struct FWorldBuilderSampleRange
{
	int32 Start = 0;
	int32 End = 0;

	int32 Num() const { return End - Start; }
	bool operator==(const FWorldBuilderSampleRange& Other) const = default;
};
