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

	int32 GetVertexIndex(const int32 X, const int32 Y) const { return Y * M_VertexCount.X + X; }
	int32 GetClampedVertexIndex(int32 X, int32 Y) const;

	/** @return Height in cm above the landscape's zero level; coordinates outside the terrain read its edge. */
	float GetHeight(int32 X, int32 Y) const { return M_Heights[GetClampedVertexIndex(X, Y)]; }
	void SetHeight(int32 X, int32 Y, float HeightCm);
	/** @return Height at a fractional vertex position, on the two triangles that the landscape makes of a quad. */
	float GetInterpolatedHeight(const FVector2D& VertexPosition) const;
	/** @return Ground slope in degrees at a vertex, for quads of the given size. */
	float GetSlopeDegrees(int32 X, int32 Y, float QuadSizeCm) const;

	uint8 GetWeight(const int32 Layer, const int32 X, const int32 Y) const
	{
		return M_Weights[Layer][GetClampedVertexIndex(X, Y)];
	}

	/**
	 * @brief Paints one vertex and takes the added weight from the other layers, so all weights keep summing to 255.
	 * @param Layer Layer that is painted.
	 * @param VertexIndex Row-major vertex index.
	 * @param NewWeight Weight of the painted layer afterwards.
	 */
	void SetLayerWeight(int32 Layer, int32 VertexIndex, uint8 NewWeight);
	int32 GetDominantLayer(int32 VertexIndex) const;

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
};
