// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

/** Limits of the intro of a mission map; a longer list in a file is refused. */
namespace WorldBuilderShotLimits
{
	// Of the intro and all flights together.
	inline constexpr int32 MaxShots = 24;
	// Flights have the numbers 1 to 9; 0 is the intro.
	inline constexpr int32 MaxFlight = 9;
	inline constexpr float MinSeconds = 2.f;
	inline constexpr float MaxSeconds = 20.f;
	inline constexpr float MinDistanceCm = 1500.f;
	inline constexpr float MaxDistanceCm = 24000.f;
	// The match camera hangs on an arm that looks down 70 degrees, and a camera tour can lift it by 30 at most.
	inline constexpr float MinPitch = -89.f;
	inline constexpr float MaxPitch = -40.f;
	// The match shows a caption as one line of wide letters.
	inline constexpr int32 MaxCaptionLength = 40;
	// The first seconds of a shot bring the camera over from where the one before it ended.
	inline constexpr float BlendSeconds = 1.5f;
}

/** Where the camera looks: a place on the ground, and from which side and how far away. */
struct FWorldBuilderView
{
	FVector2D Focus = FVector2D::ZeroVector;
	float Yaw = 0.f;
	float Pitch = -55.f;
	float DistanceCm = 7000.f;

	/** @return The nearest view that a match can show. */
	FWorldBuilderView GetClamped() const;

	bool operator==(const FWorldBuilderView& Other) const = default;
};

/** One part of the intro or of a flight: the camera glides from one view to another while a caption shows. */
struct FWorldBuilderShot
{
	FWorldBuilderView From;
	FWorldBuilderView To;
	float Seconds = 5.f;
	FString Caption;
	// What it belongs to: 0 is the intro, and the others start with a trigger.
	int32 Flight = 0;

	bool operator==(const FWorldBuilderShot& Other) const;
};

/** How the intro moves; the builder shows it the way the match's camera tour does. */
namespace WorldBuilderShots
{
	/** @return A view between two others; it turns the short way round. */
	FWorldBuilderView Blend(const FWorldBuilderView& From, const FWorldBuilderView& To, float Alpha);
	float GetTotalSeconds(const TArray<FWorldBuilderShot>& Shots);
	/** @return The shots of the intro (0) or of a flight, in the order of the list. */
	TArray<FWorldBuilderShot> ListFlight(const TArray<FWorldBuilderShot>& Shots, int32 Flight);
	/** @return What place a shot has in its intro or flight, starting with 1. */
	int32 GetNumberInFilm(const TArray<FWorldBuilderShot>& Shots, int32 Index);
	/** @return The shot on the screen at a time, or INDEX_NONE when the intro is over. */
	int32 FindShotAt(const TArray<FWorldBuilderShot>& Shots, float Seconds);
	/**
	 * @brief Works out what the camera shows at a time.
	 * @param Before Where the camera was when the intro began.
	 * @param Seconds Since the start of the intro; after its end this gives the last view.
	 */
	FWorldBuilderView GetViewAt(const TArray<FWorldBuilderShot>& Shots, const FWorldBuilderView& Before, float Seconds);
}
