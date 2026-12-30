// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "WorldBuilderTerrainData.h"

#include "WorldBuilderTerrain.generated.h"

class ALandscape;
class ALandscapeProxy;
class ULandscapeComponent;
class ULandscapeHeightfieldCollisionComponent;
class ULandscapeLayerInfoObject;
class URuntimeVirtualTextureComponent;
class UTexture2D;

/** One weightmap texture of a landscape component and the terrain layers in its colour channels. */
USTRUCT()
struct FWorldBuilderWeightTexture
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<UTexture2D> Texture = nullptr;

	TStaticArray<int32, 4> ChannelLayers{InPlace, INDEX_NONE};
};

/** A landscape component whose textures were replaced by ones that can change at runtime. */
USTRUCT()
struct FWorldBuilderTerrainPatch
{
	GENERATED_BODY()

	UPROPERTY()
	TWeakObjectPtr<ULandscapeComponent> Component;

	UPROPERTY()
	TObjectPtr<UTexture2D> HeightTexture = nullptr;

	UPROPERTY()
	TArray<FWorldBuilderWeightTexture> WeightTextures;

	// Terrain vertex at the component's corner.
	FIntPoint FirstVertex = FIntPoint::ZeroValue;
};

/**
 * @brief Makes the landscape of a template map editable in a running, packaged game: call Bind once, change the terrain
 * data with brushes, then ApplyHeights / ApplyWeights for the picture and ApplyCollision when a stroke ends.
 */
UCLASS()
class UWorldBuilderTerrain : public UObject
{
	GENERATED_BODY()

public:
	/** @return The landscape of the level, or null when it has none. */
	static ALandscape* FindLandscape(const UWorld& World);

	/**
	 * @brief Takes over the landscape and resets it to flat ground. The landscape needs one section per component and
	 * the same painted layers in every component; the template maps are built that way.
	 * @param Landscape Landscape of the template map.
	 * @param ComponentsPerSide Size of the map; components outside this central square are removed. 0 keeps all.
	 * @param OutError Why the landscape cannot be edited.
	 * @return Whether the terrain is ready for use.
	 */
	bool Bind(ALandscape* Landscape, int32 ComponentsPerSide, FString& OutError);

	/** Instead of Bind, for a level that is complete: only GetGroundZ works then, and it asks the ground of the level. */
	void ReadLevelGround() { bM_ReadsLevel = true; }

	bool GetIsBound() const { return M_Patches.Num() > 0; }
	FWorldBuilderTerrainData& GetMutableData() { return M_Data; }
	const FWorldBuilderTerrainData& GetData() const { return M_Data; }

	/**
	 * @brief Copies saved terrain into the data; call an Apply function afterwards. Layers that this landscape does not
	 * have become its first layer, so a map can move to another landscape. Terrain of another size is ignored.
	 */
	void LoadData(const FWorldBuilderTerrainData& Source);

	/** Shows and collides the complete terrain, used after a map was loaded into the data. */
	void ApplyAll();
	/** Shows changed heights right away; collision still has the old ground until ApplyCollision. */
	void ApplyHeights(const FIntRect& ChangedVertices);
	void ApplyWeights(const FIntRect& ChangedVertices);
	/** Rebuilds the ground that units, traces and the navmesh use, plus the physical materials of the paint. */
	void ApplyCollision(const FIntRect& ChangedVertices);

	FVector2D WorldToVertex(const FVector& WorldLocation) const;
	/** @return World location on the ground at a fractional vertex position. */
	FVector VertexToWorld(const FVector2D& VertexPosition) const;
	float GetGroundZ(const FVector& WorldLocation) const;
	float GetQuadSizeCm() const { return static_cast<float>(M_LandscapeScale.X); }
	/** @return World rectangle of the terrain, with the lowest and highest ground. */
	FBox GetWorldBounds() const;

	/**
	 * @brief Finds the ground under the cursor from the terrain data, so it is right while collision is still old.
	 * @param RayStart World start of the ray.
	 * @param RayDirection Normalised direction.
	 * @param OutLocation First point where the ray meets the ground.
	 * @return Whether the ray hits the terrain.
	 */
	bool Raycast(const FVector& RayStart, const FVector& RayDirection, FVector& OutLocation) const;

	const TArray<TObjectPtr<ULandscapeLayerInfoObject>>& GetLayerInfos() const { return M_LayerInfos; }

private:
	float TraceLevelGround(const FVector& WorldLocation) const;
	void RemoveOuterComponents(ALandscape& Landscape, int32 ComponentsPerSide) const;
	bool GetCanEditComponent(const ULandscapeComponent& Component, FString& OutError) const;
	void CollectLayers(const ULandscapeComponent& Component);
	void CollectRuntimeVirtualTextures(const UWorld& World);
	bool CreatePatch(ULandscapeComponent& Component, FString& OutError);
	void AssignPatchTextures(FWorldBuilderTerrainPatch& Patch, ULandscapeComponent& Component) const;

	void ApplyPatchHeights(const FWorldBuilderTerrainPatch& Patch) const;
	void ApplyPatchWeights(const FWorldBuilderTerrainPatch& Patch) const;
	void ApplyPatchCollision(const FWorldBuilderTerrainPatch& Patch) const;
	void WriteCollision(ULandscapeHeightfieldCollisionComponent& Collision, TArray<uint16>& Heights,
	                    TArray<uint8>& DominantLayers, int32 FullSampleCount) const;
	/** Appends the samples of one collision mesh (full or simple) of a component. */
	void AppendCollisionSamples(const FIntPoint& FirstVertex, int32 CollisionQuads, TArray<uint16>& OutHeights,
	                            TArray<uint8>& OutDominantLayers) const;
	FBox GetPatchLocalBox(const FWorldBuilderTerrainPatch& Patch) const;
	bool GetTouchesPatch(const FWorldBuilderTerrainPatch& Patch, const FIntRect& ChangedVertices) const;
	void InvalidateRuntimeVirtualTextures(const FIntRect& ChangedVertices) const;

	FWorldBuilderTerrainData M_Data;

	UPROPERTY()
	TArray<FWorldBuilderTerrainPatch> M_Patches;

	// In the order of the terrain data's layers.
	UPROPERTY()
	TArray<TObjectPtr<ULandscapeLayerInfoObject>> M_LayerInfos;

	// They cache the look of the ground, so they must redraw where it changes.
	UPROPERTY()
	TArray<TWeakObjectPtr<URuntimeVirtualTextureComponent>> M_RuntimeVirtualTextures;

	FVector M_LandscapeScale = FVector::OneVector;
	// World location of terrain vertex 0, 0 at height zero.
	FVector M_Origin = FVector::ZeroVector;
	FIntPoint M_FirstSectionBase = FIntPoint::ZeroValue;
	int32 M_ComponentQuads = 0;
	bool bM_ReadsLevel = false;
};
