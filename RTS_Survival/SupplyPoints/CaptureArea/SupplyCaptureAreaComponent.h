// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/DecalComponent.h"
#include "SupplyCaptureAreaComponent.generated.h"

class UMaterialInstanceDynamic;

/**
 * @brief The white toothed line on the ground around a supply point that shows where units must stand to capture it.
 * ASupplyPoint creates it at BeginPlay and calls ShowCaptureArea whenever the radius or the holder changes.
 * The material (M_CaptureArea) draws where the capture sphere meets the ground; see Docs/UI/SupplyPointCaptureArea.md.
 */
UCLASS(NotBlueprintable)
class USupplyCaptureAreaComponent : public UDecalComponent
{
	GENERATED_BODY()

public:
	USupplyCaptureAreaComponent();

	/**
	 * @brief Fits the line to the capture sphere and shows it; a radius no unit can stand in hides it.
	 * @param CaptureRadius Radius of the capture sphere around this component, in cm.
	 * @param bIsHeldByPlayer Draws the line fainter: there is nothing left to capture.
	 */
	void ShowCaptureArea(float CaptureRadius, bool bIsHeldByPlayer);

	bool GetIsAreaShown() const { return GetVisibleFlag() and IsValid(M_AreaMaterial); }

	// Radius and strength the material draws with right now; zero while nothing is shown.
	float GetShownRadius() const;
	float GetShownStrength() const;

private:
	bool EnsureAreaMaterial();

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> M_AreaMaterial;

	// The material could not be loaded: reported once, the point works without its line.
	bool bM_MaterialLoadFailed = false;
};
