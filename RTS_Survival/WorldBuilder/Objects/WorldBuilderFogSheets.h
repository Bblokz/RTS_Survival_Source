// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderFog.h"

#include "WorldBuilderFogSheets.generated.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;
class UProceduralMeshComponent;
class UWorldBuilderTerrain;

/** One square of fog as it is shown now. */
USTRUCT()
struct FWorldBuilderFogView
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> Mesh = nullptr;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> Look = nullptr;

	FWorldBuilderFog Square;
	float LightScale = 1.f;
	// How many of the two sheets are drawn.
	int32 Layers = 0;
	FBox2D Bounds = FBox2D(ForceInit);
};

/**
 * @brief Shows the local fog of a map, in the builder and in a match: like the haze of the Berlin map, each square is two
 * sheets of drifting smoke over the ground. Init it once, then call Sync after every change. The sheets have no collision,
 * do not change the navmesh and are not replicated: both PCs of a two-player match make their own.
 */
UCLASS(NotBlueprintable, NotPlaceable, Transient)
class AWorldBuilderFogSheets : public AActor
{
	GENERATED_BODY()

public:
	AWorldBuilderFogSheets();

	void Init(const UWorldBuilderTerrain& Terrain);
	/** Makes the sheets fit the squares and the light; what did not change stays as it is. */
	void Sync(const TArray<FWorldBuilderFog>& Squares, const FWorldBuilderLighting& Lighting);
	/** Lays the fog over a world rectangle on the ground again after it was sculpted. */
	void SyncHeights(const FBox2D& WorldRect);
	/** @return How many squares have sheets with a look. */
	int32 GetShownCount() const;

private:
	bool GetIsValidTerrain() const;
	bool GetIsValidFogMaterial() const;
	void RemoveMissing(const TArray<FWorldBuilderFog>& Squares);
	void CreateMesh(FWorldBuilderFogView& View);
	void BuildSheets(FWorldBuilderFogView& View) const;
	static void ApplyLook(const FWorldBuilderFogView& View);

	UPROPERTY()
	TObjectPtr<const UWorldBuilderTerrain> M_Terrain = nullptr;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> M_FogMaterial = nullptr;

	UPROPERTY()
	TMap<int32, FWorldBuilderFogView> M_Views;
};
