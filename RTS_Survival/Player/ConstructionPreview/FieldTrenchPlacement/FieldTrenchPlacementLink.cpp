// Copyright (C) Bas Blokzijl - All rights reserved.

// The part of UFieldTrenchPlacementComponent that lets a trench that starts on a join end on one too.

#include "FieldTrenchPlacementComponent.h"

#include "RTS_Survival/Buildings/FieldTrench/RTSFieldTrench.h"

namespace FieldTrenchPlacementLinkPrivate
{
	// The junction at the end may lie this far along its trench from where the mouse is.
	constexpr float MaximumSlideCm = 300.0f;
	constexpr float SlideStepCm = 50.0f;
	// Under this no pieces fit between two ports.
	constexpr float ShortestLinkCm = 150.0f;
	// Junctions this close to each other are the same one.
	constexpr float SameJunctionCm = 1.0f;
	// Far enough from a trench to say which way a branch should go.
	constexpr float HeadingCm = 500.0f;
	// A branch this far along its trench for every step out of it is a slanted one.
	constexpr float LeaningAlong = 1.0f;
	// Seen from the start port, a trench that runs away from it nearly straight ahead has no point opposite the port.
	constexpr float MinimumFacingCross = 0.2f;

	FVector2D GetDirection(const float YawDegrees)
	{
		const float YawRadians = FMath::DegreesToRadians(YawDegrees);
		return FVector2D(FMath::Cos(YawRadians), FMath::Sin(YawRadians));
	}

	// How far along its trench the junction would lie straight in front of the start port; unset when too far.
	TOptional<float> GetSlideInFrontOf(const FFieldTrenchOpenPort& StartPort, const FFieldTrenchSideJoinPlan& Plan,
	                                   const FVector2D& AlongTrench)
	{
		const FVector2D Ahead = GetDirection(StartPort.Yaw);
		const FVector2D ToCentre = Plan.Centre - StartPort.Location;
		const double Cross = FVector2D::CrossProduct(Ahead, AlongTrench);
		if (FMath::Abs(Cross) < MinimumFacingCross)
		{
			return {};
		}
		const double AheadCm = FVector2D::CrossProduct(ToCentre, AlongTrench) / Cross;
		const double SlideCm = FVector2D::DotProduct(StartPort.Location + Ahead * AheadCm - Plan.Centre, AlongTrench);
		if (AheadCm <= 0.0 || FMath::Abs(SlideCm) > MaximumSlideCm)
		{
			return {};
		}
		return static_cast<float>(SlideCm);
	}
}

FFieldTrenchJoinTarget UFieldTrenchPlacementComponent::FindReachableEndJoin(
	const TArray<FVector2D>& DragPath,
	const FFieldTrenchJoinTarget& NearJoin)
{
	const bool bIsSameSearch = DragPath == M_LinkSearch.DragPath && M_StartJoin == M_LinkSearch.StartJoin &&
		NearJoin == M_LinkSearch.NearJoin;
	if (bIsSameSearch)
	{
		return M_LinkSearch.ReachedJoin;
	}
	M_LinkSearch = {DragPath, M_StartJoin, NearJoin, FFieldTrenchJoinTarget()};
	const TOptional<FFieldTrenchOpenPort> StartPort = M_StartJoin.GetPort();
	const TOptional<FFieldTrenchOpenPort> NearPort = NearJoin.GetPort();
	if (not StartPort.IsSet() || not NearPort.IsSet() || not IsValid(M_PreviewTrench))
	{
		return M_LinkSearch.ReachedJoin;
	}
	// The mouse is still by the start: no trench fits there, and every way along the other one would be tried.
	if (FVector2D::Distance(StartPort->Location, DragPath.Last()) < FieldTrenchPlacementLinkPrivate::ShortestLinkCm)
	{
		return M_LinkSearch.ReachedJoin;
	}
#if RTS_WITH_MAP_TESTS
	const double SearchStartSeconds = FPlatformTime::Seconds();
#endif
	M_LinkSearch.ReachedJoin = SearchReachableEndJoin(DragPath, NearJoin);
#if RTS_WITH_MAP_TESTS
	M_SlowestLinkSearchSeconds = FMath::Max(M_SlowestLinkSearchSeconds, FPlatformTime::Seconds() - SearchStartSeconds);
#endif
	return M_LinkSearch.ReachedJoin;
}

FFieldTrenchJoinTarget UFieldTrenchPlacementComponent::SearchReachableEndJoin(
	const TArray<FVector2D>& DragPath,
	const FFieldTrenchJoinTarget& NearJoin)
{
	// The preview trench is used to try the plans, so what it shows now has to be laid again.
	M_LastPlanPath.Reset();
	if (NearJoin.Anchor.IsSet())
	{
		return GetCanLinkTo(DragPath, NearJoin) ? NearJoin : FFieldTrenchJoinTarget();
	}
	for (const FFieldTrenchSideJoin& SideJoin : GetJoinsAlongSide(NearJoin.Side))
	{
		FFieldTrenchJoinTarget Candidate;
		Candidate.Side = SideJoin;
		if (GetCanLinkTo(DragPath, Candidate))
		{
			return Candidate;
		}
	}
	return FFieldTrenchJoinTarget();
}

