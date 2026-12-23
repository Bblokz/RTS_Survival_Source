#include "CoopRouteWork.h"

void FCoopRouteWork::SkipPassed(TArray<FVector>& Points, const FVector& From, const FVector& Goal)
{
	if (Points.IsEmpty())
	{
		return;
	}
	const FVector Flat(1., 1., 0.);
	double Nearest = TNumericLimits<double>::Max();
	int32 Passed = 0;
	for (int32 Index = 0; Index < Points.Num(); ++Index)
	{
		const FVector Start = Points[Index] * Flat;
		const FVector End = (Points.IsValidIndex(Index + 1) ? Points[Index + 1] : Goal) * Flat;
		const FVector Closest = FMath::ClosestPointOnSegment(From * Flat, Start, End);
		const double Distance = FVector::DistSquared(Closest, From * Flat);
		// On a corner both legs are equally near; the later one leads on.
		if (Distance > Nearest)
		{
			continue;
		}
		Nearest = Distance;
		const bool bBeforeRoute = Index == 0 && Closest.Equals(Start);
		Passed = bBeforeRoute ? 0 : Index + 1;
	}
	Points.RemoveAt(0, Passed);
}

// Preserve BuildLeggedRoute's candidate order, room preference, staging and partial-path rejection.
void FCoopRouteWork::BeginLeg(const UObject* Context)
{
	using namespace EnemyAttackRoutePrivate;
	using namespace EnemyAttackRouteConstants;
	if (M_Leg == 0)
	{
		M_Start = Route.Last();
		M_LegCount = FMath::Max(1, FMath::CeilToInt(FVector::Dist2D(M_Start, Target) / DefaultMaxLegLength));
	}
	bM_Staging = ++M_Leg >= M_LegCount;
	FVector Desired = FMath::Lerp(M_Start, Target, float(M_Leg) / M_LegCount);
	if (bM_Staging)
	{
		if (FVector::Dist2D(M_Start, Target) <= DefaultStagingDistance * 1.5f)
		{
			FinishLeg(nullptr);
			return;
		}
		while (Route.Num() > StartCount && FVector::Dist2D(Route.Last(), Target) < DefaultStagingDistance)
		{
			Route.Pop();
		}
		Desired = Target - (Target - M_Start).GetSafeNormal2D() * DefaultStagingDistance;
		bM_Onward = FEnemyAttackRoute::ProjectOntoNavigation(Context, Target, TargetProjectionExtent, M_Onward);
	}
	M_Previous = Route.Last();
	M_Forward = (Desired - M_Previous).GetSafeNormal2D();
	M_Desired = Desired;
	M_Projection = 0;
}

void FCoopRouteWork::ProjectNext(const UObject* Context)
{
	using namespace EnemyAttackRoutePrivate;
	using namespace EnemyAttackRouteConstants;
	// Project in the reference order, stopping as soon as the next room test can run.
	constexpr int32 AttemptsPerTick = 2;
	const int32 Count = 1 + AlongNudges.Num() * LateralNudges.Num();
	for (int32 Attempt = 0; Attempt < AttemptsPerTick && M_Projection < Count; ++Attempt)
	{
		const int32 Offset = M_Projection++ - 1;
		FVector Candidate = M_Desired;
		if (Offset >= 0)
		{
			const FVector Side = FVector::CrossProduct(M_Forward, FVector::UpVector);
			Candidate += M_Forward * AlongNudges[Offset / LateralNudges.Num()]
				+ Side * LateralNudges[Offset % LateralNudges.Num()];
		}
		FVector Point;
		if (FEnemyAttackRoute::ProjectOntoNavigation(Context, Candidate, ProjectionExtent, Point))
		{
			M_Projected.Add(Point);
			break;
		}
	}
	if (M_Projection == Count)
	{
		M_Projection = INDEX_NONE;
		if (M_Projected.IsEmpty())
		{
			FinishLeg(nullptr);
		}
	}
}

void FCoopRouteWork::FinishLeg(const FVector* Choice)
{
	if (Choice)
	{
		Route.Add(*Choice);
	}
	M_Projection = INDEX_NONE;
	M_Projected.Reset();
	M_Candidate = 0;
	bM_Checking = false;
	bM_CheckOnward = false;
	M_NavIndex = 0;
	bM_CheckedPath = false;
	if (bM_Staging)
	{
		Route.RemoveAt(0);
		Route.Add(Target);
		bM_Done = true;
	}
}

void FCoopRouteWork::Reject()
{
	bM_Checking = false;
	bM_CheckOnward = false;
	bM_CheckedPath = false;
	M_NavIndex = 0;
	if (++M_Candidate >= 2 * M_Projected.Num() && M_Projection == INDEX_NONE)
	{
		FinishLeg(&M_Projected[0]);
	}
}

void FCoopRouteWork::CheckPath(const UObject* Context)
{
	auto* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(Context->GetWorld());
	const FVector& Point = M_Projected[M_Candidate % M_Projected.Num()];
	if (IsValid(Nav) && Nav->NavDataSet.IsValidIndex(M_NavIndex))
	{
		const ANavigationData* Data = Nav->NavDataSet[M_NavIndex++];
		if (not IsValid(Data))
		{
			return;
		}
		FPathFindingQuery Query(nullptr, *Data, bM_CheckOnward ? Point : M_Previous, bM_CheckOnward ? M_Onward : Point);
		Query.SetAllowPartialPaths(false);
		const FPathFindingResult Result = Nav->FindPathSync(Query);
		if (not Result.IsSuccessful() || not Result.Path.IsValid() || Result.IsPartial())
		{
			Reject();
			return;
		}
		bM_CheckedPath = true;
		return;
	}
	if (not IsValid(Nav) || not bM_CheckedPath)
	{
		Reject();
		return;
	}
	if (bM_Onward && not bM_CheckOnward)
	{
		bM_CheckOnward = true;
		M_NavIndex = 0;
		bM_CheckedPath = false;
		return;
	}
	FinishLeg(&Point);
}

bool FCoopRouteWork::Advance(const UObject* Context)
{
	if (M_Projection != INDEX_NONE && M_Candidate >= M_Projected.Num())
	{
		ProjectNext(Context);
		return bM_Done;
	}
	if (M_Projected.IsEmpty())
	{
		BeginLeg(Context);
		return bM_Done;
	}
	if (bM_Checking)
	{
		CheckPath(Context);
		return bM_Done;
	}
	const FVector& Point = M_Projected[M_Candidate % M_Projected.Num()];
	bM_Checking = M_Candidate < M_Projected.Num()
		? FEnemyAttackRoute::GetHasRoomForFormation(Context, Point, M_Forward)
		: FEnemyAttackRoute::GetIsOpenGround(Context, Point);
	if (not bM_Checking)
	{
		Reject();
	}
	return bM_Done;
}
