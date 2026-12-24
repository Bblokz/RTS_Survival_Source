// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "WorldBuilderCloudShadows.h"

class UDirectionalLightComponent;
class UExponentialHeightFogComponent;
struct FWorldBuilderLighting;
struct FWorldBuilderLightFunction;

/** Sun, clouds and fog as the template level has them. */
struct FWorldBuilderDefaultLight
{
	TWeakObjectPtr<UDirectionalLightComponent> Sun;
	TWeakObjectPtr<UExponentialHeightFogComponent> Fog;
	FRotator SunRotation = FRotator::ZeroRotator;
	float SunIntensity = 0.f;
	float FogDensity = 0.f;
	FWorldBuilderDefaultClouds Clouds;
};

/** Custom light of a map, used by the builder and by the match. */
namespace WorldBuilderLight
{
	FWorldBuilderDefaultLight ReadDefaults(const UWorld& World);
	void Apply(const FWorldBuilderDefaultLight& Defaults, const FWorldBuilderLighting& Lighting);
	void ApplyFunction(const FWorldBuilderDefaultLight& Defaults, const FWorldBuilderLightFunction& Function);
	/** @return The light as numbers; of a map without its own light those of the landscape. */
	FWorldBuilderLighting GetShown(const FWorldBuilderDefaultLight& Defaults, const FWorldBuilderLighting& Lighting);
}
