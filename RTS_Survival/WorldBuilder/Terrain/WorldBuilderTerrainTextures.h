// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

class UTexture2D;
struct FWorldBuilderTerrainData;

/** The mip chain of one landscape component texture, laid out the way the landscape vertex factory reads it. */
using FWorldBuilderMipChain = TArray<TArray<FColor>>;

/**
 * Builds the height and weight textures of landscape components from terrain data at runtime. The engine only does this
 * in the editor; the packing here matches LandscapeEdit.cpp (height in R and G, normal in B and A, vertex-aligned mips).
 */
namespace WorldBuilderTerrainTextures
{
	/** Which terrain layer sits in each colour channel (R, G, B, A) of a weightmap; INDEX_NONE for an unused channel. */
	using FChannelLayers = TStaticArray<int32, 4>;

	uint16 PackHeight(float HeightCm, float LandscapeScaleZ);
	float UnpackHeight(uint16 PackedHeight, float LandscapeScaleZ);

	/**
	 * @brief Packs the heights and normals of one component, with all mips that the landscape LODs read.
	 * @param Terrain Terrain that is read; normals look across the component's border so that no seam shows.
	 * @param FirstVertex Terrain vertex at the component's corner.
	 * @param VertexCount Vertices per side, a power of two.
	 * @param LandscapeScale World scale of the landscape actor.
	 * @return One array per mip, from VertexCount down to 2 per side.
	 */
	FWorldBuilderMipChain BuildHeightMips(const FWorldBuilderTerrainData& Terrain, const FIntPoint& FirstVertex,
	                                      int32 VertexCount, const FVector& LandscapeScale);

	/** Same as BuildHeightMips, for the paint weights of up to four layers. */
	FWorldBuilderMipChain BuildWeightMips(const FWorldBuilderTerrainData& Terrain, const FIntPoint& FirstVertex,
	                                      int32 VertexCount, const FChannelLayers& ChannelLayers);

	/**
	 * @brief Largest height error in landscape units between every pair of mips; the renderer uses it to decide when a
	 * LOD change must refresh the shadow maps. Order: mip 0 to 1, 0 to 2, ..., 1 to 2, ...
	 */
	TArray<double> ComputeMipDeltas(const FWorldBuilderMipChain& HeightMips);

	/** @return A new texture that never streams, filled with the mips. */
	UTexture2D* CreateTexture(UObject* Outer, const FWorldBuilderMipChain& Mips);
	/** Sends new pixels to an existing texture of the same size without recreating it. */
	void UploadTexture(UTexture2D& Texture, const FWorldBuilderMipChain& Mips);
}
