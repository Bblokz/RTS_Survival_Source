// Copyright (C) Bas Blokzijl - All rights reserved.

// The part of UFieldTrenchPlacementComponent that lets one drag go straight through a trench of the player.

#include "FieldTrenchPlacementComponent.h"

#include "EngineUtils.h"
#include "RTS_Survival/Buildings/FieldTrench/RTSFieldTrench.h"
#include "RTS_Survival/Game/Players/RTSPlayerStates.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

/** @brief Where a drag goes over the middle of a trench. */
struct FFieldTrenchPathCrossing
{
	ARTSFieldTrench* Trench = nullptr;
	FVector2D Location = FVector2D::ZeroVector;
	// Square to the trench, to the side the drag comes from.
	FVector2D OutOfTrench = FVector2D::ZeroVector;
	// The first point of the drag behind the trench.
	int32 PathIndex = INDEX_NONE;
	// How far along that stretch of the drag.
	double AlongStretch = 0.0;
};

namespace FieldTrenchPlacementCrossingPrivate
{
	// The Cross may lie this far along the trench from where the drag went over it.
	constexpr float MaximumSlideCm = 300.0f;
	constexpr float SlideStepCm = 50.0f;
	// Far enough out of the trench to ask for a branch that leaves square to it: only those can become a Cross.
	constexpr float SquareHeadingCm = 500.0f;
	// The far side is opened in the junction the near side just got.
	constexpr float SameJunctionCm = 1.0f;
	// A drag that goes back over the crossed trench this near to the crossing takes it back; further along it is a loop.
	constexpr float UndoReachCm = 800.0f;
	// The mouse has to be this far across the middle of the trench to take the crossing back.
	constexpr float UndoDepthCm = 100.0f;
	// A drag that starts this near to the trench does not cross it: there is no trench on that side worth laying.
	constexpr float ShortestWayToCrossingCm = 400.0f;
	// Shorter than this a trench behind the crossing is not worth it: a straight and its cap.
	constexpr float ShortestNextLegCm = 250.0f;
	// A place that had no room is not tried again.
	constexpr float SamePlaceCm = 50.0f;

	// Where two stretches meet, as a part of the first; unset when they do not.
	TOptional<double> GetMeetingPoint(const FVector2D& FromA, const FVector2D& ToA, const FVector2D& FromB, const FVector2D& ToB)
	{
		const FVector2D AlongA = ToA - FromA;
		const FVector2D AlongB = ToB - FromB;
		const double Cross = FVector2D::CrossProduct(AlongA, AlongB);
		if (FMath::IsNearlyZero(Cross))
		{
			return {};
		}
		const double PartOfA = FVector2D::CrossProduct(FromB - FromA, AlongB) / Cross;
		const double PartOfB = FVector2D::CrossProduct(FromB - FromA, AlongA) / Cross;
		const bool bMeets = PartOfA >= 0.0 && PartOfA < 1.0 && PartOfB >= 0.0 && PartOfB <= 1.0;
		return bMeets ? PartOfA : TOptional<double>();
	}

	void AddCrossingsOfStretch(ARTSFieldTrench& Trench, const FFieldTrenchSegment& Middle, const TArray<FVector2D>& Path,
	                           TArray<FFieldTrenchPathCrossing>& OutCrossings)
	{
		const FVector2D AlongTrench = (Middle.End - Middle.Start).GetSafeNormal();
		for (int32 PathIndex = 1; PathIndex < Path.Num(); ++PathIndex)
		{
			const FVector2D& From = Path[PathIndex - 1];
			const FVector2D& To = Path[PathIndex];
			const TOptional<double> Along = GetMeetingPoint(From, To, Middle.Start, Middle.End);
			if (not Along.IsSet())
			{
				continue;
			}
			const FVector2D Square(-AlongTrench.Y, AlongTrench.X);
			FFieldTrenchPathCrossing& Crossing = OutCrossings.AddDefaulted_GetRef();
			Crossing.Trench = &Trench;
			Crossing.Location = FMath::Lerp(From, To, Along.GetValue());
			Crossing.OutOfTrench = FVector2D::DotProduct(From - To, Square) >= 0.0 ? Square : -Square;
			Crossing.PathIndex = PathIndex;
			Crossing.AlongStretch = Along.GetValue();
		}
	}

