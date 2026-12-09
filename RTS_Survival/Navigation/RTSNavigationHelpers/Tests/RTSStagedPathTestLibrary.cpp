// Copyright (C) 2020-2025 Bas Blokzijl - All rights reserved.

#include "RTSStagedPathTestLibrary.h"

#include "NavigationData.h"
#include "NavigationSystem.h"
#include "RTS_Survival/Navigation/RTSNavigationHelpers/FRTSNavigationHelpers.h"

namespace
{
	FString DescribePath(const FNavigationPath& Path, const FVector& Goal)
	{
		// Largest gap between consecutive points: a badly joined stage would show as a jump.
		double LargestStepCm = 0.0;
		const TArray<FNavPathPoint>& Points = Path.GetPathPoints();
		for (int32 PointIndex = 1; PointIndex < Points.Num(); ++PointIndex)
		{
			LargestStepCm = FMath::Max(LargestStepCm, FVector::Dist(Points[PointIndex - 1].Location,
			                                                        Points[PointIndex].Location));
		}
		const double EndToGoalCm = Points.Num() > 0 ? FVector::Dist2D(Points.Last().Location, Goal) : -1.0;
		return FString::Printf(TEXT("partial=%d limit=%d points=%d length_m=%.0f end_to_goal_m=%.1f largest_step_m=%.0f"),
		                       Path.IsPartial() ? 1 : 0, Path.DidSearchReachedLimit() ? 1 : 0, Points.Num(),
		                       Path.GetLength() / 100.0, EndToGoalCm / 100.0, LargestStepCm / 100.0);
	}
}

FString URTSStagedPathTestLibrary::DescribeStagedPath(const UObject* WorldContextObject,
                                                      ANavigationData* NavigationData,
                                                      const FVector Start, const FVector End)
{
	UWorld* World = GEngine != nullptr
		                      ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::LogAndReturnNull)
		                      : nullptr;
	UNavigationSystemV1* NavigationSystem = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
	if (NavigationSystem == nullptr || NavigationData == nullptr)
	{
		return TEXT("no navigation system or nav data");
	}
	const FPathFindingQuery Query(nullptr, *NavigationData, Start, End, NavigationData->GetDefaultQueryFilter());
	const FPathFindingResult Result = NavigationSystem->FindPathSync(Query);
	if (not Result.IsSuccessful() || not Result.Path.IsValid())
	{
		return TEXT("single search failed");
	}
	const FString Before = DescribePath(*Result.Path, End);
	const bool bExtended = FRTSNavigationHelpers::ContinueSearchLimitedPath(*NavigationSystem, Query, *Result.Path);
	return FString::Printf(TEXT("single: %s || continued(%d): %s"), *Before, bExtended ? 1 : 0,
	                       *DescribePath(*Result.Path, End));
}
