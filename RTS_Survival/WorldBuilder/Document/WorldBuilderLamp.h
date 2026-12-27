// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

/** The ready-made lights. They are only a start for the sliders and are not in the map files. */
enum class EWorldBuilderLampKind : uint8
{
	StreetLamp,
	Searchlight,
	CampFire,
	RadixiteGlow,
	AlarmLamp,
	Count
};

/** Written into saved maps: never change the order. */
enum class EWorldBuilderLampShape : uint8
{
	// Shines all around.
	Point,
	Spot,
	Count
};

/** How the brightness changes over time. Written into saved maps: never change the order. */
enum class EWorldBuilderLampRhythm : uint8
{
	Steady,
	// Uneven, like a fire.
	Flicker,
	// Slowly up and down, like an alarm.
	Pulse,
	Count
};

namespace WorldBuilderLampLimits
{
	// The cost of a light is the part of the screen that it reaches, so both their number and their reach have an end.
	inline constexpr int32 MaxLamps = 60;
	inline constexpr float MinRadiusCm = 200.f;
	inline constexpr float MaxRadiusCm = 4000.f;
	inline constexpr float MinHeightCm = 20.f;
	inline constexpr float MaxHeightCm = 2500.f;
	inline constexpr float MinBrightness = 0.05f;
	inline constexpr float MaxBrightness = 3.f;
	// Degrees below the horizon.
	inline constexpr float MinTilt = 5.f;
	inline constexpr float MaxTilt = 90.f;
	// Whole angle of the cone.
	inline constexpr float MinCone = 5.f;
	inline constexpr float MaxCone = 120.f;
}

/** Everything the player can change about a light but its place. */
struct FWorldBuilderLampLook
{
	EWorldBuilderLampShape Shape = EWorldBuilderLampShape::Point;
	EWorldBuilderLampRhythm Rhythm = EWorldBuilderLampRhythm::Steady;
	FLinearColor Color = FLinearColor(1.f, 0.72f, 0.38f);
	float Brightness = 0.9f;
	// How far the light reaches.
	float RadiusCm = 1400.f;
	// Of the light above the ground.
	float HeightCm = 550.f;
	// These two only count for a spot.
	float Tilt = 45.f;
	float Cone = 40.f;

	bool operator==(const FWorldBuilderLampLook& Other) const = default;
};

/** A light that the player placed. Like the objects it stands above the ground, also after the ground is sculpted. */
struct FWorldBuilderLamp
{
	int32 Key = INDEX_NONE;
	FVector2D Position = FVector2D::ZeroVector;
	// Where a spot shines to.
	float Yaw = 0.f;
	FWorldBuilderLampLook Look;
	// A trigger turns it on.
	bool bIsOffAtStart = false;

	bool operator==(const FWorldBuilderLamp& Other) const = default;
};

namespace WorldBuilderLamps
{
	const FWorldBuilderLamp* Find(const TArray<FWorldBuilderLamp>& Lamps, int32 Key);
	FWorldBuilderLampLook MakeLook(EWorldBuilderLampKind Kind);
	/** Brings every number back into its limits, also those that are no numbers at all; the place on the map is not checked. */
	void KeepInLimits(FWorldBuilderLamp& Lamp);
	/** @return Whether two lights shine the same way from the same place; the direction of a light without a cone does not count. */
	bool GetIsSame(const FWorldBuilderLamp& One, const FWorldBuilderLamp& Other, double ReachCm);

	/** @return Where the middle of a spot meets flat ground, no further away than it reaches. */
	FVector2D GetAim(const FWorldBuilderLamp& Lamp);
	/**
	 * @brief Turns and tilts a spot, so that its middle meets the ground at a place.
	 * @param DropCm How far the ground there is below the light; left out, the ground is flat.
	 */
	void AimAt(FWorldBuilderLamp& Lamp, const FVector2D& Place, const TOptional<double>& DropCm = {});
	/** @return The share of its brightness that a light has at a moment, from 0 to a little over 1. */
	float GetRhythm(EWorldBuilderLampRhythm Rhythm, int32 Key, double Seconds);
}
