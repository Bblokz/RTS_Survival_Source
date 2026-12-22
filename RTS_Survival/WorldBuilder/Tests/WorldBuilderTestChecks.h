// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "CoreMinimal.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"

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
	/** @return Catalog ids of the objects of the map that are not in the level, without the enemy's buildings. */
	FString ListMissingObjects(const FWorldBuilderDocument& Document, const TArray<TWeakObjectPtr<AActor>>& Actors);
	TSharedPtr<FWorldBuilderDocument> LoadMapNamed(const FString& Name);
	int32 CountActorsOfPlayer(const UWorld& World, int32 Player);
	void DestroyUnit(AActor& Unit);
	struct FViewResult
	{
		double HeightCm = 0.0;
		double Pitch = 0.0;
		FString Details;

		/** @return Whether the player looks down on the battlefield from above it. */
		bool GetIsGood() const;
	};

	/** Tells where the picture on the screen is taken from: a match can run well behind a black screen. */
	FViewResult MeasureView(const UWorld& World, const UWorldBuilderTerrain& Terrain);
	/** @return What the portrait on the screen says at the moment; empty without a portrait and while it fades in. */
	FString GetShownMessage(const UWorld& World);
	/** @return Whether a message, which appears word by word, stands on the screen up to its last word. */
	bool GetIsEndOf(const FString& Shown, const FString& Message);
	/** Saves the next frame; the engine itself writes no picture files in a Shipping build. */
	void RequestPicture(const FString& File, bool bShowUI);
	/** Saves a picture with the interface, when the game was started with -RTSWorldBuilderShots=<folder>. */
	void TakePicture(const FString& Name);
}

#endif
