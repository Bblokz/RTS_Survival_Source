#pragma once

#include "CoreMinimal.h"

class AActor;
class UWorld;
struct FHitResult;

/**
 * @brief The ground and clearance tests the Soviet skirmish AI runs on a building site; shared by the construction
 * planner and the defense line planner, which checks a line's pit slot before it digs the line.
 */
namespace SkirmishSiteChecks
{
	bool TraceGround(const UWorld& World, const FVector& Location, FHitResult& Hit);

	/** @return Whether the footprint stands on ground flat and level enough (5 degrees) to seat a building. */
	bool CanSeatBuilding(const UWorld& World, const FTransform& Transform, const FVector2D& HalfExtent);

	/**
	 * @return Whether nothing stands in the footprint, grown by the building spacing.
	 * @param IgnoredActors The ground, and for a pit on a defense line the line's trench, whose start cap the pit
	 * replaces.
	 */
	bool IsSiteClear(const UWorld& World, const FTransform& Transform, const FVector2D& HalfExtent,
	                 const TArray<const AActor*>& IgnoredActors);

	/** @return Whether units can reach the building's +Y side, where its exit or dock is. */
	bool HasNavigableApron(UWorld& World, const FTransform& Transform, const FVector2D& HalfExtent);
}
