// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailLoopPlanner.h"

#include "ShieldRailPaths.h"

namespace ShieldRailLoopPlannerPrivate
{
	constexpr double SameNode = 5.0;
	// Track keeps this far from the platforms of its own group; an ordinary side is much further out.
	constexpr double OwnPlatformClearance = 100.0;
	// Taken off free ground next to something that blocks.
	constexpr double FreePartMargin = 60.0;
	constexpr double ShortestPart = 800.0;
	constexpr double SmallestLaidPart = 25.0;
	constexpr double SmallestCornerAngle = 0.05;
	constexpr double EndTolerance = 1.0;
	constexpr double HeightStep = 200.0;
	constexpr double HeightTolerance = 0.01;
	// How much longer a loop may get by a detour; past that it is better to leave the side out.
	constexpr double LargestExtraLength = 2500.0;
	constexpr double LargestExtraShare = 0.5;

	/** @return The parts of a side between the failures. */
	TArray<FVector2D> GetPartsBetween(TArray<FShieldRailFailure> Failures, const double Length)
	{
		Failures.StableSort([](const FShieldRailFailure& Left, const FShieldRailFailure& Right)
		{
			return Left.StartDistance < Right.StartDistance;
		});
		TArray<FVector2D> Parts;
		double FreeFrom = 0.0;
		for (const FShieldRailFailure& Failure : Failures)
		{
			if (Failure.StartDistance - FreePartMargin > FreeFrom)
			{
				Parts.Add(FVector2D(FreeFrom, Failure.StartDistance - FreePartMargin));
			}
			FreeFrom = FMath::Max(FreeFrom, Failure.EndDistance + FreePartMargin);
		}
		if (FreeFrom < Length)
		{
			Parts.Add(FVector2D(FreeFrom, Length));
		}
		return Parts;
	}
}

FShieldRailLoopPlanner::FShieldRailLoopPlanner(
	const TArray<FShieldRailRegion>& Group, const FShieldRailTerrain& Terrain,
	const TArray<FShieldRailObstacle>& BlockedAreas, const FShieldRailNetwork& Network)
	: M_Group(Group)
	, M_Terrain(Terrain)
	, M_BlockedAreas(BlockedAreas)
	, M_Network(Network)
{
	M_Clearances.Add(BlockedAreas, ShieldRailDetour::Clearance);
	for (const FShieldRailRegion& Region : Group)
	{
		M_Clearances.Add({Region.GetOutline()}, ShieldRailDetour::Clearance);
	}
}

bool FShieldRailLoopPlanner::FSide::GetReachesNode(const int32 End) const
{
	if (not Kept.IsSet())
	{
		return false;
	}
	return End == 0
		       ? Kept.GetValue().X < ShieldRailLoopPlannerPrivate::EndTolerance
		       : Kept.GetValue().Y > Length - ShieldRailLoopPlannerPrivate::EndTolerance;
}

int32 FShieldRailLoopPlanner::FindOrAddNode(const FVector2D& Location)
{
	const int32 Known = M_Nodes.IndexOfByPredicate([&Location](const FVector2D& Node)
	{
		return FVector2D::Distance(Node, Location) < ShieldRailLoopPlannerPrivate::SameNode;
	});
	return Known == INDEX_NONE ? M_Nodes.Add(Location) : Known;
}

/** @return The side ends at a node: X the side, Y which end. */
TArray<FIntPoint> FShieldRailLoopPlanner::GetEndsAtNode(const int32 NodeIndex) const
{
	TArray<FIntPoint> Ends;
	for (int32 SideIndex = 0; SideIndex < M_Sides.Num(); ++SideIndex)
	{
		for (int32 End = 0; End < 2; ++End)
		{
			if (M_Sides[SideIndex].Nodes[End] == NodeIndex)
			{
				Ends.Add(FIntPoint(SideIndex, End));
			}
		}
	}
	return Ends;
}

double FShieldRailLoopPlanner::GetOutwardYaw(const FIntPoint& End) const
{
	const FSide& Side = M_Sides[End.X];
	return End.Y == 0 ? Side.Curve.GetYawAt(0.0) : Side.Curve.GetYawAt(Side.Length) + UE_DOUBLE_PI;
}

bool FShieldRailLoopPlanner::GetIsCorner(const int32 NodeIndex) const
{
	const TArray<FIntPoint> Ends = GetEndsAtNode(NodeIndex);
	if (Ends.Num() != 2)
	{
		return false;
	}
	const double Turn = ShieldRailMath::WrapAngle(GetOutwardYaw(Ends[0]) - GetOutwardYaw(Ends[1]) - UE_DOUBLE_PI);
	return FMath::Abs(Turn) > ShieldRailLoopPlannerPrivate::SmallestCornerAngle;
}

