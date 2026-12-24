#include "CoopWavePath.h"
#include "NavigationSystem.h"
#include "NavigationData.h"
#include "NavMesh/RecastNavMesh.h"
#include "GameFramework/Actor.h"
#include "RTS_Survival/Navigation/RTSNavigationHelpers/FRTSNavigationHelpers.h"

void FCoopWavePath::Issue(AActor& Actor, TFunctionRef<void()> Move)
{
	TGuardValue<FCoopWavePath*> Scope(Active, this);
	Recipient = &Actor;
#if RTS_WITH_MAP_TESTS
	const double Begin = FPlatformTime::Seconds();
	QueryStart = SearchStart = BaseEnd = AssignStart = AssignEnd = 0.;
	PathStatus = INDEX_NONE;
#endif
	Move();
#if RTS_WITH_MAP_TESTS
	const double End = FPlatformTime::Seconds();
	constexpr double DetailSeconds = 0.0004;
	constexpr double Micros = 1000000.;
	if (End - Begin >= DetailSeconds)
	{
		const double Before = AssignStart > 0. ? AssignStart : End;
		const double Finished = BaseEnd > 0. ? BaseEnd : Before;
		const double Search = SearchStart > 0. ? SearchStart : Finished;
		const double Setup = QueryStart > 0. ? QueryStart : Search;
		const double After = AssignEnd > 0. ? AssignEnd : End;
		UE_LOG(LogTemp, Display, TEXT("RTS_NET_SMOKE WAVE_MOVE actor=%s us=%.1f through_base_path=%.1f offsets=%.1f dispatch=%.1f points=%d command=%.1f setup=%.1f search=%.1f fallback=%.1f status=%d"),
			*GetNameSafe(Recipient.Get()), (End - Begin) * Micros, (Finished - Begin) * Micros,
			(After - Before) * Micros, (End - After) * Micros, Points.Num(), (Setup - Begin) * Micros,
			(Search - Setup) * Micros, (Finished - Search) * Micros,
			PathStatus > 0 ? (End - Finished) * Micros : 0., PathStatus);
	}
#endif
	Recipient.Reset();
	Paths.Reset();
	Points.Reset();
}

void FCoopWavePath::AddOffsetPath(const FNavPathSharedPtr& Path, const FVector& Offset, const FVector& FinalOffset)
{
	Paths.Add(Path);
	auto& Route = Path->GetPathPoints();
	for (int32 Index = 0; Index < Route.Num(); ++Index)
	{
		if (FRTSNavigationHelpers::GetIsLinkPoint(Route, Index))
		{
			continue;
		}
		auto& Location = Route[Index].Location;
		Location += Index + 1 == Route.Num() ? FinalOffset : Offset * FMath::FRandRange(0.8f, 1.2f);
		Points.Emplace_GetRef(Location).bHintProjection2D = true;
	}
}

void FCoopWavePath::Project(UWorld& World)
{
	const auto* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(&World);
	const auto* Data = Navigation ? Navigation->GetDefaultNavDataInstance() : nullptr;
	if (not Data || Points.IsEmpty())
	{
		return;
	}
	// Match ProjectLocationOnNavMesh with bProjectInZDirection=false.
	const FVector Extent(200., 200., 5.);
	const auto* Recast = Cast<ARecastNavMesh>(Data);
	const FVector Limit = Recast ? Recast->GetModifiedQueryExtent(Extent) : Extent;
	if (Recast)
	{
		Recast->BatchProjectPoints(Points, Extent);
	}
	int32 Index = 0;
	for (const auto& Path : Paths)
	{
		auto& Route = Path->GetPathPoints();
		for (int32 PointIndex = 0; PointIndex < Route.Num(); ++PointIndex)
		{
			// AddOffsetPath made no work for these.
			if (FRTSNavigationHelpers::GetIsLinkPoint(Route, PointIndex))
			{
				continue;
			}
			auto& Point = Route[PointIndex];
			auto& Work = Points[Index++];
			if (not Recast)
			{
				FNavLocation Location;
				if (Data->ProjectPoint(Work.Point, Location, Extent))
				{
					Point.Location = Location.Location;
				}
				continue;
			}
			// UE 5.5 batch uses a bounding sphere. The individual query rejects
			// points outside any axis of the voxel-adjusted box, especially in Z.
			if (not Work.bResult)
			{
				continue;
			}
			const FVector Delta = (Work.OutLocation.Location - Work.Point).GetAbs();
			if (Delta.X <= Limit.X && Delta.Y <= Limit.Y && Delta.Z <= Limit.Z)
			{
				Point.Location = Work.OutLocation.Location;
			}
		}
	}
}