	bool GetIsSquareTee(const FFieldTrenchSideJoin& Join)
	{
		const FFieldTrenchPiecePlacement* Junction = Join.Plan.GetJunction();
		return Join.IsSet() && Junction != nullptr &&
			(Junction->Piece == EFieldTrenchPiece::Tee || Junction->Piece == EFieldTrenchPiece::Tee_Compact);
	}

	// Whether the far side makes the near side's Tee a Cross that goes straight on; in a corner it would turn.
	bool GetGoesStraightOn(const FFieldTrenchSideJoin& NearSide, const FFieldTrenchSideJoin& FarSide)
	{
		constexpr double StraightOnDot = -0.99;
		const FFieldTrenchPiecePlacement* Junction = FarSide.Plan.GetJunction();
		return FarSide.IsSet() && Junction != nullptr &&
			(Junction->Piece == EFieldTrenchPiece::Cross || Junction->Piece == EFieldTrenchPiece::Cross_Compact) &&
			FVector2D::DotProduct(NearSide.Plan.OutOfTrench, FarSide.Plan.OutOfTrench) <= StraightOnDot;
	}

	// Finds the same join again in the trench as it is now; unset when it is no longer possible.
	FFieldTrenchSideJoin FindAgain(const FFieldTrenchSideJoin& Join, const TArray<FFieldTrenchSideJoin>& EarlierJoins)
	{
		const ARTSFieldTrench* JoinedTrench = Join.JoinedTrench.Get();
		return IsValid(JoinedTrench)
			? JoinedTrench->FindSideJoinAtBranchPort(Join.Plan.BranchPort.Location, EarlierJoins)
			: FFieldTrenchSideJoin();
	}
}

TArray<FFieldTrenchPathCrossing> UFieldTrenchPlacementComponent::FindCrossings(const TArray<FVector2D>& Path) const
{
	using namespace FieldTrenchPlacementCrossingPrivate;
	TArray<FFieldTrenchPathCrossing> Crossings;
	const UWorld* World = GetWorld();
	if (not IsValid(World) || Path.Num() < 2)
	{
		return Crossings;
	}
	const FBox2D PathBox(Path);
	const int32 LocalPlayer = FRTSPlayerStates::GetLocalPlayer(this);
	for (TActorIterator<ARTSFieldTrench> Trench(World); Trench; ++Trench)
	{
		// The ghosts have no owner.
		if (Trench->GetOwningPlayer() != LocalPlayer)
		{
			continue;
		}
		TArray<FFieldTrenchSegment> Middles;
		for (const FFieldTrenchPieceRuntime& Piece : Trench->GetPieces())
		{
			FieldTrenchLayout::AppendCentreline(Piece.Placement, Middles);
		}
		for (const FFieldTrenchSegment& Middle : Middles)
		{
			if (PathBox.Intersect(FBox2D(TArray<FVector2D>{Middle.Start, Middle.End})))
			{
				AddCrossingsOfStretch(**Trench, Middle, Path, Crossings);
			}
		}
	}
	Crossings.Sort([](const FFieldTrenchPathCrossing& First, const FFieldTrenchPathCrossing& Second)
	{
		return First.PathIndex != Second.PathIndex
			? First.PathIndex < Second.PathIndex
			: First.AlongStretch < Second.AlongStretch;
	});
	return Crossings;
}

bool UFieldTrenchPlacementComponent::TryCrossTrench(TArray<FVector2D>& InOutPlanPath)
{
	using namespace FieldTrenchPlacementCrossingPrivate;
	if (not IsValid(M_PreviewTrench))
	{
		return false;
	}
	const FVector2D Cursor = InOutPlanPath.Last();
	for (const FFieldTrenchPathCrossing& Crossing : FindCrossings(InOutPlanPath))
	{
		// Nearer to the trench the drag still ends at its near side, see SideJoinReleaseRadius.
		const bool bIsPastTrench =
			FVector2D::DotProduct(Crossing.Location - Cursor, Crossing.OutOfTrench) > SideJoinReleaseRadius;
		// Dragged over the trench it starts at, the start changes sides instead, see UpdateStartJoin.
		const bool bIsWhereDragStarts = (M_StartJoin.Side.JoinedTrench.Get() == Crossing.Trench &&
			FVector2D::Distance(Crossing.Location, M_ClickedJunctionCentre) <= AnchorReleaseRadius) ||
			FVector2D::Distance(Crossing.Location, InOutPlanPath[0]) < ShortestWayToCrossingCm;
		const bool bIsBlocked = M_BlockedCrossings.ContainsByPredicate([&Crossing](const FVector2D& Blocked)
		{
			return FVector2D::Distance(Blocked, Crossing.Location) <= SamePlaceCm;
		});
		if (not bIsPastTrench || bIsWhereDragStarts || bIsBlocked)
		{
			continue;
		}
#if RTS_WITH_MAP_TESTS
		const double StartSeconds = FPlatformTime::Seconds();
#endif
		const bool bHasCrossed = TryCrossTrenchAt(Crossing, InOutPlanPath);
#if RTS_WITH_MAP_TESTS
		M_SlowestCrossingSeconds = FMath::Max(M_SlowestCrossingSeconds, FPlatformTime::Seconds() - StartSeconds);
#endif
		if (bHasCrossed)
		{
			return true;
		}
		M_BlockedCrossings.Add(Crossing.Location);
	}
	return false;
}