bool FShieldRailLoopPlanner::GetIsHeld(const int32 SideIndex, const int32 End) const
{
	return GetEndsAtNode(M_Sides[SideIndex].Nodes[End]).ContainsByPredicate([this, SideIndex](const FIntPoint& Other)
	{
		return Other.X != SideIndex && M_Sides[Other.X].GetReachesNode(Other.Y);
	});
}

void FShieldRailLoopPlanner::CollectSides()
{
	for (const FShieldRailOutlineSide& OutlineSide : ShieldRailLoopOutline::GetSides(M_Group))
	{
		FSide Side;
		Side.Curve = OutlineSide.Curve;
		Side.RegionIds = OutlineSide.RegionIds;
		Side.Length = Side.Curve.GetLength();
		Side.Nodes[0] = FindOrAddNode(Side.Curve.GetPoint(0.0));
		Side.Nodes[1] = FindOrAddNode(Side.Curve.GetPoint(Side.Length));
		M_Sides.Add(MoveTemp(Side));
	}
}

void FShieldRailLoopPlanner::SetEndRooms()
{
	for (FSide& Side : M_Sides)
	{
		for (int32 End = 0; End < 2; ++End)
		{
			const bool bIsCorner = GetIsCorner(Side.Nodes[End]);
			const bool bHasBends = bIsCorner || GetEndsAtNode(Side.Nodes[End]).Num() > 2;
			Side.CornerRooms[End] = bIsCorner ? ShieldRailKit::SmallestRadius : 0.0;
			Side.LockedLengths[End] = bHasBends ? ShieldRailDetour::JunctionLock : 0.0;
		}
	}
}

bool FShieldRailLoopPlanner::GetIsBendBlocked(const int32 NodeIndex) const
{
	const TArray<FIntPoint> Ends = GetEndsAtNode(NodeIndex);
	const double FirstYaw = GetOutwardYaw(Ends[0]);
	const double SecondYaw = GetOutwardYaw(Ends[1]);
	const FVector2D& Corner = M_Nodes[NodeIndex];
	FShieldRailCurve Bend;
	const bool bHasBend = FShieldRailCurve::MakeBiarc(
		Corner + ShieldRailMath::GetDirection(FirstYaw) * ShieldRailKit::SmallestRadius, FirstYaw + UE_DOUBLE_PI,
		Corner + ShieldRailMath::GetDirection(SecondYaw) * ShieldRailKit::SmallestRadius, SecondYaw, Bend);
	TArray<FShieldRailFailure> Failures;
	if (bHasBend)
	{
		ShieldRailPaths::FindBlockedParts(Bend, M_BlockedAreas, ShieldRailKit::BedHalfWidthAtGround, Failures);
	}
	return not Failures.IsEmpty();
}

/** Replaces a blocked corner by a way round what stands there, from some way along one side to some way along the other. */
bool FShieldRailLoopPlanner::GoRoundAtCorner(const int32 NodeIndex)
{
	constexpr double Cuts[] = {ShieldRailKit::SmallestRadius, 1800.0, 2600.0, 3600.0};
	const TArray<FIntPoint> Ends = GetEndsAtNode(NodeIndex);
	if (Ends[0].X == Ends[1].X)
	{
		return false;
	}
	for (const double Cut : Cuts)
	{
		FShieldRailCurve Rests[2];
		FVector2D Points[2];
		double Yaws[2];
		bool bHasRoom = true;
		for (int32 Index = 0; Index < 2; ++Index)
		{
			const FSide& Side = M_Sides[Ends[Index].X];
			const bool bIsAtStart = Ends[Index].Y == 0;
			bHasRoom &= Side.Length - Cut >= Side.LockedLengths[1 - Ends[Index].Y] + ShieldRailLoopPlannerPrivate::SmallestLaidPart;
			if (not bHasRoom)
			{
				return false;
			}
			const double Distance = bIsAtStart ? Cut : Side.Length - Cut;
			Rests[Index] = bIsAtStart ? Side.Curve.GetPart(Cut, Side.Length) : Side.Curve.GetPart(0.0, Distance);
			Points[Index] = Side.Curve.GetPoint(Distance);
			// Towards the corner on the first side, away from it on the second.
			Yaws[Index] = Side.Curve.GetYawAt(Distance) + ((Index == 0) == bIsAtStart ? UE_DOUBLE_PI : 0.0);
		}
		FSide Bypass;
		const double LargestLength = 2.0 * Cut * (1.0 + ShieldRailLoopPlannerPrivate::LargestExtraShare) +
			ShieldRailLoopPlannerPrivate::LargestExtraLength;
		if (not ShieldRailDetour::FindWay(
			M_Clearances, Points[0], {Yaws[0]}, Points[1], {Yaws[1]}, LargestLength, Bypass.Curve))
		{
			continue;
		}
		Bypass.Length = Bypass.Curve.GetLength();
		for (int32 Index = 0; Index < 2; ++Index)
		{
			FSide& Side = M_Sides[Ends[Index].X];
			Side.Curve = Rests[Index];
			Side.Length = Side.Curve.GetLength();
			Side.Nodes[Ends[Index].Y] = FindOrAddNode(Points[Index]);
			Bypass.Nodes[Index] = Side.Nodes[Ends[Index].Y];
			for (const int32 RegionId : Side.RegionIds)
			{
				Bypass.RegionIds.AddUnique(RegionId);
			}
		}
		Bypass.RegionIds.Sort();
		M_Sides.Add(MoveTemp(Bypass));
		SetEndRooms();
		return true;
	}
	return false;
}

