// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

struct FWorldBuilderMission;
struct FWorldBuilderShot;

/** What the player sees of a film: shots that belong together. */
struct FWorldBuilderFilmInfo
{
	int32 Number = INDEX_NONE;
	FText Name;
	int32 ShotCount = 0;
	float Seconds = 0.f;
};

/**
 * The films of a map. A film is not saved as such: its shots have its number (FWorldBuilderShot::Flight). Number 0 is the
 * intro, which plays before a mission; triggers play the others.
 */
namespace WorldBuilderFilmList
{
	inline constexpr int32 Intro = 0;

	/** @return Whether triggers can play the film: it is not the intro and has shots. */
	bool GetCanPlay(const TArray<FWorldBuilderShot>& Shots, int32 Number);
	/** @return Whether the map has anything of the film: a film without shots can already have titles, sounds and flags. */
	bool GetHasPieces(const FWorldBuilderMission& Mission, int32 Number);
	/** @return The caption of its first shot, or Film and its number. The intro is always called that. */
	FText GetName(const TArray<FWorldBuilderShot>& Shots, int32 Number);
	/** @return The film; one without shots when nothing has its number. */
	FWorldBuilderFilmInfo Get(const TArray<FWorldBuilderShot>& Shots, int32 Number);
	/** @return The films with shots, by number and without the intro. */
	TArray<FWorldBuilderFilmInfo> List(const TArray<FWorldBuilderShot>& Shots);
	/** @return The number for a new film, if possible one that no trigger names; INDEX_NONE when all are in use. */
	int32 FindFree(const FWorldBuilderMission& Mission);
	/** @return Such as "3 shots". */
	FText GetCountText(const FWorldBuilderFilmInfo& Film);
	/** @return Such as "12.5 s". */
	FText GetSecondsText(float Seconds);
	/** @return Such as "Reinforcements · 3 shots · 12 s". */
	FText GetSummary(const FWorldBuilderFilmInfo& Film);
}
