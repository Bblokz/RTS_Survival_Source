// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

class AActor;
class UDecalComponent;
class UMaterialInstanceDynamic;
class UTexture2D;
class UWorldBuilderTerrain;
struct FWorldBuilderPathingMap;

/**
 * @brief Colours the ground of the builder: the lines of the grid, and where vehicles cannot drive. One decal over the whole
 * map reads both from a small texture, so it follows every hill and costs the same on every map. Pictures taken straight
 * from above, for the overview and the saved map, leave it out by themselves (wb_overlay_material.py).
 */
class FWorldBuilderGroundOverlay
{
public:
	/** @param Owner Actor that gets the decal, and with it everything this needs. */
	void Begin(AActor& Owner, const UWorldBuilderTerrain& Terrain);

	/** @param SizeCm Distance between two lines; zero hides them. */
	void SetGridSize(double SizeCm);
	void ShowPathing(const FWorldBuilderPathingMap& Pathing);
	void HidePathing();
	/** Call after sculpting: the overlay only colours what is at the height of the ground. */
	void SyncHeights(const FIntRect& ChangedVertices);
	/** Hides all of it for a while, for example while the shots of the intro are shown. */
	void SetIsSuspended(bool bIsSuspended);

	bool GetIsShown() const;
	double GetGridSize() const { return M_GridSizeCm; }
	bool GetShowsPathing() const { return bM_ShowsPathing; }
	/** @return What the overlay draws at a vertex: height in R and G, blocked in B, cut off in A. */
	FColor GetPixel(int32 X, int32 Y) const;

private:
	bool GetHasContent() const { return bM_ShowsPathing || M_GridSizeCm > 0.0; }
	void Refresh();
	/** Makes the texture the first time that something is shown. */
	void MakeTexture();
	void SendLook() const;
	void WriteHeights(const FIntRect& Vertices);
	void Upload(const FIntRect& Vertices) const;

	// The owner keeps the decal alive, the decal its material and the material the texture.
	TWeakObjectPtr<AActor> M_Owner;
	TWeakObjectPtr<const UWorldBuilderTerrain> M_Terrain;
	TWeakObjectPtr<UDecalComponent> M_Decal;
	TWeakObjectPtr<UMaterialInstanceDynamic> M_Material;
	TWeakObjectPtr<UTexture2D> M_Texture;
	TArray<FColor> M_Pixels;
	// Ground that was sculpted while nothing was shown.
	FIntRect M_OldHeights;
	double M_GridSizeCm = 0.0;
	bool bM_ShowsPathing = false;
	bool bM_IsSuspended = false;
};