bool UFieldTrenchPlacementComponent::TryCrossTrenchAt(
	const FFieldTrenchPathCrossing& Crossing,
	TArray<FVector2D>& InOutPlanPath)
{
	using namespace FieldTrenchPlacementCrossingPrivate;
	TArray<FVector2D> LegPath(InOutPlanPath.GetData(), Crossing.PathIndex);
	LegPath.Add(Crossing.Location);
	const FVector2D AlongTrench(-Crossing.OutOfTrench.Y, Crossing.OutOfTrench.X);
	TArray<float> SlidesCm = {0.0f};
	for (float SlideCm = SlideStepCm; SlideCm <= MaximumSlideCm; SlideCm += SlideStepCm)
	{
		SlidesCm.Append({SlideCm, -SlideCm});
	}
	const TArray<FFieldTrenchSideJoin> JoinsBefore = GetSideJoinsBefore(M_StartJoin.Side);
	TArray<FVector2D> TriedPorts;
	for (const float SlideCm : SlidesCm)
	{
		const FVector2D Wanted = Crossing.Location + AlongTrench * SlideCm;
		const FFieldTrenchSideJoin NearSide = Crossing.Trench->FindSideJoin(
			Wanted, Wanted + Crossing.OutOfTrench * SquareHeadingCm, SlideStepCm, JoinsBefore);
		if (not GetIsSquareTee(NearSide) || TriedPorts.ContainsByPredicate([&NearSide](const FVector2D& Tried)
		{
			return Tried.Equals(NearSide.Plan.BranchPort.Location, SameJunctionCm);
		}))
		{
			continue;
		}
		TriedPorts.Add(NearSide.Plan.BranchPort.Location);
		TArray<FFieldTrenchSideJoin> JoinsWithNearSide = JoinsBefore;
		JoinsWithNearSide.Add(NearSide);
		const FFieldTrenchSideJoin FarSide = Crossing.Trench->FindSideJoin(
			NearSide.Plan.Centre, NearSide.Plan.Centre - NearSide.Plan.OutOfTrench * SquareHeadingCm, SameJunctionCm,
			JoinsWithNearSide);
		if (GetGoesStraightOn(NearSide, FarSide) && TryEndLegOn(LegPath, NearSide))
		{
			StartNextLeg(NearSide, FarSide, Crossing.PathIndex, InOutPlanPath);
			return true;
		}
	}
	// The preview trench was used to try the plans, so what it shows now has to be laid again.
	M_LastPlanPath.Reset();
	return false;
}

bool UFieldTrenchPlacementComponent::TryEndLegOn(const TArray<FVector2D>& LegPath, const FFieldTrenchSideJoin& NearSide)
{
	FFieldTrenchJoinTarget NearTarget;
	NearTarget.Side = NearSide;
	const bool bIsLink = M_StartJoin.IsSet();
	if (bIsLink && not GetCanLinkTo(LegPath, NearTarget))
	{
		return false;
	}
	// As in UpdateDrawing: with a free start the trench is planned from the crossing back to the first click.
	M_LastPlanPath.Reset();
	ShowPlan(LegPath, bIsLink ? M_StartJoin : NearTarget, bIsLink ? NearTarget : FFieldTrenchJoinTarget(), not bIsLink);
	const float LengthLeftCm = GetLengthLeftCm() - FieldTrenchLayout::GetTotalLengthCm(M_PlannedPieces);
	return not M_PlannedPieces.IsEmpty() && LengthLeftCm >= FieldTrenchPlacementCrossingPrivate::ShortestNextLegCm;
}

