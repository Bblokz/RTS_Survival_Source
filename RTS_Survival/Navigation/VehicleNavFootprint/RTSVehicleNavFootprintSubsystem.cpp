// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.
#include "RTS_Survival/Navigation/VehicleNavFootprint/RTSVehicleNavFootprintSubsystem.h"
#include "RTS_Survival/Game/Net/RTSNetRole.h"

#include "EngineUtils.h"
#include "TimerManager.h"
#include "Engine/World.h"
#include "NavigationPath.h"
#include "RTS_Survival/Units/Tanks/AITankMaster.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/PathFollowingComponent/TrackPathFollowingComponent.h"

namespace RTSVehicleNavFootprintSubsystemPrivate
{
	// Tiles around the footprint rebuild asynchronously; the first pass catches most, the second the busy frames.
	constexpr float FirstRepathDelaySeconds = 0.6f;
	constexpr float SecondRepathDelaySeconds = 2.f;
	// The vehicle navmeshes grow the footprint by up to 200 cm; a path passing that close also changes.
	constexpr float CrossingMargin = 400.f;
	// Segments are tested on the ground plane.
	constexpr float FlatBoxHalfHeight = 1000000.f;
}

void URTSVehicleNavFootprintSubsystem::OnFootprintChanged(const FBox& ChangedBounds)
{
	using namespace RTSVehicleNavFootprintSubsystemPrivate;
	UWorld* World = GetWorld();
	if (not IsValid(World) || not ChangedBounds.IsValid)
	{
		return;
	}
	TWeakObjectPtr<URTSVehicleNavFootprintSubsystem> WeakThis(this);
	for (const float DelaySeconds : {FirstRepathDelaySeconds, SecondRepathDelaySeconds})
	{
		FTimerHandle UnusedHandle;
		World->GetTimerManager().SetTimer(UnusedHandle, FTimerDelegate::CreateLambda([WeakThis, ChangedBounds]()
		{
			if (WeakThis.IsValid())
			{
				WeakThis->RepathVehiclesCrossing(ChangedBounds);
			}
		}), DelaySeconds, false);
	}
}

void URTSVehicleNavFootprintSubsystem::RepathVehiclesCrossing(const FBox& ChangedBounds)
{
	using namespace RTSVehicleNavFootprintSubsystemPrivate;
	const FVector Center = ChangedBounds.GetCenter();
	const FVector Extent = ChangedBounds.GetExtent();
	const FBox FlatArea = FBox::BuildAABB(
		FVector(Center.X, Center.Y, 0.f),
		FVector(Extent.X + CrossingMargin, Extent.Y + CrossingMargin, FlatBoxHalfHeight));
	for (TActorIterator<ATankMaster> TankIterator(GetWorld()); TankIterator; ++TankIterator)
	{
		if (FRTSNetRole::GetIsLingeringDeadPawn(*TankIterator))
		{
			continue;
		}
		const ATankMaster* Tank = *TankIterator;
		const AAITankMaster* Controller = IsValid(Tank) ? Cast<AAITankMaster>(Tank->GetController()) : nullptr;
		UTrackPathFollowingComponent* PathFollowing = IsValid(Controller)
			                                              ? Cast<UTrackPathFollowingComponent>(
				                                              Controller->GetPathFollowingComponent())
			                                              : nullptr;
		if (not IsValid(PathFollowing) || not PathFollowing->GetIsFollowingPath())
		{
			continue;
		}
		if (not GetDoesRemainingPathCross(*PathFollowing, FlatArea))
		{
			continue;
		}
		++M_RepathRequestCount;
		PathFollowing->RepathAfterNavigationChange();
	}
}

bool URTSVehicleNavFootprintSubsystem::GetDoesRemainingPathCross(
	const UTrackPathFollowingComponent& PathFollowing,
	const FBox& Area)
{
	const FNavPathSharedPtr Path = PathFollowing.GetPath();
	if (not Path.IsValid())
	{
		return false;
	}
	const TArray<FNavPathPoint>& Points = Path->GetPathPoints();
	const int32 FirstIndex = FMath::Max(0, static_cast<int32>(PathFollowing.GetNextPathIndex()) - 1);
	for (int32 PointIndex = FirstIndex; PointIndex + 1 < Points.Num(); ++PointIndex)
	{
		const FVector SegmentStart(Points[PointIndex].Location.X, Points[PointIndex].Location.Y, 0.f);
		const FVector SegmentEnd(Points[PointIndex + 1].Location.X, Points[PointIndex + 1].Location.Y, 0.f);
		if (Area.IsInside(SegmentStart) || Area.IsInside(SegmentEnd))
		{
			return true;
		}
		const FVector Segment = SegmentEnd - SegmentStart;
		if (Segment.IsNearlyZero())
		{
			continue;
		}
		if (FMath::LineBoxIntersection(Area, SegmentStart, SegmentEnd, Segment))
		{
			return true;
		}
	}
	return false;
}