void FShieldRailLoopPlanner::GoRoundAtCorners()
{
	const int32 NodeCount = M_Nodes.Num();
	for (int32 NodeIndex = 0; NodeIndex < NodeCount; ++NodeIndex)
	{
		if (GetIsCorner(NodeIndex) && GetIsBendBlocked(NodeIndex))
		{
			GoRoundAtCorner(NodeIndex);
		}
	}
}

bool FShieldRailLoopPlanner::FindWayAlongSide(const FSide& Side, FShieldRailCurve& OutCurve) const
{
	OutCurve = Side.Curve;
	TArray<FShieldRailFailure> Failures;
	ShieldRailPaths::FindBlockedParts(Side.Curve, M_BlockedAreas, ShieldRailKit::BedHalfWidthAtGround, Failures);
	// Of the last metres up to a corner only the bend is laid, and that is looked at with the corner.
	Failures.RemoveAll([&Side](const FShieldRailFailure& Failure)
	{
		return Failure.EndDistance <= Side.CornerRooms[0] || Failure.StartDistance >= Side.Length - Side.CornerRooms[1];
	});
	if (Failures.IsEmpty())
	{
		return true;
	}
	FShieldRailDetourRules Rules;
	Rules.StartLocked = Side.LockedLengths[0];
	Rules.EndLocked = Side.LockedLengths[1];
	Rules.LargestExtraLength = ShieldRailLoopPlannerPrivate::LargestExtraLength;
	Rules.LargestExtraShare = ShieldRailLoopPlannerPrivate::LargestExtraShare;
	const bool bIsEndBlocked = Failures.ContainsByPredicate([&Side, &Rules](const FShieldRailFailure& Failure)
	{
		return Failure.StartDistance < Rules.StartLocked || Failure.EndDistance > Side.Length - Rules.EndLocked;
	});
	double FreeLength = 0.0;
	return not bIsEndBlocked && Side.Length > Rules.StartLocked + Rules.EndLocked &&
		ShieldRailDetour::GoRound(M_Clearances, Rules, OutCurve, FreeLength);
}

FVector2D FShieldRailLoopPlanner::GetOutward(const int32 SideIndex) const
{
	const FSide& Side = M_Sides[SideIndex];
	const FShieldRailRegion* Region = M_Group.FindByPredicate([&Side](const FShieldRailRegion& Member)
	{
		return Member.Id == Side.RegionIds[0];
	});
	const FVector2D Right = ShieldRailMath::GetRight(Side.Curve.GetYawAt(0.0));
	const FVector2D FromRegion = Side.Curve.GetPoint(Side.Length * 0.5) -
		(Region == nullptr ? FVector2D::ZeroVector : Region->Centre);
	return FVector2D::DotProduct(Right, FromRegion) < 0.0 ? -Right : Right;
}

/** @return The sides that go straight on from a side, that one included; between two of them the line may bend aside. */
TArray<int32> FShieldRailLoopPlanner::GetStraightRun(const int32 SideIndex) const
{
	constexpr double SmallestAngle = ShieldRailLoopPlannerPrivate::SmallestCornerAngle;
	TArray<int32> Run = {SideIndex};
	for (int32 RunIndex = 0; RunIndex < Run.Num(); ++RunIndex)
	{
		const FSide& Side = M_Sides[Run[RunIndex]];
		for (int32 End = 0; End < 2; ++End)
		{
			const double Yaw = GetOutwardYaw(FIntPoint(Run[RunIndex], End));
			for (const FIntPoint& Other : GetEndsAtNode(Side.Nodes[End]))
			{
				const double Turn = ShieldRailMath::WrapAngle(GetOutwardYaw(Other) - Yaw - UE_DOUBLE_PI);
				if (FMath::Abs(Turn) < SmallestAngle)
				{
					Run.AddUnique(Other.X);
				}
			}
		}
	}
	return Run;
}

