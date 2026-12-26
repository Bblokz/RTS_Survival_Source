// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderFilmClip.h"

/** What has to happen between two frames of a film. */
struct FWorldBuilderFilmStep
{
	struct FStart
	{
		int32 Clip = INDEX_NONE;
		// Where in the sound to begin: its own offset and what is over already.
		float SoundSeconds = 0.f;
	};

	// Places in the list of pieces.
	TArray<FStart> Starts;
	TArray<int32> Stops;
	// Explosions, fires and shakes that happen now.
	TArray<int32> Effects;
};

/** Decides what a film starts and stops, and when. Knows no level, so that the tests can ask it. */
class FWorldBuilderFilmCues
{
public:
	/** @param Clips The pieces of one film. @param FilmSeconds Nothing begins or goes on after it. */
	void Begin(TArray<FWorldBuilderFilmClip> Clips, float FilmSeconds);
	/**
	 * @brief Goes on to a time. A frame may be long: an effect in between still happens once, and a piece that began and ended in it
	 * does not begin. A jump, back or forward, starts the sounds in the middle and leaves the effects in between out.
	 * @param bIsPlaying False while the player holds or moves the playhead: every sound stops, and no effect happens.
	 */
	FWorldBuilderFilmStep Advance(float Seconds, bool bIsPlaying);
	/** @return What still sounds has to stop. */
	TArray<int32> End();
	const TArray<FWorldBuilderFilmClip>& GetClips() const { return M_Clips; }
	const TSet<int32>& GetSounding() const { return M_Sounding; }
	float GetFilmSeconds() const { return M_FilmSeconds; }

	// A frame longer than this is a jump.
	static constexpr float JumpSeconds = 1.f;

private:
	TArray<FWorldBuilderFilmClip> M_Clips;
	float M_FilmSeconds = 0.f;
	// Unset before the first frame and after a pause.
	TOptional<float> M_LastSeconds;
	TSet<int32> M_Sounding;
};
