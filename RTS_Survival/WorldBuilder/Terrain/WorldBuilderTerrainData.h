// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

/**
 * @brief CPU copy of an editable terrain: brushes change it, UWorldBuilderTerrain shows it on a landscape and the map
 * document saves it. Vertices are row-major (Y * VertexCount.X + X); rectangles are FIntRect with an exclusive Max.
 */
struct FWorldBuilderTerrainData
{
	/**
	 * @brief Resets to flat ground that is fully painted with the first layer.
	 * @param InQuadCount Terrain size in quads.
	 * @param InLayerNames Landscape layers that can be painted; the first one is the base layer.
	 */
	void Initialise(const FIntPoint& InQuadCount, const TArray<FName>& InLayerNames);

	bool GetIsValid() const;
	FIntPoint GetVertexCount() const { return M_VertexCount; }
	FIntPoint GetQuadCount() const { return M_VertexCount - FIntPoint(1, 1); }
	FIntRect GetVertexRect() const { return FIntRect(FIntPoint::ZeroValue, M_VertexCount); }
	const TArray<FName>& GetLayerNames() const { return M_LayerNames; }
	int32 GetLayerCount() const { return M_LayerNames.Num(); }
	/** @return Whether ground is painted with a layer that is not among these, such as one from a newer game version. */
	bool GetHasPaintOutside(const TArray<FName>& KnownLayers) const;

	int32 GetVertexIndex(const int32 X, const int32 Y) const { return Y * M_VertexCount.X + X; }
	int32 GetClampedVertexIndex(int32 X, int32 Y) const;

	/** @return Height in cm above the landscape's zero level; coordinates outside the terrain read its edge. */
	float GetHeight(int32 X, int32 Y) const { return M_Heights[GetClampedVertexIndex(X, Y)]; }
	void SetHeight(int32 X, int32 Y, float HeightCm);
	/** @return Height at a fractional vertex position, on the two triangles that the landscape makes of a quad. */
	float GetInterpolatedHeight(const FVector2D& VertexPosition) const;
	/** @return Ground slope in degrees at a vertex, for quads of the given size. */
	float GetSlopeDegrees(int32 X, int32 Y, float QuadSizeCm) const;
	/** @return The slope of the steepest side of a vertex; the slope above is the mean, which halves the wall of a cliff. */
	float GetSteepestDegrees(int32 X, int32 Y, float QuadSizeCm) const;

	uint8 GetWeight(const int32 Layer, const int32 X, const int32 Y) const
	{
		return M_Weights[Layer][GetClampedVertexIndex(X, Y)];
	}

	/**
	 * @brief Paints one vertex and takes the added weight from the other layers, so all weights keep summing to 255. The others keep
	 * their shares of what is left, also after many small steps.
	 * @param Layer Layer that is painted.
	 * @param VertexIndex Row-major vertex index.
	 * @param NewWeight Weight of the painted layer afterwards.
	 */
	void SetLayerWeight(int32 Layer, int32 VertexIndex, uint8 NewWeight);
	/**
	 * @brief Paint comes in whole steps, but a short frame gives less than one. The rest waits here for the next frame, so a second of
	 * painting gives as much on a fast PC as on a slow one.
	 * @param Layer Layer that is painted; another layer starts without a rest.
	 * @param VertexIndex Row-major vertex index.
	 * @param Amount How much weight this frame gives.
	 * @return The whole steps.
	 */
	int32 TakePaintSteps(int32 Layer, int32 VertexIndex, float Amount);
	int32 GetDominantLayer(int32 VertexIndex) const;
	/** @return The change of the height for each quad, along both axes. */
	FVector2f GetRise(int32 X, int32 Y) const;

	TArray<float>& GetMutableHeights() { return M_Heights; }
	const TArray<float>& GetHeights() const { return M_Heights; }
	TArray<uint8>& GetMutableWeights(const int32 Layer) { return M_Weights[Layer]; }
	const TArray<uint8>& GetWeights(const int32 Layer) const { return M_Weights[Layer]; }

	// The template maps fit their navmesh, virtual textures and camera to this range (wb_template_maps.py).
	static constexpr float MinHeightCm = -3000.f;
	static constexpr float MaxHeightCm = 6000.f;
	static constexpr uint8 FullWeight = 255;

private:
	FIntPoint M_VertexCount = FIntPoint::ZeroValue;
	TArray<FName> M_LayerNames;
	// Kept as floats: slow strokes change less than one 16 bit height step per frame.
	TArray<float> M_Heights;
	TArray<TArray<uint8>> M_Weights;
	// Parts of a step of paint, for one layer at a time. Empty until somebody paints; not saved.
	TArray<uint16> M_PaintRests;
	int32 M_RestLayer = INDEX_NONE;
};
