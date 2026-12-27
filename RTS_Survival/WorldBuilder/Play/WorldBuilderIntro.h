// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/GameUI/CameraTour/MissionCameraTourTypes.h"
#include "RTS_Survival/Missions/MissionClasses/DontLoseHQMission/DontLoseHQMission.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderShot.h"

#include "WorldBuilderIntro.generated.h"

struct FCameraTourPose;
struct FWorldBuilderFilm;

/** Turns the shots of a map into a camera tour of the game. */
namespace WorldBuilderIntro
{
	/** @return How far around its focus a view sees ground, up to the top corners of the screen. */
	float GetSeenRadius(const FWorldBuilderView& View);
	/** @param GetGroundZ Height of the ground at a place. */
	TArray<FMissionCameraTourShot> MakeTour(const TArray<FWorldBuilderShot>& Shots,
	                                        TFunctionRef<double(const FVector2D&)> GetGroundZ);
	/** @return Where the camera of the match hangs for a pose of a tour. */
	FVector GetEye(const FCameraTourPose& Pose);
	/** @return How long the shots take before the camera starts its return. */
	float GetShotSeconds(const TArray<FMissionCameraTourShot>& Tour);
	/** @return How long the camera of the game takes for these shots, with the way back to the player's view. */
	float GetTourSeconds(const TArray<FMissionCameraTourShot>& Tour);
	/** @return How long a flight or a title takes. */
	float GetFilmSeconds(const FWorldBuilderFilm& Film);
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
	using UMissionBase::GetCameraTourSeconds;
};

/**
 * @brief Plays the intro, flights and titles of a co-op map on its own PC, for the host and the guest alike. The mission
 * manager never starts it: co-op has no missions, a guest may not start any, and its director says who has lost.
 */
UCLASS()
class UWorldBuilderFilmPlayer : public UWorldBuilderKeepHQMission
{
	GENERATED_BODY()

public:
	/** @return Null when the level has no mission manager; there are no films then. */
	static UWorldBuilderFilmPlayer* Make(const UObject& WorldContext);
	/**
	 * @brief Lifts the fog around the shots for both players. Call on the host, which decides what both see; the guest's own
	 * PC could not do it.
	 * @param SecondsBefore How long the films that come before it may still take.
	 */
	void RevealFor(const TArray<FMissionCameraTourShot>& Shots, float SecondsBefore);

protected:
	/** Nothing starts: it only borrows the screen. */
	virtual void OnMissionStart() override;
};
