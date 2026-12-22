// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Components/InstancedStaticMeshComponent.h"

#include "WorldBuilderGuideLines.generated.h"

class UWorldBuilderTerrain;
struct FWorldBuilderPoint;

/**
 * @brief Coloured lines on the ground, for the guides of the builder and the regions in a match. Add the lines after
 * ClearLines and show them with FlushLines.
 */
UCLASS()
class UWorldBuilderGuideLines : public UInstancedStaticMeshComponent
{
	GENERATED_BODY()

public:
	UWorldBuilderGuideLines();

	/** Loads the mesh and the material; call once before the first line. */
	void LoadLook();
	void ClearLines();
	void AddLine(const FVector& Start, const FVector& End, const FLinearColor& Color, float WidthCm);
	/** Straight lines from point to point that follow the ground. */
	void AddGroundPath(const UWorldBuilderTerrain& Terrain, const TArray<FVector2D>& Points, const FLinearColor& Color,
	                   float WidthCm);
	void AddGroundRing(const UWorldBuilderTerrain& Terrain, const FVector2D& Center, double RadiusCm, const FLinearColor& Color,
	                   float WidthCm);
	/** The edge of a region; nothing for a plain point. */
	void AddRegion(const UWorldBuilderTerrain& Terrain, const FWorldBuilderPoint& Region, const FLinearColor& Color,
	               float WidthCm);
	/** @param bWidensFarLines Whether lines far from the camera are drawn wider, so they stay visible. */
	void FlushLines(bool bWidensFarLines);

private:
	/** Widens the lines that would be thinner than a pixel from where the camera is. */
	void WidenFarLines();

	TArray<FTransform> M_LineTransforms;
	TArray<FLinearColor> M_LineColors;
};
