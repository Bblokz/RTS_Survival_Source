
#include "FRTSNavigationHelpers.h"

#include "AIController.h"
#include "AITypes.h"
#include "NavigationSystem.h"
#include "Navigation/PathFollowingComponent.h"
// include the pawn movement component  for casting.
#include "GameFramework/PawnMovementComponent.h"
#include "GameFramework/NavMovementComponent.h"
#include "RTS_Survival/Navigation/NavQueryFilterSettings/RTSNavQueryFilterSettings.h"

#include "RTS_Survival/Navigation/RTSNavAgentRegistery/RTSNavAgentRegistery.h"
#include "RTS_Survival/Navigation/RTSNavAgents/IRTSNavAgent/IRTSNavAgent.h"
#include "RTS_Survival/Navigation/RTSNavAI/IRTSNavAI.h"
#include "NavMesh/NavMeshPath.h"


void FRTSNavigationHelpers::ConfigureMoveRequestForPartialPathFinding(FAIMoveRequest& MoveRequest)
{
	MoveRequest.SetUsePathfinding(true);
	MoveRequest.SetAllowPartialPath(true);
	MoveRequest.SetRequireNavigableEndLocation(false);
	MoveRequest.SetProjectGoalLocation(false);
}

namespace RTSSearchLimitedPathConstants
{
	// Each stage is one more search of DefaultMaxSearchNodes; six of them reach far past the longest map diagonal.
	constexpr int32 MaxStages = 6;
	// A stage that gets no closer to the goal than this means the rest of the way is not reachable.
	constexpr float MinStageProgressCm = 100.f;
}

namespace
{
	/** Appends a stage that starts where the path ends: the stage's first point replaces the old end point. */
	void AppendPathStage(FNavigationPath& Path, const FNavigationPath& Stage)
	{
		TArray<FNavPathPoint>& PathPoints = Path.GetPathPoints();
		PathPoints.Pop(EAllowShrinking::No);
		PathPoints.Append(Stage.GetPathPoints());

		FNavMeshPath* const MeshPath = Path.CastPath<FNavMeshPath>();
		const FNavMeshPath* const StageMeshPath = Stage.CastPath<FNavMeshPath>();
		if (MeshPath == nullptr || StageMeshPath == nullptr)
		{
			return;
		}
		// The corridor keeps path invalidation and corridor queries covering the whole route.
		const TArray<NavNodeRef>& StageCorridor = StageMeshPath->PathCorridor;
		const bool bSharesJoinPoly = MeshPath->PathCorridor.Num() > 0 && StageCorridor.Num() > 0
			&& MeshPath->PathCorridor.Last() == StageCorridor[0];
		for (int32 CorridorIndex = bSharesJoinPoly ? 1 : 0; CorridorIndex < StageCorridor.Num(); ++CorridorIndex)
		{
			MeshPath->PathCorridor.Add(StageCorridor[CorridorIndex]);
			MeshPath->PathCorridorCost.Add(StageMeshPath->PathCorridorCost.IsValidIndex(CorridorIndex)
				                               ? StageMeshPath->PathCorridorCost[CorridorIndex]
				                               : 0.0);
		}
		MeshPath->CustomNavLinkIds.Append(StageMeshPath->CustomNavLinkIds);
		MeshPath->OnPathCorridorUpdated();
	}
}

bool FRTSNavigationHelpers::GetIsLinkPoint(const TArray<FNavPathPoint>& PathPoints, const int32 PointIndex)
{
	const auto StartsLink = [&PathPoints](const int32 Index)
	{
		return PathPoints.IsValidIndex(Index) && FNavMeshNodeFlags(PathPoints[Index].Flags).IsNavLink();
	};
	return StartsLink(PointIndex) || StartsLink(PointIndex - 1);
}

bool FRTSNavigationHelpers::ContinueSearchLimitedPath(
	UNavigationSystemV1& NavigationSystem,
	const FPathFindingQuery& Query,
	FNavigationPath& Path)
{
	using namespace RTSSearchLimitedPathConstants;
	bool bExtended = false;
	for (int32 Stage = 0; Stage < MaxStages; ++Stage)
	{
		if (not Path.IsValid() || not Path.IsPartial() || not Path.DidSearchReachedLimit()
			|| Path.GetPathPoints().Num() == 0)
		{
			return bExtended;
		}
		const FVector StageStart = Path.GetPathPoints().Last().Location;
		const FVector Goal = Path.GetGoalActor() != nullptr ? Path.GetGoalLocation() : Query.EndLocation;

		FPathFindingQuery StageQuery(Query);
		StageQuery.StartLocation = StageStart;
		StageQuery.EndLocation = Goal;
		StageQuery.SetPathInstanceToUpdate(nullptr);
		StageQuery.SetAllowPartialPaths(true);
		const FPathFindingResult StageResult = NavigationSystem.FindPathSync(StageQuery);
		if (not StageResult.IsSuccessful() || not StageResult.Path.IsValid()
			|| StageResult.Path->GetPathPoints().Num() < 2)
		{
			return bExtended;
		}
		const FNavigationPath& StagePath = *StageResult.Path;
		const float Progress = FVector::Dist(StageStart, Goal)
			- FVector::Dist(StagePath.GetPathPoints().Last().Location, Goal);
		if (Progress < MinStageProgressCm)
		{
			return bExtended;
		}
		AppendPathStage(Path, StagePath);
		Path.SetIsPartial(StagePath.IsPartial());
		Path.SetSearchReachedLimit(StagePath.DidSearchReachedLimit());
		bExtended = true;
	}
	return bExtended;
}

