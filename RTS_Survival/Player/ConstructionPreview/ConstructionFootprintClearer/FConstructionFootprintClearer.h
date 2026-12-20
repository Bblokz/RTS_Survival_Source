// Copyright (C) 2020-2025 Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

class AActor;
class UInstancedStaticMeshComponent;
class UWorld;

/**
 * @brief Clears the map dressing out of a building footprint when a building is placed there without the player's
 * placement checks (the skirmish AI deploys its trucks wherever its site planner says).
 * Removes: trees and other environment actors, plain static-mesh doodads, foliage and environment mesh instances
 * standing in the footprint, and capturable objects (capture actors, supply points) that overlap it.
 * Left alone: the landscape, units and buildings, resource fields, and anything larger than the footprint itself
 * (roads, ground slabs, bridges, ruins the building stands in front of).
 */
struct FConstructionFootprintClearer
{
	/**
	 * @param World The world to clear.
	 * @param FootprintTransform Location and rotation of the footprint; its scale is ignored.
	 * @param LocalHalfExtent Half size of the footprint box in its own frame (X, Y; Z is ignored).
	 * @param LocalCenter Center of the footprint box in its own frame.
	 * @param ActorsToKeep Actors never touched (the building truck, its preview).
	 * @return Number of actors and instances removed.
	 */
	static int32 ClearFootprint(
		UWorld* World,
		const FTransform& FootprintTransform,
		const FVector2D& LocalHalfExtent,
		const FVector2D& LocalCenter,
		const TArray<const AActor*>& ActorsToKeep);

private:
	struct FFootprint
	{
		FTransform Frame;
		FVector2D Center;
		FVector2D HalfExtent;

		[[nodiscard]] FVector2D ToLocal(const FVector& WorldPoint) const;
		[[nodiscard]] bool ContainsPoint(const FVector& WorldPoint, float Margin) const;
		[[nodiscard]] bool OverlapsBox(const FBox& WorldBox) const;
		[[nodiscard]] FBox GetWorldBounds() const;
	};

	enum class EClearRule : uint8
	{
		Keep,
		// Removed when its bounds overlap the footprint at all.
		Overlap,
		// Removed when it stands in the footprint and is no larger than it.
		StandsInside
	};

	[[nodiscard]] static EClearRule GetClearRule(const AActor& Actor);
	[[nodiscard]] static bool GetIsInstanceOwnerToClear(const AActor& Actor);
	static int32 HideInstancesInFootprint(UInstancedStaticMeshComponent& Instances, const FFootprint& Footprint);
};