bool UFieldTrenchPlacementComponent::GetCanLinkTo(
	const TArray<FVector2D>& DragPath,
	const FFieldTrenchJoinTarget& EndJoin)
{
	TArray<FVector2D> LinkPath = DragPath;
	FFieldTrenchPlanOptions Options;
	StartPathOnJoin(LinkPath, Options, M_StartJoin, false);
	EndPathOnJoin(LinkPath, Options, EndJoin);
	if (not Options.StartPort.IsSet() || not Options.EndPort.IsSet())
	{
		return false;
	}
	SetPreviewJoins(M_StartJoin, EndJoin);
	return not PlanBuildableTrench(LinkPath, Options).IsEmpty();
}

TArray<FFieldTrenchSideJoin> UFieldTrenchPlacementComponent::GetJoinsAlongSide(const FFieldTrenchSideJoin& SideJoin) const
{
	using namespace FieldTrenchPlacementLinkPrivate;
	TArray<FFieldTrenchSideJoin> Joins = {SideJoin};
	const ARTSFieldTrench* JoinedTrench = SideJoin.JoinedTrench.Get();
	const TOptional<FFieldTrenchOpenPort> StartPort = M_StartJoin.GetPort();
	if (not IsValid(JoinedTrench) || not SideJoin.IsSet() || not StartPort.IsSet())
	{
		return Joins;
	}
	// Square to the way out, which is right on a bend as well.
	const FVector2D OutOfTrench = SideJoin.Plan.OutOfTrench;
	const FVector2D AlongTrench(-OutOfTrench.Y, OutOfTrench.X);
	TArray<float> SlidesCm;
	if (const TOptional<float> InFront = GetSlideInFrontOf(StartPort.GetValue(), SideJoin.Plan, AlongTrench))
	{
		SlidesCm.Add(InFront.GetValue());
	}
	for (float SlideCm = SlideStepCm; SlideCm <= MaximumSlideCm; SlideCm += SlideStepCm)
	{
		SlidesCm.Append({SlideCm, -SlideCm});
	}
	const FVector2D BranchHeading = GetDirection(SideJoin.Plan.BranchPort.Yaw) * HeadingCm;
	for (const float SlideCm : SlidesCm)
	{
		AddJoinAt(*JoinedTrench, SideJoin.Plan.Centre + AlongTrench * SlideCm, BranchHeading, Joins);
	}
	// Then a branch that goes another way, in the place of the first.
	for (const float Along : {0.0f, LeaningAlong, -LeaningAlong})
	{
		AddJoinAt(*JoinedTrench, SideJoin.Plan.Centre,
		          (OutOfTrench + AlongTrench * Along).GetSafeNormal() * HeadingCm, Joins);
	}
	return Joins;
}

void UFieldTrenchPlacementComponent::AddJoinAt(
	const ARTSFieldTrench& JoinedTrench,
	const FVector2D& Centre,
	const FVector2D& BranchHeading,
	TArray<FFieldTrenchSideJoin>& InOutJoins) const
{
	using namespace FieldTrenchPlacementLinkPrivate;
	FFieldTrenchSideJoin Join = JoinedTrench.FindSideJoin(
		Centre, Centre + BranchHeading, SlideStepCm, GetSideJoinsBefore(M_StartJoin.Side));
	const bool bIsKnown = InOutJoins.ContainsByPredicate([&Join](const FFieldTrenchSideJoin& Known)
	{
		return Known.Plan.BranchPort.Location.Equals(Join.Plan.BranchPort.Location, SameJunctionCm);
	});
	if (Join.IsSet() && not bIsKnown)
	{
		InOutJoins.Add(MoveTemp(Join));
	}
}

void UFieldTrenchPlacementComponent::EndPathOnJoin(
	TArray<FVector2D>& InOutPlanPath,
	FFieldTrenchPlanOptions& InOutOptions,
	const FFieldTrenchJoinTarget& EndJoin) const
{
	const TOptional<FFieldTrenchOpenPort> EndPort = EndJoin.GetPort();
	if (not EndPort.IsSet())
	{
		return;
	}
	InOutOptions.EndPort = EndPort;
	while (InOutPlanPath.Num() > 1 &&
		FVector2D::Distance(InOutPlanPath.Last(), EndPort->Location) <= AnchorReleaseRadius)
	{
		InOutPlanPath.Pop();
	}
	// The host of a match finds the join again from this point.
	InOutPlanPath.Add(EndPort->Location);
}

void UFieldTrenchPlacementComponent::SetPreviewJoins(
	const FFieldTrenchJoinTarget& PlanJoin,
	const FFieldTrenchJoinTarget& EndJoin) const
{
	M_PreviewTrench->SetStartAnchor(PlanJoin.Anchor);
	M_PreviewTrench->SetStartSideJoin(PlanJoin.Side);
	M_PreviewTrench->SetEndAnchor(EndJoin.Anchor);
	M_PreviewTrench->SetEndSideJoin(EndJoin.Side);
}
