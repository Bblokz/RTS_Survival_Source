// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

class AActor;
class UBoxComponent;
class UPrimitiveComponent;
class USceneComponent;

/**
 * @brief Lets an actor reserve exactly a set of building grid tiles: the planned and the built field defense take up
 * the squares the player saw in green, whatever their meshes' collision reaches. Call Reserve on the actor; the grid
 * overlay then counts only its tile blockers through CountsForPlacement.
 */
struct FPlacementTileReservation
{
	/**
	 * @brief Puts one hidden box per run of neighbouring tiles in a grid row on the actor and marks the actor, so only
	 * these boxes occupy building grid tiles; the actor's other components stop counting for placement.
	 * @param Owner The actor that takes up the tiles; earlier blockers in OutBlockers are destroyed first.
	 * @param AttachParent Component the boxes attach to; they keep their world rotation, as the grid is world aligned.
	 * @param TileCenters World XY centres of the tiles, on the world aligned building grid.
	 * @param TileStep Centre-to-centre distance of the grid tiles.
	 * @param CenterHeight The world height around which the tiles are reserved.
	 * @param OutBlockers The boxes made; the owner keeps them in a UPROPERTY array.
	 * @return False when nothing could be reserved (no tiles, invalid step or the boxes failed to spawn).
	 */
	static bool Reserve(
		AActor& Owner,
		USceneComponent* AttachParent,
		const TArray<FVector2D>& TileCenters,
		float TileStep,
		float CenterHeight,
		TArray<TObjectPtr<UBoxComponent>>& OutBlockers);

	/** Removes the blockers and the mark, so the actor's own collision reserves placement again. */
	static void Release(AActor& Owner, TArray<TObjectPtr<UBoxComponent>>& InOutBlockers);

	/** @return A hidden box on Owner that occupies building grid tiles; not yet placed or sized. */
	static UBoxComponent* CreateBlocker(AActor& Owner, USceneComponent* AttachParent, const FName BlockerName);

	/**
	 * @return False for a component of an actor that reserves by tiles when it is not one of the tile blockers: the
	 * grid overlay skips it, so for instance a gun barrel over the pit rim does not take up the neighbouring tile.
	 */
	static bool CountsForPlacement(const UPrimitiveComponent* Component);

	/** @return One world XY box per run of tiles that sit side by side in a grid row. */
	static TArray<FBox2D> MergeTilesIntoRowRuns(const TArray<FVector2D>& TileCenters, const float TileStep);

private:
	static const FName ReservesByTilesActorTag;
	static const FName TileBlockerComponentTag;
};