/** Moves a run sideways; the sides that it meets at its nodes get longer or shorter. @return Whether they can. */
bool FShieldRailLoopPlanner::PushOut(const TArray<int32>& Run, const FVector2D& Offset)
{
	constexpr double SmallestCosine = 0.9999;
	constexpr double ShortestSide = 2.0 * ShieldRailDetour::JunctionLock;
	TSet<int32> Nodes;
	for (const int32 SideIndex : Run)
	{
		Nodes.Add(M_Sides[SideIndex].Nodes[0]);
		Nodes.Add(M_Sides[SideIndex].Nodes[1]);
	}
	const FVector2D Direction = Offset.GetSafeNormal();
	for (const int32 NodeIndex : Nodes)
	{
		M_Nodes[NodeIndex] += Offset;
	}
	for (int32 SideIndex = 0; SideIndex < M_Sides.Num(); ++SideIndex)
	{
		FSide& Side = M_Sides[SideIndex];
		if (not Nodes.Contains(Side.Nodes[0]) && not Nodes.Contains(Side.Nodes[1]))
		{
			continue;
		}
		const FVector2D Before = ShieldRailMath::GetDirection(Side.Curve.GetYawAt(0.0));
		const FVector2D From = M_Nodes[Side.Nodes[0]];
		const FVector2D To = M_Nodes[Side.Nodes[1]];
		const double Length = FVector2D::Distance(From, To);
		const bool bIsInRun = Run.Contains(SideIndex);
		const bool bIsSquare = FMath::Abs(FVector2D::DotProduct(Before, Direction)) > SmallestCosine;
		const bool bIsStraight = Side.Curve.Segments.Num() == 1 && not Side.Curve.Segments[0].GetIsBend();
		const bool bIsTurnedRound = FVector2D::DotProduct(To - From, Before) <= 0.0;
		if (bIsInRun)
		{
			for (FShieldRailSegment& Segment : Side.Curve.Segments)
			{
				Segment.Start += Offset;
			}
			continue;
		}
		if (not bIsStraight || bIsTurnedRound || not bIsSquare ||
			Length < FMath::Min(Side.Length, ShortestSide) - ShieldRailLoopPlannerPrivate::EndTolerance)
		{
			return false;
		}
		Side.Curve = FShieldRailCurve::MakeStraight(From, To);
		Side.Length = Length;
	}
	return true;
}

/** @return Whether a run can be laid where it was moved to, with its corners and clear of all other sides. */
bool FShieldRailLoopPlanner::GetIsPushedRunFree(const TArray<int32>& Run, const bool bMayBend) const
{
	constexpr double SampleStep = 300.0;
	for (const int32 SideIndex : Run)
	{
		const FSide& Side = M_Sides[SideIndex];
		FShieldRailCurve Way = Side.Curve;
		if (bMayBend && not FindWayAlongSide(Side, Way))
		{
			return false;
		}
		if (not M_Clearances.GetIsCurveFree(Way))
		{
			return false;
		}
		for (int32 End = 0; End < 2; ++End)
		{
			if (GetIsCorner(Side.Nodes[End]) && GetIsBendBlocked(Side.Nodes[End]))
			{
				return false;
			}
		}
		const double Length = Way.GetLength();
		const int32 StepCount = FMath::Max(1, FMath::CeilToInt32(Length / SampleStep));
		for (int32 OtherIndex = 0; OtherIndex < M_Sides.Num(); ++OtherIndex)
		{
			const FSide& Other = M_Sides[OtherIndex];
			const bool bDoTouch = Other.Nodes[0] == Side.Nodes[0] || Other.Nodes[0] == Side.Nodes[1] ||
				Other.Nodes[1] == Side.Nodes[0] || Other.Nodes[1] == Side.Nodes[1];
			for (int32 StepIndex = 0; StepIndex <= StepCount && not bDoTouch && not Run.Contains(OtherIndex); ++StepIndex)
			{
				if (Other.Curve.GetGapTo(Way.GetPoint(Length * StepIndex / StepCount)) <
					ShieldRailRules::SmallestTrackSpacing)
				{
					return false;
				}
			}
		}
	}
	return true;
}

