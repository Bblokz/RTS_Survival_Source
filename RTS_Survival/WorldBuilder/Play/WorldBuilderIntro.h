// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/GameUI/CameraTour/MissionCameraTourTypes.h"
#include "RTS_Survival/Missions/MissionClasses/DontLoseHQMission/DontLoseHQMission.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderShot.h"

#include "WorldBuilderIntro.generated.h"

struct FWorldBuilderFilm;

/** Turns the intro of a mission map into a camera tour of the game. */
namespace WorldBuilderIntro
{
	/** @return How far around its focus a view sees ground, up to the top corners of the screen. */
	float GetSeenRadius(const FWorldBuilderView& View);
	/** @param GetGroundZ Height of the ground at a place. */
	TArray<FMissionCameraTourShot> MakeTour(const TArray<FWorldBuilderShot>& Shots,
	                                        TFunctionRef<double(const FVector2D&)> GetGroundZ);
}

/**
 * @brief The hidden mission of every custom mission map: the match is lost with the headquarters. A camera tour needs a
 * mission to play it, and this one is always there.
 */
UCLASS()
class UWorldBuilderKeepHQMission : public UDontLoseHQMission
{
	GENERATED_BODY()

public:
	/** Plays the intro over the player's camera; GetIsCameraTourPlaying tells when it is over. */
	void PlayIntro(const TArray<FMissionCameraTourShot>& Tour);
	/** @return How many seconds the film of a trigger takes, or 0 when it cannot play. Call it only while the screen is free. */
	float PlayFilm(const FWorldBuilderFilm& Film);
	bool GetIsFilmPlaying() const;
	/** Ends the film and gives the screen back at once. */
	void StopFilm();
	// Only missions themselves may ask for these otherwise.
	using UMissionBase::GetIsCameraTourPlaying;
	using UMissionBase::GetCameraTourShotIndex;
};
