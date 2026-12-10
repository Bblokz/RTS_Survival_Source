#pragma once

#include "CoreMinimal.h"

class AActor;
class UWorld;
class ANavigationData;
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

	/**
	 * @return Whether units can reach the building at this point of its own frame: its training exit, or the dock side.
	 */
	bool HasNavigableApron(UWorld& World, const FTransform& Transform, const FVector& LocalApron);

	/** Where a training building lets its units out (its AITrainingExit); forward is the way units leave. */
	struct FTrainingExitPose
	{
		// In the building's own frame from FindTrainingExitPose; in world space from FindBuiltTrainingExit.
		FTransform Transform = FTransform::Identity;
		// Tanks need the wide lane; squads (barracks) the narrow one.
		bool bVehicle = true;
	};

	/**
	 * @brief Reads the exit of a training building from its Blueprint, so the planner can turn the door to open ground
	 * before the building exists. Cached per class.
	 * @return Unset for a class without a UEnemyBuildingTrainerComponent. A trainer without an exit component leaves in
	 * front (+X) of its bounds; the pose then lies on the local X axis at FallbackForwardCm.
	 */
	TOptional<FTrainingExitPose> FindTrainingExitPose(UClass* BuildingClass, double FallbackForwardCm);

	/** @return The trainer of a standing building as an exit pose in world space; unset for any other building. */
	TOptional<FTrainingExitPose> FindBuiltTrainingExit(const AActor& Building);

	/** The ground in front of a training exit that units drive out over and that nothing may be built on. */
	struct FExitLane
	{
		FVector2D Centre = FVector2D::ZeroVector;
		FVector2D Forward = FVector2D(1., 0.);
		double HalfLength = 0.;
		double HalfWidth = 0.;

		FTransform ToTransform(double GroundZ) const;
	};

	FExitLane MakeExitLane(const FTransform& WorldExit, bool bVehicle);

	/** @return Whether a footprint (centre transform, half extents, grown by Margin) covers any part of the lane. */
	bool DoesFootprintCoverLane(const FTransform& Site, const FVector2D& HalfExtent, const FExitLane& Lane, double Margin);

	/** @return Whether nothing static (buildings, props, walls) stands on the lane; units on it do not count. */
	bool IsLaneClear(const UWorld& World, const FExitLane& Lane, double GroundZ, const TArray<const AActor*>& IgnoredActors);

	/**
	 * @return Whether the planner uses the attack routes from hostile starts (on unless -SkirmishRoutePlanningOff, which
	 * restores the straight-line threat planning for A/B tests).
	 */
	bool GetIsRoutePlanningEnabled();

	/** The navmesh attackers path on: the medium tank agent's (most attacks are tanks); the default navmesh without it. */
	const ANavigationData* FindAttackNavData(UWorld& World);

	/**
	 * A navmesh route that keeps searching when one search runs out of nodes (the project's search budget), the way units
	 * continue long paths in stages.
	 * @return The route's points from From towards To; empty without a route. bOutPartial when it ends short of To.
	 */
	TArray<FVector> FindStagedPath(UWorld& World, const ANavigationData* NavData, const FVector& From, const FVector& To,
	                               bool& bOutPartial);
}
