// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

struct FWorldBuilderLighting;

/** The ready-made looks. They are only a start for the sliders and are not in the map files. */
enum class EWorldBuilderFogKind : uint8
{
	MorningMist,
	// The three kinds of haze that the Berlin map has.
	CityHaze,
	BlackSmoke,
	RadixiteHaze,
	Dust,
	ThickFog,
	Count
};

namespace WorldBuilderFogLimits
{
	// The Berlin map lays its haze on 41 squares. See "Local fog" in Docs/WorldBuilder/WorldBuilder.md for the cost.
	inline constexpr int32 MaxSquares = 40;
	inline constexpr float MinSizeCm = 1000.f;
	inline constexpr float MaxSizeCm = 16000.f;
	inline constexpr float MinHeightCm = 50.f;
	inline constexpr float MaxHeightCm = 2000.f;
	inline constexpr float MinCloudSizeCm = 800.f;
	inline constexpr float MaxCloudSizeCm = 12000.f;
	inline constexpr float MaxDriftCm = 800.f;
	inline constexpr float MinBrightness = 0.1f;
	inline constexpr float MaxBrightness = 2.f;
}

/** Everything the player can change about how a square of fog looks. */
struct FWorldBuilderFogLook
{
	FLinearColor Color = FLinearColor(0.27f, 0.26f, 0.24f);
	// Top of the fog above the ground.
	float HeightCm = 650.f;
	// From 0 to 1; the thickest fog still lets units show through.
	float Density = 0.67f;
	float Brightness = 1.f;
	// From 0, as bright as the sun of the map makes it, to 1, which shines by itself.
	float Glow = 0.f;
	// From 0, a closed blanket, to 1, a few wisps.
	float Gaps = 0.7f;
	float CloudSizeCm = 4200.f;
	// Per second.
	float DriftCm = 140.f;
	// Where the wind blows to, in the world; turning the square does not turn the wind.
	float DriftYaw = 78.f;
	// Share of the way from the edge to the middle in which the fog fades out.
	float SoftEdge = 0.6f;

	bool operator==(const FWorldBuilderFogLook& Other) const = default;
};

/** A square of drifting fog that lies on the ground. It is only a look: units see and shoot through it. */
struct FWorldBuilderFog
{
	int32 Key = INDEX_NONE;
	// Middle of the square.
	FVector2D Position = FVector2D::ZeroVector;
	// Whole length of both sides.
	FVector2D SizeCm = FVector2D(8000.0, 8000.0);
	float Yaw = 0.f;
	FWorldBuilderFogLook Look;
	// A trigger shows it.
	bool bIsHiddenAtStart = false;

	bool operator==(const FWorldBuilderFog& Other) const = default;
};

namespace WorldBuilderFogs
{
	const FWorldBuilderFog* Find(const TArray<FWorldBuilderFog>& Squares, int32 Key);
	FWorldBuilderFogLook MakeLook(EWorldBuilderFogKind Kind);
	/** Brings every number back into its limits, also those that are no numbers at all; the place on the map is not checked. */
	void KeepInLimits(FWorldBuilderFog& Square);

	/** @return A place seen from the middle of the square, along its sides. */
	FVector2D GetLocal(const FWorldBuilderFog& Square, const FVector2D& Place);
	/** @return The four corners in order around the square. */
	TArray<FVector2D> GetCorners(const FWorldBuilderFog& Square);
	/** @return The smallest square over a place, because a larger one can be clicked beside it; null without one. */
	const FWorldBuilderFog* FindAt(const TArray<FWorldBuilderFog>& Squares, const FVector2D& Place);

	/**
	 * @brief Finds the side or corner of a square that a place is on.
	 * @param ReachCm How far beside the line still counts, inwards and outwards.
	 * @return For X and Y each -1, 0 or 1: which side is held. Zero for neither.
	 */
	FIntPoint FindHandle(const FWorldBuilderFog& Square, const FVector2D& Place, double ReachCm);
	/**
	 * @brief Pulls a side or corner; what lies across from it stays where it is.
	 * @param Start The square when the pull began.
	 * @param Handle From FindHandle.
	 * @param Pull How far the mouse has moved over the ground since then.
	 */
	FWorldBuilderFog Resize(const FWorldBuilderFog& Start, const FIntPoint& Handle, const FVector2D& Pull);

	/** @return Whether two squares cover the same ground with the same look; a square that is turned around does. */
	bool GetIsSame(const FWorldBuilderFog& One, const FWorldBuilderFog& Other, double ReachCm);
	/** @return How bright fog without a glow is under the light of the map. */
	float GetLightScale(const FWorldBuilderLighting& Lighting);
}