void UFieldTrenchPlacementComponent::StartNextLeg(
	const FFieldTrenchSideJoin& NearSide,
	const FFieldTrenchSideJoin& FarSide,
	const int32 FirstPointAfter,
	TArray<FVector2D>& InOutPlanPath)
{
	FFieldTrenchCrossingLeg& Leg = M_CrossingLegs.AddDefaulted_GetRef();
	Leg.Preview = M_PreviewTrench;
	Leg.PlanPath = MoveTemp(M_LastPlanPath);
	Leg.Pieces = MoveTemp(M_PlannedPieces);
	Leg.PlanJoin = M_LastPlanJoin;
	Leg.EndJoin = M_LastPlanEndJoin;
	Leg.CrossingCentre = NearSide.Plan.Centre;
	Leg.OutOfTrench = NearSide.Plan.OutOfTrench;
	Leg.CrossedTrench = NearSide.JoinedTrench;
	Leg.DragPath = TArray<FVector2D>(InOutPlanPath.GetData(), FirstPointAfter);
	Leg.StartJoin = M_StartJoin;
	Leg.ClickedJunctionCentre = M_ClickedJunctionCentre;
	Leg.StartHeight = M_StartHeight;
	Leg.bStartsOnAnchor = M_StartJoin.Anchor.IsSet();
	// The Cross of the next part is shown in the place of the Tee this part ends on.
	if (M_StartJoin.Side.IsSet())
	{
		Leg.JunctionPreview = M_JunctionPreview;
	}
	else
	{
		DestroyJunctionPreview(M_JunctionPreview);
	}
	M_JunctionPreview = nullptr;
	DestroyJunctionPreview(M_EndJunctionPreview);

	const FVector2D Cursor = InOutPlanPath.Last();
	M_DragPath = {FarSide.Plan.BranchPort.Location};
	bool bHasLeftCrossing = false;
	for (int32 PathIndex = FirstPointAfter; PathIndex < InOutPlanPath.Num(); ++PathIndex)
	{
		// What was drawn over the junction itself would turn the trench back into it.
		bHasLeftCrossing |= FVector2D::Distance(InOutPlanPath[PathIndex], FarSide.Plan.Centre) >= AnchorReleaseRadius;
		if (bHasLeftCrossing)
		{
			M_DragPath.Add(InOutPlanPath[PathIndex]);
		}
	}
	InOutPlanPath = M_DragPath;
	if (not InOutPlanPath.Last().Equals(Cursor))
	{
		InOutPlanPath.Add(Cursor);
	}
	M_StartJoin.Reset();
	M_StartJoin.Side = FarSide;
	M_ClickedJunctionCentre = FarSide.Plan.Centre;
	M_StartHeight = FarSide.Height;
	M_EndJoin.Reset();
	M_LastPlanPath.Reset();
	M_PlannedPieces.Reset();
	M_LastPlanJoin.Reset();
	M_LastPlanEndJoin.Reset();
	M_LinkSearch = FFieldTrenchLinkSearch();
	M_BlockedCrossings.Reset();
	M_PreviewTrench = nullptr;
	EnsurePreviewTrench(FVector(FarSide.Plan.BranchPort.Location, FarSide.Height));
}

void UFieldTrenchPlacementComponent::UndoCrossings(const FVector2D& Cursor)
{
	using namespace FieldTrenchPlacementCrossingPrivate;
	while (not M_CrossingLegs.IsEmpty())
	{
		const FFieldTrenchCrossingLeg& Leg = M_CrossingLegs.Last();
		const bool bIsOnNearSide =
			FVector2D::DotProduct(Cursor - Leg.CrossingCentre, Leg.OutOfTrench) >= UndoDepthCm;
		if (not bIsOnNearSide)
		{
			return;
		}
		TArray<FVector2D> Path = M_DragPath;
		Path.Add(Cursor);
		const bool bWentBackOver = FindCrossings(Path).ContainsByPredicate([&Leg](const FFieldTrenchPathCrossing& Crossing)
		{
			return Crossing.Trench == Leg.CrossedTrench.Get() &&
				FVector2D::Distance(Crossing.Location, Leg.CrossingCentre) <= UndoReachCm;
		});
		if (not bWentBackOver)
		{
			return;
		}
		UndoLastCrossing();
	}
}

