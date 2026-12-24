// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/DecalComponent.h"
#include "SupplyCaptureAreaComponent.generated.h"

class UMaterialInstanceDynamic;

/**
 * @brief The toothed line on the ground around a supply point that shows where units must stand to capture it: white,
 * or the holder's team colour once a player with one has taken the point.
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
	 * @param HolderColor Team colour of the holder; alpha 0 (nobody holds it, or no colour picked) keeps the line white.
	 */
	void ShowCaptureArea(float CaptureRadius, bool bIsHeldByPlayer, const FLinearColor& HolderColor);

	bool GetIsAreaShown() const { return GetVisibleFlag() and IsValid(M_AreaMaterial); }

	// Radius and strength the material draws with right now; zero while nothing is shown.
	float GetShownRadius() const;
	float GetShownStrength() const;
	// Colour of the line right now; transparent while nothing is shown.
	FLinearColor GetShownLineColor() const;
	/** @return The material's own (white) line colour, used while the holder has no team colour. */
	FLinearColor GetDefaultLineColor() const { return M_DefaultLineColor; }

private:
	bool EnsureAreaMaterial();

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> M_AreaMaterial;

	// Read from the material once it is loaded.
	FLinearColor M_DefaultLineColor = FLinearColor::White;

	// The material could not be loaded: reported once, the point works without its line.
	bool bM_MaterialLoadFailed = false;
};
