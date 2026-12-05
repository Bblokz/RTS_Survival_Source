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

/** Which placement rule the zone shows; barriers get a larger radius and their own colour. */
enum class EBuildRadiusZoneStyle : uint8
{
	// Buildings, field defenses and field constructions: the radii as they are.
	Regular,
	// Trenches and barbed wire: every radius times BarrierBuildRadiusMlt, drawn in the barrier colour.
	Barrier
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
	 * @param ZoneStyle Picks the border and tint colours; the circles are already scaled for it.
	 */
	void ShowZone(const TArray<FBuildRadiusZoneCircle>& Circles, const EBuildRadiusZoneStyle ZoneStyle);

	void HideZone();

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY()
	TObjectPtr<UDecalComponent> M_DecalComponent;

	// Created from the zone material on first show; holds the Circle<N> and CircleCount parameters.
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> M_ZoneMaterial;

	// The material's own LineColor and TintColor, read on init; the MID keeps whatever was set last, so switching
	// back from the barrier style has to set these again.
	FLinearColor M_RegularLineColor = FLinearColor::White;
	FLinearColor M_RegularTintColor = FLinearColor::White;

	bool GetIsValidDecalComponent() const;
	bool GetIsValidZoneMaterial() const;

	void BeginPlay_InitZoneMaterial();
	void FitDecalBoxAroundCircles(const TArray<FBuildRadiusZoneCircle>& Circles) const;
	void PushCirclesToMaterial(const TArray<FBuildRadiusZoneCircle>& Circles) const;
	void PushZoneStyleColorsToMaterial(const EBuildRadiusZoneStyle ZoneStyle) const;
};