/** Lays sides further out that have no room to bend: between two corners there is little of it. */
void FShieldRailLoopPlanner::PushOutBlockedRuns()
{
	constexpr double Step = 150.0;
	constexpr int32 StepCount = 9;
	// Looking for bends takes longer, so that is tried at fewer lines.
	constexpr int32 BendStride = 3;
	const int32 SideCount = M_Sides.Num();
	for (int32 SideIndex = 0; SideIndex < SideCount; ++SideIndex)
	{
		FShieldRailCurve Way;
		if (FindWayAlongSide(M_Sides[SideIndex], Way))
		{
			continue;
		}
		const TArray<int32> Run = GetStraightRun(SideIndex);
		const FVector2D Outward = GetOutward(SideIndex);
		const TArray<FSide> OldSides = M_Sides;
		const TArray<FVector2D> OldNodes = M_Nodes;
		// First without bends, then the nearest line on which bends help.
		for (int32 Try = 0; Try < StepCount + StepCount / BendStride; ++Try)
		{
			const bool bMayBend = Try >= StepCount;
			const int32 StepsOut = bMayBend ? (Try - StepCount + 1) * BendStride : Try + 1;
			if (PushOut(Run, Outward * Step * StepsOut) && GetIsPushedRunFree(Run, bMayBend))
			{
				break;
			}
			M_Sides = OldSides;
			M_Nodes = OldNodes;
		}
	}
}

/** Bends the sides themselves; one that cannot get round everything stays as it was. */
void FShieldRailLoopPlanner::GoRoundAlongSides()
{
	for (FSide& Side : M_Sides)
	{
		FShieldRailCurve Way;
		if (FindWayAlongSide(Side, Way))
		{
			Side.Curve = MoveTemp(Way);
			Side.Length = Side.Curve.GetLength();
		}
	}
}

void FShieldRailLoopPlanner::FindFreeParts()
{
	TArray<FShieldRailObstacle> OwnPlatforms;
	for (const FShieldRailRegion& Region : M_Group)
	{
		OwnPlatforms.Add(Region.GetOutline());
	}
	for (FSide& Side : M_Sides)
	{
		TArray<FShieldRailFailure> Failures;
		ShieldRailPaths::FindBlockedParts(
			Side.Curve, M_BlockedAreas, ShieldRailKit::BedHalfWidthAtGround, Failures);
		ShieldRailPaths::FindBlockedParts(
			Side.Curve, OwnPlatforms, ShieldRailLoopPlannerPrivate::OwnPlatformClearance, Failures);
		ShieldRailPaths::SetHeights(M_Terrain, TOptional<double>(), TOptional<double>(), Side.Curve, Failures);
		Side.Problem = Failures.IsEmpty() ? EShieldRailRefusal::None : Failures[0].Reason;
		Side.FreeParts = ShieldRailLoopPlannerPrivate::GetPartsBetween(Failures, Side.Length);
	}
}

void FShieldRailLoopPlanner::CheckCorners()
{
	for (int32 NodeIndex = 0; NodeIndex < M_Nodes.Num(); ++NodeIndex)
	{
		if (not GetIsCorner(NodeIndex))
		{
			continue;
		}
		const bool bIsBlocked = GetIsBendBlocked(NodeIndex);
		for (const FIntPoint& End : GetEndsAtNode(NodeIndex))
		{
			M_Sides[End.X].bIsCornerBlocked[End.Y] = bIsBlocked;
		}
	}
}

void FShieldRailLoopPlanner::KeepWholeSides()
{
	constexpr double Tolerance = ShieldRailLoopPlannerPrivate::EndTolerance;
	for (FSide& Side : M_Sides)
	{
		// The last metres up to a corner are never laid, the bend is.
		const bool bIsWhole = Side.FreeParts.ContainsByPredicate([&Side](const FVector2D& Part)
		{
			return Part.X <= Side.CornerRooms[0] + Tolerance && Part.Y >= Side.Length - Side.CornerRooms[1] - Tolerance;
		});
		if (bIsWhole)
		{
			Side.Kept = FVector2D(0.0, Side.Length);
		}
	}
	// Two sides cannot both be kept without the bend between them; the shorter one goes.
	for (int32 NodeIndex = 0; NodeIndex < M_Nodes.Num(); ++NodeIndex)
	{
		const TArray<FIntPoint> Ends = GetEndsAtNode(NodeIndex);
		if (Ends.Num() != 2 || not M_Sides[Ends[0].X].bIsCornerBlocked[Ends[0].Y] ||
			not M_Sides[Ends[0].X].Kept.IsSet() || not M_Sides[Ends[1].X].Kept.IsSet())
		{
			continue;
		}
		FSide& Shorter = M_Sides[Ends[1].X].Length < M_Sides[Ends[0].X].Length - ShieldRailLoopPlannerPrivate::EndTolerance
			                 ? M_Sides[Ends[1].X]
			                 : M_Sides[Ends[0].X];
		Shorter.Kept.Reset();
		Shorter.Problem = EShieldRailRefusal::Blocked;
	}
}

