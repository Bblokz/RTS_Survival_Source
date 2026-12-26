// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "CoreMinimal.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"

class APawn;
class UWorldBuilderTerrain;

/** @brief What the tests that play a custom map measure, alone or in co-op. */
namespace WorldBuilderTestChecks
{
	struct FGroundResult
	{
		int32 Samples = 0;
		int32 Misses = 0;
		float LargestErrorCm = 0.f;

		bool GetIsGood() const;
		FString ToString() const;
	};

	/** Compares what the ground collides with to the heights of the map, all over the map. */
	FGroundResult MeasureGround(const UWorld& World, const UWorldBuilderTerrain& Terrain);
	bool GetIsVisible(const AActor* Actor);
	/** @return Catalog ids of the objects of the map that are not in the level, without everything that has an owner. */
	FString ListMissingObjects(const FWorldBuilderDocument& Document, const TArray<TWeakObjectPtr<AActor>>& Actors);
	TSharedPtr<FWorldBuilderDocument> LoadMapNamed(const FString& Name);
	/** @return How many lights of the map are on when a match starts; on a skirmish map no trigger could turn on the others. */
	int32 CountLampsAtStart(const FWorldBuilderDocument& Document);
	int32 CountFogAtStart(const FWorldBuilderDocument& Document);
	int32 CountActorsOfPlayer(const UWorld& World, int32 Player);
	/** @return Squads and vehicles of the player that are at most this far from the place. */
	int32 CountUnitsNear(const UWorld& World, int32 Player, const FVector2D& Place, double RadiusCm);
	void DestroyUnit(AActor& Unit);
	/** @return Whether a widget of this class is on the screen with these words in one of its lines. */
	bool GetIsShown(const UWorld& World, const UClass& WidgetClass, const FString& Words);
	/**
	 * @brief The tests mostly run without sound; then it is enough that this PC could play an imported sound of a film out of its own map.
	 * @return Whether an imported sound plays now.
	 */
	bool GetPlaysOwnSound(UWorld& World, const FWorldBuilderMission& Mission);
	/** @return How many sounds of this world the mixer itself still plays, or only the imported ones; unset without a mixer. */
	TOptional<int32> CountSoundsInMixer(const UWorld& World, bool bOnlyOwn);
	/** Presses the start button of a match when it waits for that. */
	void StartGame(const UWorld& World);
	struct FViewResult
	{
		double HeightCm = 0.0;
		double Pitch = 0.0;
		FString Details;

		/** @return Whether the player looks down on the battlefield from above it. */
		bool GetIsGood() const;
	};

	/** @return The camera of this PC's player. A co-op guest never possesses it, so its controller has no pawn. */
	const APawn* GetPlayerCamera(const UWorld& World);
	/** Tells where the picture on the screen is taken from: a match can run well behind a black screen. */
	FViewResult MeasureView(const UWorld& World, const UWorldBuilderTerrain& Terrain);
	/** @return What the portrait on the screen says at the moment; empty without a portrait and while it fades in. */
	FString GetShownMessage(const UWorld& World);
	/** @return Whether a message, which appears word by word, stands on the screen up to its last word. */
	bool GetIsEndOf(const FString& Shown, const FString& Message);
	/** @return The material behind the light function on the sun of the level; empty without one. */
	FString GetSunClouds(const UWorld& World);
	/** Saves the next frame; the engine itself writes no picture files in a Shipping build. */
	void RequestPicture(const FString& File, bool bShowUI);
	/** Saves a picture with the interface, when the game was started with -RTSWorldBuilderShots=<folder>. */
	void TakePicture(const FString& Name);
}

#endif
