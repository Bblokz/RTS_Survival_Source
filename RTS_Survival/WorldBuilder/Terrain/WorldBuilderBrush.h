// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

#include "WorldBuilderBrush.generated.h"

struct FWorldBuilderTerrainData;

UENUM(BlueprintType)
enum class EWorldBuilderSculptMode : uint8
{
	Raise,
	Lower,
	Smooth,
	// Pulls the ground to the height where the stroke started.
	Flatten,
	Noise,
	// Straight slope from where the stroke started to the cursor.
	Ramp
};

UENUM(BlueprintType)
enum class EWorldBuilderBrushShape : uint8
{
	Circle,
	Square
};

/** One application of a brush; positions and sizes are in terrain vertices, heights in cm. */
struct FWorldBuilderBrushStamp
{
	FVector2D Center = FVector2D::ZeroVector;
	float Radius = 8.f;
	// Share of the radius over which the effect fades out: 0 is a hard edge, 1 fades from the centre.
	float Falloff = 0.5f;
	// 0..1, how much of the full effect one second of brushing gives.
	float Strength = 0.5f;
	EWorldBuilderBrushShape Shape = EWorldBuilderBrushShape::Circle;
	float DeltaSeconds = 0.f;
	// Where the stroke started, used by Flatten and Ramp.
	FVector2D StrokeStart = FVector2D::ZeroVector;
	float StrokeStartHeightCm = 0.f;
	// Height at the cursor when a ramp is laid.
	float RampEndHeightCm = 0.f;
	int32 NoiseSeed = 0;
};

/** Brush operations on terrain data; each returns the vertices it may have changed (empty when none). */
namespace WorldBuilderBrush
{
	/** @return 0..1 effect of the brush at a vertex. */
	float GetFalloffAlpha(const FWorldBuilderBrushStamp& Stamp, const FVector2D& VertexPosition);

	/** @return The vertices that the brush covers, clipped to the terrain. */
	FIntRect GetStampRect(const FWorldBuilderTerrainData& Terrain, const FWorldBuilderBrushStamp& Stamp);

	/** @return Rectangle around both; an empty one is left out (FIntRect::Union would stretch to the origin). */
	FIntRect UnionRects(const FIntRect& First, const FIntRect& Second);

	FIntRect Sculpt(FWorldBuilderTerrainData& Terrain, EWorldBuilderSculptMode Mode, const FWorldBuilderBrushStamp& Stamp);

	/**
	 * @brief Blends a landscape layer in under the brush.
	 * @param Terrain Terrain that is painted.
	 * @param Layer Index of the layer in the terrain data.
	 * @param Stamp Brush position and settings.
	 * @return The vertices that may have changed.
	 */
	FIntRect Paint(FWorldBuilderTerrainData& Terrain, int32 Layer, const FWorldBuilderBrushStamp& Stamp);

	/** Lays a slope between the stroke's start and the brush centre, as wide as the brush. */
	FIntRect LayRamp(FWorldBuilderTerrainData& Terrain, const FWorldBuilderBrushStamp& Stamp);
}
