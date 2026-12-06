// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/MasterObjects/ActorObjectsMaster.h"
#include "StaticPreviewMesh.generated.h"

class UBoxComponent;

/** The building grid tiles a planned field defense reserves; handed on to its expansion once construction starts. */
struct FStaticPreviewReservedTiles
{
	TArray<FVector2D> TileCenters;
	float TileStep = 0.f;
	float CenterHeight = 0.f;
};

/**
 * @brief A class to place a static mesh on which the preview is placed.
 * This is used when the construction preview location is determined.
 */
UCLASS()
class RTS_SURVIVAL_API AStaticPreviewMesh : public AActorObjectsMaster
{
	GENERATED_BODY()

public:
	// Sets default values for this actor's properties
	AStaticPreviewMesh(const FObjectInitializer& ObjectInitializer);

	/**
	 * @brief Sets the static mesh of the preview.
	 * @param NewPreviewMesh The mesh that will be displayed.
	 * @param PreviewMaterial The material that will be displayed on all of the material slots.
	 */
	void SetPreviewMesh(UStaticMesh* NewPreviewMesh, UMaterialInstance* PreviewMaterial);

	/**
	 * @brief Reserves a world aligned area for building placement, so a planned footprint stays blocked while its
	 * construction waits; the area keeps its world rotation whatever the yaw of the preview.
	 * @param FootprintArea The world XY area to reserve.
	 * @param CenterHeight The world height around which the area is reserved.
	 */
	void BlockPlacementFootprint(const FBox2D& FootprintArea, const float CenterHeight);

	/**
	 * @brief Reserves exactly these building grid tiles for placement, so a planned field defense blocks the squares
	 * the player saw in green and no others. The preview mesh itself stops counting for placement: its collision could
	 * reach into tiles outside the footprint.
	 * @param TileCenters World XY centres of the footprint tiles, on the world aligned building grid.
	 * @param TileStep Centre-to-centre distance of the grid tiles.
	 * @param CenterHeight The world height around which the tiles are reserved.
	 */
	void BlockPlacementTiles(const TArray<FVector2D>& TileCenters, const float TileStep, const float CenterHeight);

	/** @return The component that shows the preview mesh. */
	UStaticMeshComponent* GetPreviewMeshComponent() const { return M_PreviewMesh; }

	/** @return The tiles BlockPlacementTiles reserved; empty for a preview that reserves a box or nothing. */
	const FStaticPreviewReservedTiles& GetReservedTiles() const { return M_ReservedTiles; }

	/** @return The boxes that reserve the planned footprint (BlockPlacementTiles or BlockPlacementFootprint). */
	TArray<UBoxComponent*> GetFootprintBlockers() const;

protected:
	virtual void BeginPlay() override;

private:
	/** The static mesh on which the preview is placed. */
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> M_PreviewMesh;

	// Only made for previews that reserve a footprint; the grid overlay of other previews treats it as occupied.
	UPROPERTY()
	TObjectPtr<UBoxComponent> M_FootprintBlocker;

	// One box per run of neighbouring footprint tiles in a grid row, made by BlockPlacementTiles.
	UPROPERTY()
	TArray<TObjectPtr<UBoxComponent>> M_FootprintTileBlockers;

	// Kept so the expansion that replaces this preview reserves the same tiles.
	FStaticPreviewReservedTiles M_ReservedTiles;

	UBoxComponent* CreateFootprintBlocker(const FName BlockerName);

	// Name for the preview mesh component.
	static FName PreviewMeshComponentName;
	

};