bool FShieldRailLoopPlanner::KeepAttachedPart(const int32 SideIndex)
{
	using namespace ShieldRailLoopPlannerPrivate;
	FSide& Side = M_Sides[SideIndex];
	const bool bCanHoldStart = not Side.bIsCornerBlocked[0] && GetIsHeld(SideIndex, 0);
	const bool bCanHoldEnd = not Side.bIsCornerBlocked[1] && GetIsHeld(SideIndex, 1);
	const double StartRoom = Side.CornerRooms[0];
	const double EndRoom = Side.CornerRooms[1];
	double LongestLength = 0.0;
	for (const FVector2D& Part : Side.FreeParts)
	{
		const bool bIsStartHeld = bCanHoldStart && Part.X <= StartRoom + EndTolerance;
		const bool bIsEndHeld = bCanHoldEnd && Part.Y >= Side.Length - EndRoom - EndTolerance;
		if (not bIsStartHeld && not bIsEndHeld)
		{
			continue;
		}
		const double From = bIsStartHeld ? 0.0 : FMath::Max(Part.X, StartRoom);
		const double To = bIsEndHeld ? Side.Length : FMath::Min(Part.Y, Side.Length - EndRoom);
		const double Needed = ShortestPart + (bIsStartHeld ? StartRoom : 0.0) + (bIsEndHeld ? EndRoom : 0.0);
		if (To - From >= Needed && To - From > LongestLength + EndTolerance)
		{
			LongestLength = To - From;
			Side.Kept = FVector2D(From, To);
		}
	}
	return Side.Kept.IsSet();
}

void FShieldRailLoopPlanner::KeepAttachedParts()
{
	// A part that is kept can hold the next one.
	bool bHasChanged = true;
	while (bHasChanged)
	{
		bHasChanged = false;
		for (int32 SideIndex = 0; SideIndex < M_Sides.Num(); ++SideIndex)
		{
			if (not M_Sides[SideIndex].Kept.IsSet() && KeepAttachedPart(SideIndex))
			{
				bHasChanged = true;
			}
		}
	}
}

/** @return Per side the number of the connected piece of track it is in. */
TArray<int32> FShieldRailLoopPlanner::GetSideGroups() const
{
	TArray<int32> SideGroups;
	for (int32 SideIndex = 0; SideIndex < M_Sides.Num(); ++SideIndex)
	{
		SideGroups.Add(SideIndex);
	}
	for (int32 NodeIndex = 0; NodeIndex < M_Nodes.Num(); ++NodeIndex)
	{
		TArray<FIntPoint> Ends = GetEndsAtNode(NodeIndex);
		Ends.RemoveAll([this](const FIntPoint& End) { return not M_Sides[End.X].GetReachesNode(End.Y); });
		for (int32 EndIndex = 1; EndIndex < Ends.Num(); ++EndIndex)
		{
			const int32 First = SideGroups[Ends[0].X];
			const int32 Second = SideGroups[Ends[EndIndex].X];
			for (int32& SideGroup : SideGroups)
			{
				SideGroup = SideGroup == FMath::Max(First, Second) ? FMath::Min(First, Second) : SideGroup;
			}
		}
	}
	return SideGroups;
}

/** @return Whether every region along a loose piece of track has another side. */
bool FShieldRailLoopPlanner::GetCanGroupGo(const TArray<int32>& SideGroups, const int32 GroupId) const
{
	const auto GetHasOtherSide = [this, &SideGroups, GroupId](const int32 RegionId)
	{
		for (int32 SideIndex = 0; SideIndex < M_Sides.Num(); ++SideIndex)
		{
			if (M_Sides[SideIndex].Kept.IsSet() && SideGroups[SideIndex] != GroupId &&
				M_Sides[SideIndex].RegionIds.Contains(RegionId))
			{
				return true;
			}
		}
		return false;
	};
	for (int32 SideIndex = 0; SideIndex < M_Sides.Num(); ++SideIndex)
	{
		if (not M_Sides[SideIndex].Kept.IsSet() || SideGroups[SideIndex] != GroupId)
		{
			continue;
		}
		for (const int32 RegionId : M_Sides[SideIndex].RegionIds)
		{
			if (not GetHasOtherSide(RegionId))
			{
				return false;
			}
		}
	}
	return true;
}

