// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "Sound/SoundWaveProcedural.h"
#include "WorldBuilderSoundImport.h"

#include "WorldBuilderSampleWave.generated.h"

/** @brief Lets the trim window listen to a range without copying the recording or waiting for it to be packed. */
UCLASS(Transient)
class UWorldBuilderSampleWave : public USoundWaveProcedural
{
	GENERATED_BODY()

public:
	/**
	 * @brief Each listen gets its own cursor so a seek cannot race the mixer.
	 * @param Outer The widget making the preview.
	 * @param Samples The shared recording.
	 * @param Settings The range, fades and row to hear.
	 * @param Gain The baked loudness correction; the component applies playback volume separately.
	 * @param FromFrame The first source frame to play.
	 * @param bProtectCut Whether to add the same short fades as packing.
	 * @return Null if there are no playable frames.
	 */
	static UWorldBuilderSampleWave* Make(UObject* Outer, const TSharedPtr<const FWorldBuilderSamples, ESPMode::ThreadSafe>& Samples,
	                                    const FWorldBuilderImportSettings& Settings, float Gain, int32 FromFrame, bool bProtectCut);

	virtual int32 OnGeneratePCMAudio(TArray<uint8>& OutAudio, int32 NumSamples) override;

private:
	int16 GetPreviewSample(int16 Sample, int32 Frame) const;

	TSharedPtr<const FWorldBuilderSamples, ESPMode::ThreadSafe> M_Samples;
	FWorldBuilderSampleRange M_Range;
	int32 M_FadeInFrames = 0;
	int32 M_FadeOutFrames = 0;
	float M_Gain = 1.f;
	// Only the mixer advances this cursor after Make.
	int32 M_Frame = 0;
};