void UFieldTrenchPlacementComponent::UndoLastCrossing()
{
	if (M_CrossingLegs.IsEmpty())
	{
		return;
	}
	const FFieldTrenchCrossingLeg Leg = M_CrossingLegs.Pop();
	if (IsValid(M_PreviewTrench))
	{
		M_PreviewTrench->Destroy();
	}
	DestroyJunctionPreview(M_JunctionPreview);
	DestroyJunctionPreview(M_EndJunctionPreview);
	M_PreviewTrench = Leg.Preview.Get();
	M_JunctionPreview = Leg.JunctionPreview.Get();
	M_DragPath = Leg.DragPath;
	M_StartJoin = Leg.StartJoin;
	M_ClickedJunctionCentre = Leg.ClickedJunctionCentre;
	M_StartHeight = Leg.StartHeight;
	M_EndJoin.Reset();
	M_LastPlanPath.Reset();
	M_LastPlanJoin.Reset();
	M_LastPlanEndJoin.Reset();
	M_PlannedPieces.Reset();
	M_LinkSearch = FFieldTrenchLinkSearch();
	M_BlockedCrossings.Reset();
	EnsurePreviewTrench(FVector(M_DragPath[0], M_StartHeight));
}

void UFieldTrenchPlacementComponent::RefreshCrossings()
{
	using namespace FieldTrenchPlacementCrossingPrivate;
	TArray<FFieldTrenchSideJoin> EarlierJoins;
	for (int32 LegIndex = 0; LegIndex < M_CrossingLegs.Num(); ++LegIndex)
	{
		if (TryRefreshLeg(M_CrossingLegs[LegIndex], EarlierJoins))
		{
			continue;
		}
		while (M_CrossingLegs.Num() > LegIndex)
		{
			UndoLastCrossing();
		}
		return;
	}
	if (M_CrossingLegs.IsEmpty())
	{
		return;
	}
	M_StartJoin.Side = FindAgain(M_StartJoin.Side, EarlierJoins);
	if (not M_StartJoin.Side.IsSet())
	{
		UndoLastCrossing();
	}
}

bool UFieldTrenchPlacementComponent::TryRefreshLeg(
	FFieldTrenchCrossingLeg& Leg,
	TArray<FFieldTrenchSideJoin>& InOutEarlierJoins)
{
	using namespace FieldTrenchPlacementCrossingPrivate;
	if (not Leg.Preview.IsValid() || (Leg.bStartsOnAnchor && not GetIsAnchorFree(Leg.StartJoin.Anchor)))
	{
		return false;
	}
	for (FFieldTrenchJoinTarget* Join : {&Leg.PlanJoin, &Leg.EndJoin})
	{
		if (Join->Side.Plan.GetJunction() == nullptr)
		{
			continue;
		}
		Join->Side = FindAgain(Join->Side, InOutEarlierJoins);
		if (not Join->Side.IsSet())
		{
			return false;
		}
		InOutEarlierJoins.Add(Join->Side);
	}
	return true;
}

void UFieldTrenchPlacementComponent::DropCrossingLegs()
{
	for (const FFieldTrenchCrossingLeg& Leg : M_CrossingLegs)
	{
		for (const TWeakObjectPtr<ARTSFieldTrench>& Ghost : {Leg.Preview, Leg.JunctionPreview})
		{
			if (ARTSFieldTrench* GhostTrench = Ghost.Get())
			{
				GhostTrench->Destroy();
			}
		}
	}
	M_CrossingLegs.Reset();
	M_BlockedCrossings.Reset();
}

TArray<FFieldTrenchSideJoin> UFieldTrenchPlacementComponent::GetSideJoinsBefore(const FFieldTrenchSideJoin& OtherJoin) const
{
	TArray<FFieldTrenchSideJoin> Joins;
	for (const FFieldTrenchCrossingLeg& Leg : M_CrossingLegs)
	{
		Joins.Append({Leg.PlanJoin.Side, Leg.EndJoin.Side});
	}
	Joins.Add(OtherJoin);
	return Joins;
}

bool UFieldTrenchPlacementComponent::GetIsAnchorOfLeg(const FFieldTrenchAnchorHandle& Anchor) const
{
	return Anchor.IsSet() && M_CrossingLegs.ContainsByPredicate([&Anchor](const FFieldTrenchCrossingLeg& Leg)
	{
		return Leg.StartJoin.Anchor == Anchor;
	});
}

float UFieldTrenchPlacementComponent::GetLengthLeftCm() const
{
	float LengthLeftCm = MaximumTrenchLength;
	for (const FFieldTrenchCrossingLeg& Leg : M_CrossingLegs)
	{
		LengthLeftCm -= FieldTrenchLayout::GetTotalLengthCm(Leg.Pieces);
	}
	return LengthLeftCm;
}
