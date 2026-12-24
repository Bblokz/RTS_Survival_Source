// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderRoad.h"

#include "WorldBuilderRoadMeshes.generated.h"

class UProceduralMeshComponent;
class UWorldBuilderTerrain;

/** One road as it is shown now. */
USTRUCT()
struct FWorldBuilderRoadView
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> Mesh = nullptr;

	FWorldBuilderRoad Road;
	// Above how many other roads this one lies, and how high that is.
	int32 Level = 0;
	float LiftCm = 0.f;
	FBox2D Bounds = FBox2D(ForceInit);
};

/**
 * @brief Shows the roads of a map as ribbons on the ground, in the builder and in a match. Init it once, then call Sync
 * after every change of the roads. The ribbons have no collision and do not change the navmesh.
 */
UCLASS(NotBlueprintable, NotPlaceable, Transient)
class AWorldBuilderRoadMeshes : public AActor
{
	GENERATED_BODY()

public:
	AWorldBuilderRoadMeshes();

	void Init(const UWorldBuilderTerrain& Terrain);
	/** Makes the ribbons fit the roads; the ones that did not change stay as they are. */
	void Sync(const TArray<FWorldBuilderRoad>& Roads);
	/** Puts the roads that cross a world rectangle back on the ground after it was sculpted. */
	void SyncHeights(const FBox2D& WorldRect);
	/** @return How many roads have a ribbon. */
	int32 GetShownCount() const;

private:
	bool GetIsValidTerrain() const;
	void Build(FWorldBuilderRoadView& View);
	UMaterialInterface* LoadLook(EWorldBuilderRoadKind Kind) const;

	UPROPERTY()
	TObjectPtr<const UWorldBuilderTerrain> M_Terrain = nullptr;

	UPROPERTY()
	TMap<int32, FWorldBuilderRoadView> M_Views;
};
