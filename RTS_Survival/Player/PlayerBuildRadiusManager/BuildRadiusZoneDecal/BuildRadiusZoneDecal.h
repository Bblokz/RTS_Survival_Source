// Copyright (C) 2020-2025 Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BuildRadiusZoneDecal.generated.h"

class UDecalComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;

/** One build radius as the zone shader sees it: a circle on the ground plane. */
struct FBuildRadiusZoneCircle
{
	FVector2D Center = FVector2D::ZeroVector;
	float Radius = 0.f;
	float GroundHeight = 0.f;
};

namespace BuildRadiusZoneDecalConstants
{
	// The zone material has this many Circle<N> vector parameters; more circles than this are dropped.
	constexpr int32 MaxCircles = 32;
}

/**
 * @brief Spawned and driven by UPlayerBuildRadiusManager: one deferred decal that draws the union of all build radii
 * as a single border, so overlapping radii never show inner arcs. Call ShowZone with the circles; HideZone hides it.
 * The material (M_BuildRadiusZone) loops over the circles per pixel; see Docs/UI/BuildRadiusZone.md.
 */
UCLASS(NotBlueprintable)
class RTS_SURVIVAL_API ABuildRadiusZoneDecal : public AActor
{
	GENERATED_BODY()

public:
	ABuildRadiusZoneDecal();

	/**
	 * @brief Fits the decal box around the circles and pushes them to the material.
	 * @param Circles The build radii to merge; at most BuildRadiusZoneDecalConstants::MaxCircles are drawn.
	 */
	void ShowZone(const TArray<FBuildRadiusZoneCircle>& Circles);

	void HideZone();

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY()
	TObjectPtr<UDecalComponent> M_DecalComponent;

	// Created from the zone material on first show; holds the Circle<N> and CircleCount parameters.
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> M_ZoneMaterial;

	bool GetIsValidDecalComponent() const;
	bool GetIsValidZoneMaterial() const;

	void BeginPlay_InitZoneMaterial();
	void FitDecalBoxAroundCircles(const TArray<FBuildRadiusZoneCircle>& Circles) const;
	void PushCirclesToMaterial(const TArray<FBuildRadiusZoneCircle>& Circles) const;
};
