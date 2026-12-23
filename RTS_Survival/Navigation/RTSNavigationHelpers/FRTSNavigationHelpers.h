#pragma once
#include "CoreMinimal.h"
enum class ERTSNavAgents : uint8;
struct FAIMoveRequest;
struct FPathFindingQuery;
struct FNavigationPath;
struct FNavPathPoint;
class UNavigationSystemV1;
class IRTSNavAgent;
typedef TSharedPtr<FNavigationPath, ESPMode::ThreadSafe> FNavPathSharedPtr;

/**
 * @brief Centralizes navigation policies shared by RTS unit AI controllers.
 */
class FRTSNavigationHelpers
{
public:
	static void SetupNavDataForTypeOnPawn(UWorld* World, APawn* InPawn);

	/**
	 * @brief Allows units to approach an unreachable goal instead of rejecting the move before pathfinding.
	 * @param MoveRequest Request to configure for closest-reachable movement.
	 */
	static void ConfigureMoveRequestForPartialPathFinding(FAIMoveRequest& MoveRequest);

	/**
	 * @brief Finishes a path that the A* search cut short at its node budget (DefaultMaxSearchNodes): searches on
	 * from where the path ended, in stages, and appends each stage, so a long move reaches its goal instead of
	 * stopping part-way. Paths that are complete, or partial because the goal is unreachable, are left as they are.
	 * @param NavigationSystem Runs the stage searches.
	 * @param Query The query that found the path; its nav data, filter and goal are reused for every stage.
	 * @param Path Path to extend in place.
	 * @return True when at least one stage was appended.
	 */
	static bool ContinueSearchLimitedPath(
		UNavigationSystemV1& NavigationSystem,
		const FPathFindingQuery& Query,
		FNavigationPath& Path);

	/**
	 * @brief Continues the path now and again after every re-plan: the navigation system re-plans an invalidated
	 * path with one plain search, which would cut a long path short again.
	 * @param NavigationSystem Runs the stage searches.
	 * @param Query The query that found the path.
	 * @param Path Path a move request is about to follow.
	 */
	static void ContinueSearchLimitedPathAndReplans(
		UNavigationSystemV1& NavigationSystem,
		const FPathFindingQuery& Query,
		const FNavPathSharedPtr& Path);

	/**
	 * @brief The two ends of a jump link (a laid bridge) must stay where they are when soldiers spread out over a
	 * path: beside them there is no ground.
	 * @param PathPoints Points of the path.
	 * @param PointIndex Point that is about to be moved.
	 * @return Whether the point starts or ends a link.
	 */
	static bool GetIsLinkPoint(const TArray<FNavPathPoint>& PathPoints, int32 PointIndex);

private:
	/**
    	 * @brief Apply the default nav query filter to the pawn's AIController, based on its ERTSNavAgents type.
    	 * @param World Owning world (used for context/logging).
    	 * @param InPawn Target pawn (must be possessed by an AAIController to be effective).
    	 * @param AgentType Agent enum previously validated (not NONE).
    	 */
	static void SetupDefaultFilterForTypeOnPawn(UWorld* World, APawn* InPawn, ERTSNavAgents AgentType);
};

