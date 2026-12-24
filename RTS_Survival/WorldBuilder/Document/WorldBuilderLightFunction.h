// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Containers/StaticArray.h"

/** The light functions that the player can lay over the sun. Written into saved maps: never change the order. */
enum class EWorldBuilderLightFunction : uint8
{
	// What the template level of the landscape has.
	Landscape,
	None,
	// Up to three cloud pictures over each other; the only one that has masks.
	Masks,
	// The one of most maps of the game, with settings.
	DriftingClouds,
	StormClouds,
	// Those of the Berlin, the first mission, the trains and the Marder map.
	SmokePall,
	Sunbreaks,
	WideSunbreaks,
	GodRays,
	Count
};

/** What can be changed about a light function; each has only some of them. Written into saved maps: add new ones at the end. */
enum class EWorldBuilderCloudSetting : uint8
{
	// Of one cloud, in cm.
	Size,
	// How much light the shadows take away, from 0 to 1.
	Strength,
	Softness,
	// How much of the sky has clouds.
	Cover,
	// Small gaps and wisps in the clouds.
	Detail,
	// In cm.
	DetailSize,
	// In cm per second.
	Drift,
	// Where the clouds drift to.
	DriftYaw,
	Count
};

/** The pictures of clouds. Written into saved maps: never change the order. */
enum class EWorldBuilderCloudMask : uint8
{
	Broad,
	Puffy,
	Patchy,
	Smoky,
	Wispy,
	Veined,
	Count
};

namespace WorldBuilderCloudLimits
{
	inline constexpr int32 MaxMasks = 3;
	inline constexpr float MinSizeCm = 1000.f;
	inline constexpr float MaxSizeCm = 60000.f;
	inline constexpr float MaxDriftCm = 2000.f;
}

struct FWorldBuilderCloudLayer
{
	EWorldBuilderCloudMask Mask = EWorldBuilderCloudMask::Broad;
	float SizeCm = 14000.f;
	float DriftCm = 250.f;
	float DriftYaw = 35.f;

	bool operator==(const FWorldBuilderCloudLayer& Other) const = default;
};

/** The limits and the usual value of one setting of one light function. */
struct FWorldBuilderCloudRange
{
	EWorldBuilderCloudSetting Setting = EWorldBuilderCloudSetting::Size;
	float Min = 0.f;
	float Max = 1.f;
	float Usual = 0.f;
};

/** The shadows of clouds that drift over the map; a new map has those of its landscape. */
struct FWorldBuilderLightFunction
{
	using FSettings = TStaticArray<float, static_cast<uint32>(EWorldBuilderCloudSetting::Count)>;

	EWorldBuilderLightFunction Kind = EWorldBuilderLightFunction::Landscape;
	// One number per EWorldBuilderCloudSetting; those that the light function does not have are 0.
	FSettings Settings = FSettings(InPlace, 0.f);
	// Only for Masks, which always has at least one.
	TArray<FWorldBuilderCloudLayer> Layers;

	float Get(const EWorldBuilderCloudSetting Setting) const { return Settings[static_cast<int32>(Setting)]; }
	void Set(const EWorldBuilderCloudSetting Setting, const float Value) { Settings[static_cast<int32>(Setting)] = Value; }
	const FWorldBuilderCloudLayer* FindLayer(EWorldBuilderCloudMask Mask) const;

	bool operator==(const FWorldBuilderLightFunction& Other) const
	{
		return Kind == Other.Kind && Settings == Other.Settings && Layers == Other.Layers;
	}
};

namespace WorldBuilderLightFunctions
{
	/** @return The settings that a light function has, in the order of the panel. */
	TConstArrayView<FWorldBuilderCloudRange> GetRanges(EWorldBuilderLightFunction Kind);
	/** @return A light function with its usual settings. */
	FWorldBuilderLightFunction Make(EWorldBuilderLightFunction Kind);
	/** Adds a mask, or takes it away; the last one stays and no more than MaxMasks fit. */
	void ToggleMask(FWorldBuilderLightFunction& Function, EWorldBuilderCloudMask Mask);
	/** Brings every number back into its limits and takes out what the light function does not have. */
	void KeepInLimits(FWorldBuilderLightFunction& Function);
}