void FRTSNavigationHelpers::ContinueSearchLimitedPathAndReplans(
	UNavigationSystemV1& NavigationSystem,
	const FPathFindingQuery& Query,
	const FNavPathSharedPtr& Path)
{
	if (not Path.IsValid())
	{
		return;
	}
	ContinueSearchLimitedPath(NavigationSystem, Query, *Path);

	FPathFindingQuery ReplanQuery(Query);
	// The path owns this observer; a reference back to it would keep the path alive forever.
	ReplanQuery.SetPathInstanceToUpdate(nullptr);
	Path->AddObserver(FNavigationPath::FPathObserverDelegate::FDelegate::CreateLambda(
		[ReplanQuery](FNavigationPath* UpdatedPath, const ENavPathEvent::Type Event)
		{
			if (UpdatedPath == nullptr || (Event != ENavPathEvent::UpdatedDueToNavigationChanged
				&& Event != ENavPathEvent::UpdatedDueToGoalMoved))
			{
				return;
			}
			const ANavigationData* const NavigationData = UpdatedPath->GetNavigationDataUsed();
			UNavigationSystemV1* const ReplanNavigationSystem = NavigationData != nullptr
				? FNavigationSystem::GetCurrent<UNavigationSystemV1>(NavigationData->GetWorld())
				: nullptr;
			if (ReplanNavigationSystem == nullptr)
			{
				return;
			}
			FPathFindingQuery StageQuery(ReplanQuery);
			StageQuery.NavData = NavigationData;
			ContinueSearchLimitedPath(*ReplanNavigationSystem, StageQuery, *UpdatedPath);
		}));
}

void FRTSNavigationHelpers::SetupNavDataForTypeOnPawn(UWorld* World, APawn* InPawn)
{
	if (not World || not InPawn)
	{
		return;
	}

	URTSNavAgentRegistry* Reg = URTSNavAgentRegistry::Get(InPawn);
	if (not IsValid(Reg))
	{
		RTSFunctionLibrary::ReportNullErrorComponent(InPawn, "URTSNavAgentRegistry",
			"FRTSNavigationHelpers::SetupNavDataForTypeOnPawn");
		return;
	}

	IRTSNavAgentInterface* NavAgent = Cast<IRTSNavAgentInterface>(InPawn);
	if (not NavAgent)
	{
		RTSFunctionLibrary::ReportError(
			TEXT("FRTSNavigationHelpers::SetupNavDataForTypeOnPawn: Pawn does not implement IRTSNavAgent interface."));
		return;
	}

	const ERTSNavAgents AgentType = NavAgent->GetRTSNavAgentType();
	if (AgentType == ERTSNavAgents::NONE)
	{
		RTSFunctionLibrary::ReportError(
			TEXT("FRTSNavigationHelpers::SetupNavDataForTypeOnPawn: Pawn's GetRTSNavAgentType returned NONE."));
		return;
	}

	const FNavDataConfig* const AgentCfg = Reg->FindAgentConfig(World, AgentType);
	if (not AgentCfg)
	{
		RTSFunctionLibrary::ReportError(
			TEXT("FRTSNavigationHelpers::SetupNavDataForTypeOnPawn: Could not find NavDataConfig for Pawn's agent type.\n Name of type:")
			+ Global_GetRTSNavAgentName(AgentType));
		return;
	}

	// Override the pawn's NavAgentProps to the character's config.
	if (UNavMovementComponent* const NavComp = Cast<UNavMovementComponent>(InPawn->GetMovementComponent()))
	{
		NavComp->NavAgentProps = static_cast<const FNavAgentProperties&>(*AgentCfg);
		NavComp->SetUpdateNavAgentWithOwnersCollisions(false);
	}

	// Ensure default query filter is set on its controller so all future pathfinding uses it automatically.
	SetupDefaultFilterForTypeOnPawn(World, InPawn, AgentType);
}

void FRTSNavigationHelpers::SetupDefaultFilterForTypeOnPawn(UWorld* World, APawn* InPawn, const ERTSNavAgents AgentType)
{
	if (not World || not InPawn)
	{
		return;
	}

	// Controller must be AI for DefaultNavigationFilterClass to apply to MoveTo, BT tasks, etc.
	AAIController* const AICon = Cast<AAIController>(InPawn->GetController());
	if (not AICon)
	{
		// Not an error in all cases (e.g., not possessed yet), but worth a breadcrumb in logs while integrating.
		RTSFunctionLibrary::ReportError(TEXT("SetupDefaultFilterForTypeOnPawn: Pawn is not possessed by an AAIController."));
		return;
	}

	const URTSNavQueryFilterSettings* const Settings = URTSNavQueryFilterSettings::Get();
	if (not Settings)
	{
		RTSFunctionLibrary::ReportError(TEXT("SetupDefaultFilterForTypeOnPawn: URTSNavQueryFilterSettings not found."));
		return;
	}

	const TSubclassOf<UNavigationQueryFilter> FilterClass = Settings->ResolveFilterClassForAgent(AgentType);
	if (not *FilterClass)
	{
		// No mapping configured: do nothing; controller/NavData defaults will be used.
		return;
	}
	IRTSNavAIInterface* NavAI = Cast<IRTSNavAIInterface>(AICon);
	if (not NavAI)
	{
		RTSFunctionLibrary::ReportError(
			TEXT("SetupDefaultFilterForTypeOnPawn: AIController does not implement IRTSNavAI interface."));
		return;
	}

	// This property is the source of truth for default pathfinding filters on AAIController.
	// All MoveTo* calls (and BT MoveTo) fall back to this when no FilterClass is provided. (See UE docs.)
	NavAI->SetDefaultQueryFilter(FilterClass);

}