void FShieldRailLoopPlanner::DropLooseParts()
{
	const TArray<int32> SideGroups = GetSideGroups();
	TArray<TPair<double, int32>> GroupLengths;
	for (int32 GroupId = 0; GroupId < M_Sides.Num(); ++GroupId)
	{
		double Length = 0.0;
		for (int32 SideIndex = 0; SideIndex < M_Sides.Num(); ++SideIndex)
		{
			const FSide& Side = M_Sides[SideIndex];
			if (SideGroups[SideIndex] == GroupId && Side.Kept.IsSet())
			{
				Length += Side.Kept.GetValue().Y - Side.Kept.GetValue().X;
			}
		}
		if (Length > 0.0)
		{
			GroupLengths.Add(TPair<double, int32>(Length, GroupId));
		}
	}
	GroupLengths.StableSort([](const TPair<double, int32>& Left, const TPair<double, int32>& Right)
	{
		return Left.Key != Right.Key ? Left.Key < Right.Key : Left.Value > Right.Value;
	});
	// The longest piece always stays.
	for (int32 LengthIndex = 0; LengthIndex + 1 < GroupLengths.Num(); ++LengthIndex)
	{
		const int32 GroupId = GroupLengths[LengthIndex].Value;
		if (not GetCanGroupGo(SideGroups, GroupId))
		{
			continue;
		}
		for (int32 SideIndex = 0; SideIndex < M_Sides.Num(); ++SideIndex)
		{
			FSide& Side = M_Sides[SideIndex];
			if (SideGroups[SideIndex] == GroupId && Side.Kept.IsSet())
			{
				Side.Kept.Reset();
				Side.Problem = Side.Problem == EShieldRailRefusal::None ? EShieldRailRefusal::NotConnected : Side.Problem;
			}
		}
	}
}

void FShieldRailLoopPlanner::AddSpurs()
{
	using namespace ShieldRailLoopPlannerPrivate;
	for (const FShieldRailRegion& Region : M_Group)
	{
		const bool bHasSide = M_Sides.ContainsByPredicate([&Region](const FSide& Side)
		{
			return Side.Kept.IsSet() && Side.RegionIds.Contains(Region.Id);
		});
		if (bHasSide)
		{
			continue;
		}
		FSide* LongestSide = nullptr;
		FVector2D Longest(0.0, 0.0);
		for (FSide& Side : M_Sides)
		{
			if (not Side.RegionIds.Contains(Region.Id))
			{
				continue;
			}
			for (const FVector2D& Part : Side.FreeParts)
			{
				const FVector2D Spur(FMath::Max(Part.X, Side.CornerRooms[0]),
				                     FMath::Min(Part.Y, Side.Length - Side.CornerRooms[1]));
				if (Spur.Y - Spur.X >= ShortestPart && Spur.Y - Spur.X > Longest.Y - Longest.X + EndTolerance)
				{
					LongestSide = &Side;
					Longest = Spur;
				}
			}
		}
		if (LongestSide != nullptr)
		{
			LongestSide->Kept = Longest;
		}
	}
}

/** Takes off the ends that were meant for a bend to a side that is not there. */
void FShieldRailLoopPlanner::TrimOpenCorners()
{
	for (int32 SideIndex = 0; SideIndex < M_Sides.Num(); ++SideIndex)
	{
		FSide& Side = M_Sides[SideIndex];
		if (not Side.Kept.IsSet())
		{
			continue;
		}
		FVector2D Part = Side.Kept.GetValue();
		if (Side.GetReachesNode(0) && not GetIsHeld(SideIndex, 0))
		{
			Part.X = Side.CornerRooms[0];
		}
		if (Side.GetReachesNode(1) && not GetIsHeld(SideIndex, 1))
		{
			Part.Y = Side.Length - Side.CornerRooms[1];
		}
		Side.Kept = Part;
		if (Part.Y - Part.X <= ShieldRailLoopPlannerPrivate::SmallestLaidPart)
		{
			Side.Kept.Reset();
			Side.Problem = Side.Problem == EShieldRailRefusal::None ? EShieldRailRefusal::Blocked : Side.Problem;
		}
	}
}

TOptional<double> FShieldRailLoopPlanner::GetNetworkHeight(const FVector2D& Location) const
{
	for (const FShieldRailStretch& Stretch : M_Network.GetStretches())
	{
		double Gap = 0.0;
		const double Distance = Stretch.Curve.GetNearestDistance(Location, Gap);
		if (Gap < ShieldRailRules::SamePointTolerance)
		{
			return Stretch.Curve.GetHeight(Distance);
		}
	}
	return TOptional<double>();
}

