// Copyright 2020 313 Studios. All Rights Reserved.


#include "AsyncMoveTo.h"

#include "AIController.h"
#include "NavigationSystem.h"
#include "Navigation/PathFollowingComponent.h"
#include "NavMesh/NavMeshPath.h"

UAsyncMoveTo * UAsyncMoveTo::AsyncMoveTo(const UObject * WorldContextObject, AAIController * Controller, const FVector & Dest, float AcceptanceRadius, bool bStopOnOverlap, bool bUsePathfinding, bool bProjectDestinationToNavigation, bool bCanStrafe, TSubclassOf<UNavigationQueryFilter> FilterClass, bool bAllowPartialPath)
{
	UAsyncMoveTo* PathFind = NewObject<UAsyncMoveTo>();

	FAIMoveRequest MoveRequest;

	MoveRequest.SetGoalLocation(Dest);
	MoveRequest.SetUsePathfinding(bUsePathfinding);
	MoveRequest.SetAllowPartialPath(bAllowPartialPath);
	MoveRequest.SetProjectGoalLocation(bProjectDestinationToNavigation);
	MoveRequest.SetNavigationFilter(*FilterClass || not IsValid(Controller) ? FilterClass : Controller->GetDefaultNavigationFilterClass());
	MoveRequest.SetAcceptanceRadius(AcceptanceRadius);
	MoveRequest.SetReachTestIncludesAgentRadius(bStopOnOverlap);
	MoveRequest.SetCanStrafe(bCanStrafe);

	PathFind->AIController = Controller;
	PathFind->GoalLocation = Dest;
	PathFind->MoveReq = MoveRequest;

	return PathFind;
}

void UAsyncMoveTo::Activate()
{
	if (not AIController.IsValid())
	{
		return;
	}
	UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(AIController->GetWorld());
	if (NavSys == nullptr || AIController->GetPawn() == nullptr)
	{
		return;
	}

	UPathFollowingComponent* PFollowComp = AIController->GetPathFollowingComponent();

	if (PFollowComp == nullptr)
	{
		return;
	}

	if (!PFollowComp->IsPathFollowingAllowed())
	{
		return;
	}

	const bool bAlreadyAtGoal = PFollowComp->HasReached(GoalLocation, EPathFollowingReachMode::OverlapAgent);

	// script source, keep only one move request at time
	if (PFollowComp->GetStatus() != EPathFollowingStatus::Idle)
	{
		PFollowComp->AbortMove(*NavSys, FPathFollowingResultFlags::ForcedScript | FPathFollowingResultFlags::NewRequest
			, FAIRequestID::AnyRequest, bAlreadyAtGoal ? EPathFollowingVelocityMode::Reset : EPathFollowingVelocityMode::Keep);
	}

	// script source, keep only one move request at time
	if (PFollowComp->GetStatus() != EPathFollowingStatus::Idle)
	{
		PFollowComp->AbortMove(*NavSys, FPathFollowingResultFlags::ForcedScript | FPathFollowingResultFlags::NewRequest);
	}

	if (bAlreadyAtGoal)
	{
		PFollowComp->RequestMoveWithImmediateFinish(EPathFollowingResult::Success);
	}
	else
	{
		const ANavigationData* NavData = NavSys->GetNavDataForProps(AIController->GetNavAgentPropertiesRef());
		if (NavData)
		{
			PathCompleted.BindUObject(this, &UAsyncMoveTo::OnPathRequestCompleted);

			FPathFindingQuery Query; //(AIController, *NavData, AIController->GetNavAgentLocation(), GoalLocation);
			AIController->BuildPathfindingQuery(MoveReq, Query);
			NavSys->FindPathAsync(AIController->GetNavAgentPropertiesRef(), Query, PathCompleted, EPathFindingMode::Regular);
		}
	}
}

void UAsyncMoveTo::OnPathRequestCompleted(uint32 RequestID, ENavigationQueryResult::Type Result, FNavPathSharedPtr NewPath)
{
	UPathFollowingComponent* PathFollowing = AIController.IsValid() ? AIController->GetPathFollowingComponent() : nullptr;
	if (NewPath.IsValid() && IsValid(PathFollowing))
	{
		PathFollowing->RequestMove(MoveReq, NewPath);
	}

	CompletedRequest.Broadcast(Result);
}
