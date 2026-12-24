// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Materials/MaterialInterface.h"
#include "UObject/StrongObjectPtr.h"

class UDirectionalLightComponent;
class UTexture2D;
enum class EWorldBuilderCloudMask : uint8;
struct FWorldBuilderLightFunction;

/** The light function on the sun of a template level. */
struct FWorldBuilderDefaultClouds
{
	// While another one is on the sun nothing else keeps it.
	TStrongObjectPtr<UMaterialInterface> Material;
	float FadeDistanceCm = 0.f;
	float DisabledBrightness = 0.f;
};

/**
 * Lays the shadows of drifting clouds over the map, in the builder and on both PCs of a match. A light takes one light
 * function, so the player chooses one of those of the game; the one with masks puts several clouds over each other.
 */
namespace WorldBuilderCloudShadows
{
	FWorldBuilderDefaultClouds ReadDefaults(const UDirectionalLightComponent& Sun);
	void Apply(UDirectionalLightComponent& Sun, const FWorldBuilderDefaultClouds& Defaults, const FWorldBuilderLightFunction& Function);
	/** @return The picture of a mask, or null when it is missing. */
	UTexture2D* LoadMask(EWorldBuilderCloudMask Mask);
}