/** Finds a height for every node that all sides at it can reach without getting too steep. */
void FShieldRailLoopPlanner::SetHeights()
{
	using namespace ShieldRailLoopPlannerPrivate;
	const double Slope = FMath::Tan(FMath::DegreesToRadians(ShieldRailKit::SteepestDegrees));
	TArray<bool> bIsFixed;
	for (const FVector2D& Node : M_Nodes)
	{
		const TOptional<double> Fixed = GetNetworkHeight(Node);
		bIsFixed.Add(Fixed.IsSet());
		M_NodeHeights.Add(Fixed.IsSet() ? Fixed.GetValue() : M_Terrain.GetGroundHeight(Node));
	}
	for (FSide& Side : M_Sides)
	{
		const FVector2D Part = Side.Kept.Get(FVector2D::ZeroVector);
		const double Length = Part.Y - Part.X;
		const int32 StepCount = FMath::Max(1, FMath::CeilToInt32(Length / HeightStep));
		Side.GroundNeeds[0] = TNumericLimits<double>::Lowest();
		Side.GroundNeeds[1] = TNumericLimits<double>::Lowest();
		for (int32 StepIndex = 0; StepIndex <= StepCount && Side.Kept.IsSet(); ++StepIndex)
		{
			const double Distance = Length * StepIndex / StepCount;
			const double Ground = M_Terrain.GetGroundHeight(Side.Curve.GetPoint(Part.X + Distance));
			Side.GroundNeeds[0] = FMath::Max(Side.GroundNeeds[0], Ground - Slope * Distance);
			Side.GroundNeeds[1] = FMath::Max(Side.GroundNeeds[1], Ground - Slope * (Length - Distance));
		}
	}
	bool bHasChanged = true;
	for (int32 Round = 0; Round <= M_Nodes.Num() && bHasChanged; ++Round)
	{
		bHasChanged = false;
		for (const FSide& Side : M_Sides)
		{
			for (int32 End = 0; End < 2; ++End)
			{
				if (not Side.GetReachesNode(End) || bIsFixed[Side.Nodes[End]])
				{
					continue;
				}
				const double Rise = Slope * (Side.Kept.GetValue().Y - Side.Kept.GetValue().X);
				const double FromOther = Side.GetReachesNode(1 - End)
					                         ? M_NodeHeights[Side.Nodes[1 - End]] - Rise
					                         : Side.GroundNeeds[End];
				const double Wanted = FMath::Max(Side.GroundNeeds[End], FromOther);
				double& Height = M_NodeHeights[Side.Nodes[End]];
				bHasChanged |= Wanted > Height + HeightTolerance;
				Height = FMath::Max(Height, Wanted);
			}
		}
	}
}

void FShieldRailLoopPlanner::LayKeptParts()
{
	for (FSide& Side : M_Sides)
	{
		if (not Side.Kept.IsSet())
		{
			continue;
		}
		const FVector2D Part = Side.Kept.GetValue();
		TOptional<double> EndHeights[2];
		for (int32 End = 0; End < 2; ++End)
		{
			if (Side.GetReachesNode(End))
			{
				EndHeights[End] = M_NodeHeights[Side.Nodes[End]];
			}
		}
		FShieldRailCurve Laid = Side.Curve.GetPart(Part.X, Part.Y);
		TArray<FShieldRailFailure> Failures;
		ShieldRailPaths::SetHeights(M_Terrain, EndHeights[0], EndHeights[1], Laid, Failures);
		if (Failures.IsEmpty())
		{
			Side.Curve = Laid;
			continue;
		}
		Side.Kept.Reset();
		Side.Problem = EShieldRailRefusal::TooSteep;
	}
}

TArray<FShieldRailPlannedSide> FShieldRailLoopPlanner::MakePlan()
{
	CollectSides();
	SetEndRooms();
	GoRoundAtCorners();
	PushOutBlockedRuns();
	GoRoundAlongSides();
	FindFreeParts();
	CheckCorners();
	KeepWholeSides();
	KeepAttachedParts();
	DropLooseParts();
	AddSpurs();
	TrimOpenCorners();
	SetHeights();
	LayKeptParts();
	TArray<FShieldRailPlannedSide> Plan;
	for (const FSide& Side : M_Sides)
	{
		FShieldRailPlannedSide Planned;
		Planned.Curve = Side.Curve;
		Planned.RegionIds = Side.RegionIds;
		Planned.bIsKept = Side.Kept.IsSet();
		if (not Planned.bIsKept)
		{
			Planned.DropReason =
				Side.Problem == EShieldRailRefusal::None ? EShieldRailRefusal::Blocked : Side.Problem;
		}
		Plan.Add(MoveTemp(Planned));
	}
	return Plan;
}
