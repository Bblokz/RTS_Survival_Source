// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderOwnSound.h"
#include "Sound/SoundWaveProcedural.h"

#include "WorldBuilderOwnSoundWave.generated.h"

class FWorldBuilderSoundDecoder;

/** @brief Plays an imported sound from memory. Made for one time playing: it cannot go back, so whoever jumps makes a new one. */
UCLASS(Transient)
class UWorldBuilderOwnSoundWave : public USoundWaveProcedural
{
	GENERATED_BODY()

public:
	/**
	 * @param Outer Keeps nothing alive; the audio component that plays it does.
	 * @param Sound Its track gives the sound class, so that the volume sliders of the game count.
	 * @param FromSeconds Where in the sound it begins.
	 * @return Null when the sound is not good or already over there.
	 */
	static UWorldBuilderOwnSoundWave* Make(UObject* Outer, const FWorldBuilderOwnSound& Sound, float FromSeconds);

	/** Silence once the sound is over. Runs on an audio thread. */
	virtual int32 OnGeneratePCMAudio(TArray<uint8>& OutAudio, int32 NumSamples) override;

private:
	// Only the audio thread uses it after Make.
	TSharedPtr<FWorldBuilderSoundDecoder, ESPMode::ThreadSafe> M_Decoder;
};
