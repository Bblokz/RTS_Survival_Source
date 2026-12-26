// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/GameUI/CameraTour/MissionCameraTourTypes.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderOwnSound.h"

class UWorld;
class UWorldBuilderKeepHQMission;
class FWorldBuilderMatchFilm;

/** Something that takes the whole screen for a while: a camera flight, or a title when it has no shots. */
struct FWorldBuilderFilm
{
	TArray<FMissionCameraTourShot> Shots;
	FText Title;
	FText Date;
	TArray<FWorldBuilderFilmClip> Clips;
	TArray<FWorldBuilderOwnSound> OwnSounds;
	float ShotSeconds = 0.f;
};

/** When films may begin and when they have to be over. Knows no level, so that the tests can ask it. */
class FWorldBuilderFilmClock
{
public:
	/**
	 * @brief A few films may follow each other. Then the player gets some time before the next one, so that a trigger that
	 * repeats cannot take the screen away for good.
	 * @param Seconds Of a clock that never stops.
	 */
	bool TryAsk(double Seconds);
	/** @return Whether the next film has waited too long for the screen; it would no longer fit the moment. */
	bool GetIsTooLate(double Seconds) const;
	/** @param LengthSeconds What the film should take. */
	void Begin(double Seconds, float LengthSeconds);
	/** @return Whether the film should have been over long ago. */
	bool GetRunsTooLong(double Seconds) const;
	/** Call when a film is over or was left out. @param bIsLast Whether no other one waits. */
	void End(double Seconds, bool bIsLast);

private:
	bool bM_IsBusy = false;
	int32 M_InARow = 0;
	double M_WaitsSinceSeconds = 0.0;
	double M_LatestEndSeconds = 0.0;
	// Below zero before the first one.
	double M_LastEndSeconds = -1.0;
};

/**
 * @brief The camera flights and titles of triggers for the person at this PC, and in co-op the intro too. The hidden mission of
 * the headquarters plays them, or UWorldBuilderFilmPlayer in co-op. It gives the screen back by itself; this looks after it with
 * an own clock, and ends everything when the match does.
 */
class FWorldBuilderFilms
{
public:
	/** @return Whether it will play, as soon as the screen is free. */
	bool Ask(const UWorld& World, FWorldBuilderFilm Film);
	/** Call again and again. @param Mission Plays the films; without it nothing happens. */
	void Advance(UWorld& World, UWorldBuilderKeepHQMission* Mission, FWorldBuilderMatchFilm& MatchFilm);
	/** Gives the screen back and plays nothing any more. Call when the match is decided or the headquarters is lost. */
	void EndAll(UWorldBuilderKeepHQMission* Mission);
	bool GetIsPlaying() const { return bM_IsPlaying; }
	/** @return How many films have begun so far. */
	int32 GetBegun() const { return M_Begun; }

private:
	void TryBegin(UWorld& World, UWorldBuilderKeepHQMission& Mission, FWorldBuilderMatchFilm& MatchFilm);
	/** Call when the first film in the list is over, or left out. */
	void EndFirst(double Seconds);

	TArray<FWorldBuilderFilm> M_Films;
	FWorldBuilderFilmClock M_Clock;
	bool bM_IsPlaying = false;
	bool bM_MayPlay = true;
	int32 M_Begun = 0;
};
