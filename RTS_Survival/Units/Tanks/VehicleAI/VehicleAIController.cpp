// Copyright 2020 313 Studios. All Rights Reserved.


#include "VehicleAIController.h"

#include "NavigationSystem.h"
#include "Components/VehiclePathFollowingComponent.h"
#include "RTS_Survival/Navigation/RTSNavigationHelpers/FRTSNavigationHelpers.h"

// class UVehiclePathFollowingComponent;

AVehicleAIController::AVehicleAIController(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<UVehiclePathFollowingComponent>(TEXT("PathFollowingComponent")))
{
}

void AVehicleAIController::FindPathForMoveRequest(const FAIMoveRequest& MoveRequest, FPathFindingQuery& Query,
                                                  FNavPathSharedPtr& OutPath) const
{
	Super::FindPathForMoveRequest(MoveRequest, Query, OutPath);
	UNavigationSystemV1* const NavigationSystem = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (NavigationSystem != nullptr)
	{
		FRTSNavigationHelpers::ContinueSearchLimitedPathAndReplans(*NavigationSystem, Query, OutPath);
	}
}

FVector AVehicleAIController::OnNewPathSegment_Implementation(int PathPointIndex, FVector StartSegmentLocation, FVector TargetSegmentLocation, const UClass* AreaClass, bool bIsOnNavLink)
{
	return TargetSegmentLocation;
}
