// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailLoopOutline.h"

#include "Containers/StaticArray.h"

namespace ShieldRailLoopOutlinePrivate
{
	constexpr double Radius = ShieldRailKit::SmallestRadius;
	// Platforms that face each other touch when the gap between them is in this range.
	constexpr double SmallestGap = -50.0;
	constexpr double LargestGap = 1150.0;
	// Up to this gap it is one floor of concrete.
	constexpr double LargestPlateGap = 50.0;
	constexpr double SmallestSharedLength = 300.0;
	constexpr double YawToleranceInQuarterTurns = 0.01;
	// A loop needs room for two bends on each side.
	constexpr double SmallestCell = 2.0 * Radius + 50.0;
	// Sides that differ less than this are put in line.
	constexpr double AlignDistance = 60.0;
	constexpr double SameLine = 1.0;
	constexpr double StepMargin = 10.0;
	constexpr int32 NoOwner = INDEX_NONE;

	/** @brief A rectangle in the group's own frame; the sides are low X, low Y, high X, high Y. */
	struct FRect
	{
		double Sides[4] = {0.0, 0.0, 0.0, 0.0};
	};

	FRect GetRectInFrame(const FShieldRailRegion& Region, const FShieldRailRegion& Frame)
	{
		const double FrameYaw = FMath::DegreesToRadians(Frame.YawDegrees);
		const FVector2D Offset = Region.Centre - Frame.Centre;
		const FVector2D Centre(FVector2D::DotProduct(Offset, ShieldRailMath::GetDirection(FrameYaw)),
		                       FVector2D::DotProduct(Offset, ShieldRailMath::GetRight(FrameYaw)));
		const int32 QuarterTurns = FMath::RoundToInt32((Region.YawDegrees - Frame.YawDegrees) / 90.0);
		const FVector2D Half = QuarterTurns % 2 == 0
			                       ? Region.HalfExtent
			                       : FVector2D(Region.HalfExtent.Y, Region.HalfExtent.X);
		return {{Centre.X - Half.X, Centre.Y - Half.Y, Centre.X + Half.X, Centre.Y + Half.Y}};
	}

	/** @return The axis along which two platforms face each other, or none when they do not touch. */
	int32 GetTouchingAxis(const FRect& First, const FRect& Second, const double WidestGap = LargestGap)
	{
		const double Gaps[2] = {
			FMath::Max(First.Sides[0] - Second.Sides[2], Second.Sides[0] - First.Sides[2]),
			FMath::Max(First.Sides[1] - Second.Sides[3], Second.Sides[1] - First.Sides[3])
		};
		const int32 Axis = Gaps[0] > Gaps[1] ? 0 : 1;
		const bool bDoTouch = Gaps[Axis] >= SmallestGap && Gaps[Axis] <= WidestGap &&
			Gaps[1 - Axis] < -SmallestSharedLength;
		return bDoTouch ? Axis : INDEX_NONE;
	}

	bool GetDoTouch(const FShieldRailRegion& First, const FShieldRailRegion& Second, const double WidestGap)
	{
		const double QuarterTurns = (First.YawDegrees - Second.YawDegrees) / 90.0;
		if (FMath::Abs(QuarterTurns - FMath::RoundToDouble(QuarterTurns)) > YawToleranceInQuarterTurns)
		{
			return false;
		}
		return GetTouchingAxis(GetRectInFrame(First, Second), GetRectInFrame(Second, Second), WidestGap) != INDEX_NONE;
	}

	/** Puts the shared side of each touching pair halfway between their platforms. */
	void ShareSides(const TArray<FRect>& Platforms, TArray<TStaticArray<TOptional<double>, 4>>& OutShared)
	{
		for (int32 Index = 0; Index < Platforms.Num(); ++Index)
		{
			for (int32 OtherIndex = 0; OtherIndex < Index; ++OtherIndex)
			{
				const int32 Axis = GetTouchingAxis(Platforms[Index], Platforms[OtherIndex]);
				if (Axis == INDEX_NONE)
				{
					continue;
				}
				const bool bIsHigher = Platforms[Index].Sides[Axis] > Platforms[OtherIndex].Sides[Axis];
				const int32 High = bIsHigher ? Index : OtherIndex;
				const int32 Low = bIsHigher ? OtherIndex : Index;
				const double Middle = (Platforms[High].Sides[Axis] + Platforms[Low].Sides[Axis + 2]) * 0.5;
				TOptional<double>& HighSide = OutShared[High][Axis];
				TOptional<double>& LowSide = OutShared[Low][Axis + 2];
				const double Shared = LowSide.Get(HighSide.Get(Middle));
				HighSide = HighSide.Get(Shared);
				LowSide = LowSide.Get(Shared);
			}
		}
	}

	/** Lines up sides of touching platforms that differ too little for a step in the track. */
	void AlignSides(const TArray<FRect>& Platforms, TArray<FRect>& InOutCells)
	{
		for (int32 Index = 0; Index < Platforms.Num(); ++Index)
		{
			for (int32 OtherIndex = 0; OtherIndex < Index; ++OtherIndex)
			{
				if (GetTouchingAxis(Platforms[Index], Platforms[OtherIndex]) == INDEX_NONE)
				{
					continue;
				}
				for (int32 Side = 0; Side < 4; ++Side)
				{
					const double Difference = InOutCells[Index].Sides[Side] - InOutCells[OtherIndex].Sides[Side];
					if (FMath::Abs(Difference) <= AlignDistance)
					{
						InOutCells[Index].Sides[Side] = InOutCells[OtherIndex].Sides[Side];
					}
				}
			}
		}
	}

	/** @return Per platform the rectangle its track runs round. */
	TArray<FRect> GetCells(const TArray<FRect>& Platforms)
	{
		TArray<TStaticArray<TOptional<double>, 4>> Shared;
		Shared.SetNum(Platforms.Num());
		ShareSides(Platforms, Shared);
		TArray<FRect> Cells;
		for (int32 Index = 0; Index < Platforms.Num(); ++Index)
		{
			FRect Cell;
			for (int32 Axis = 0; Axis < 2; ++Axis)
			{
				const bool bIsLowShared = Shared[Index][Axis].IsSet();
				const bool bIsHighShared = Shared[Index][Axis + 2].IsSet();
				double Low = Shared[Index][Axis].Get(Platforms[Index].Sides[Axis] - ShieldRailKit::PlatformOffset);
				double High = Shared[Index][Axis + 2].Get(Platforms[Index].Sides[Axis + 2] + ShieldRailKit::PlatformOffset);
				const double Missing = FMath::Max(0.0, SmallestCell - (High - Low));
				if (bIsLowShared != bIsHighShared)
				{
					High += bIsLowShared ? Missing : 0.0;
					Low -= bIsHighShared ? Missing : 0.0;
				}
				else if (not bIsLowShared)
				{
					Low -= Missing * 0.5;
					High += Missing * 0.5;
				}
				Cell.Sides[Axis] = Low;
				Cell.Sides[Axis + 2] = High;
			}
			Cells.Add(Cell);
		}
		AlignSides(Platforms, Cells);
		return Cells;
	}

	/** @brief The plane cut up along all sides of the cells, with the owner of each field. */
	struct FFieldGrid
	{
		TArray<double> Lines[2];
		TArray<int32> Owners;

		explicit FFieldGrid(const TArray<FRect>& Cells);
		int32 GetFieldCount(const int32 Axis) const { return Lines[Axis].Num() - 1; }
		int32 GetOwner(int32 X, int32 Y) const;

	private:
		void FillNarrowGaps(int32 Axis);
		int32& AtAlong(int32 Axis, int32 Along, int32 Across);
	};

	FFieldGrid::FFieldGrid(const TArray<FRect>& Cells)
	{
		for (int32 Axis = 0; Axis < 2; ++Axis)
		{
			TArray<double> Values;
			for (const FRect& Cell : Cells)
			{
				Values.Add(Cell.Sides[Axis]);
				Values.Add(Cell.Sides[Axis + 2]);
			}
			Values.Sort();
			for (const double Value : Values)
			{
				if (Lines[Axis].IsEmpty() || Value - Lines[Axis].Last() > SameLine)
				{
					Lines[Axis].Add(Value);
				}
			}
		}
		for (int32 X = 0; X < GetFieldCount(0); ++X)
		{
			for (int32 Y = 0; Y < GetFieldCount(1); ++Y)
			{
				const FVector2D Middle((Lines[0][X] + Lines[0][X + 1]) * 0.5, (Lines[1][Y] + Lines[1][Y + 1]) * 0.5);
				Owners.Add(Cells.IndexOfByPredicate([&Middle](const FRect& Cell)
				{
					return Cell.Sides[0] < Middle.X && Middle.X < Cell.Sides[2] &&
						Cell.Sides[1] < Middle.Y && Middle.Y < Cell.Sides[3];
				}));
			}
		}
		FillNarrowGaps(0);
		FillNarrowGaps(1);
	}

	int32 FFieldGrid::GetOwner(const int32 X, const int32 Y) const
	{
		const bool bIsInside = X >= 0 && Y >= 0 && X < GetFieldCount(0) && Y < GetFieldCount(1);
		return bIsInside ? Owners[X * GetFieldCount(1) + Y] : NoOwner;
	}

	int32& FFieldGrid::AtAlong(const int32 Axis, const int32 Along, const int32 Across)
	{
		return Axis == 0 ? Owners[Along * GetFieldCount(1) + Across] : Owners[Across * GetFieldCount(1) + Along];
	}

	/** Gives a gap too narrow for two bends to the newer platform beside it, so that one track runs through it. */
	void FFieldGrid::FillNarrowGaps(const int32 Axis)
	{
		for (int32 Across = 0; Across < GetFieldCount(1 - Axis); ++Across)
		{
			int32 GapStart = INDEX_NONE;
			for (int32 Along = 0; Along < GetFieldCount(Axis); ++Along)
			{
				if (AtAlong(Axis, Along, Across) == NoOwner)
				{
					GapStart = GapStart == INDEX_NONE ? Along : GapStart;
					continue;
				}
				const bool bIsNarrow = GapStart > 0 && Lines[Axis][Along] - Lines[Axis][GapStart] < 2.0 * Radius;
				if (bIsNarrow)
				{
					const int32 Newer = FMath::Max(
						AtAlong(Axis, GapStart - 1, Across), AtAlong(Axis, Along, Across));
					for (int32 Filled = GapStart; Filled < Along; ++Filled)
					{
						AtAlong(Axis, Filled, Across) = Newer;
					}
				}
				GapStart = INDEX_NONE;
			}
		}
	}

	/** @brief A straight between two corners or T-joints of the outline. */
	struct FStraightSide
	{
		int32 StartNode = INDEX_NONE;
		int32 EndNode = INDEX_NONE;
		TArray<int32> Owners;
		// Set where an S-bend takes over before the node.
		TOptional<FVector2D> CutStart;
		TOptional<FVector2D> CutEnd;

		int32 GetOtherNode(const int32 Node) const { return StartNode == Node ? EndNode : StartNode; }
	};

	struct FOutline
	{
		TArray<FVector2D> Nodes;
		TArray<FStraightSide> Sides;

		TArray<int32> GetSidesAt(const int32 Node) const
		{
			TArray<int32> Found;
			for (int32 SideIndex = 0; SideIndex < Sides.Num(); ++SideIndex)
			{
				if (Sides[SideIndex].StartNode == Node || Sides[SideIndex].EndNode == Node)
				{
					Found.Add(SideIndex);
				}
			}
			return Found;
		}

		FVector2D GetDirectionFrom(const int32 SideIndex, const int32 Node) const
		{
			return (Nodes[Sides[SideIndex].GetOtherNode(Node)] - Nodes[Node]).GetSafeNormal();
		}
	};

	/** @brief Follows the borders between fields with different owners from corner to corner. */
	struct FOutlineTracer
	{
		explicit FOutlineTracer(const FFieldGrid& InGrid);
		FOutline Trace();

	private:
		struct FStep
		{
			FIntPoint To = FIntPoint::ZeroValue;
			int32 Owners[2] = {NoOwner, NoOwner};
		};

		const FFieldGrid& Grid;
		TMap<FIntPoint, TArray<FStep>> Steps;
		TArray<FIntPoint> Points;

		void AddBorder(const FIntPoint& From, const FIntPoint& To, int32 FirstOwner, int32 SecondOwner);
		bool GetIsNode(const FIntPoint& Point) const;
		static bool GetComesFirst(const FIntPoint& Left, const FIntPoint& Right);
	};

	FOutlineTracer::FOutlineTracer(const FFieldGrid& InGrid)
		: Grid(InGrid)
	{
		for (int32 X = 0; X <= Grid.GetFieldCount(0); ++X)
		{
			for (int32 Y = 0; Y <= Grid.GetFieldCount(1); ++Y)
			{
				if (X < Grid.GetFieldCount(0))
				{
					AddBorder({X, Y}, {X + 1, Y}, Grid.GetOwner(X, Y - 1), Grid.GetOwner(X, Y));
				}
				if (Y < Grid.GetFieldCount(1))
				{
					AddBorder({X, Y}, {X, Y + 1}, Grid.GetOwner(X - 1, Y), Grid.GetOwner(X, Y));
				}
			}
		}
		Steps.GetKeys(Points);
		Points.Sort(&FOutlineTracer::GetComesFirst);
		for (const FIntPoint& Point : Points)
		{
			Steps[Point].Sort([](const FStep& Left, const FStep& Right) { return GetComesFirst(Left.To, Right.To); });
		}
	}

	bool FOutlineTracer::GetComesFirst(const FIntPoint& Left, const FIntPoint& Right)
	{
		return Left.X != Right.X ? Left.X < Right.X : Left.Y < Right.Y;
	}

	void FOutlineTracer::AddBorder(
		const FIntPoint& From, const FIntPoint& To, const int32 FirstOwner, const int32 SecondOwner)
	{
		if (FirstOwner == SecondOwner)
		{
			return;
		}
		FStep Step;
		Step.Owners[0] = FirstOwner;
		Step.Owners[1] = SecondOwner;
		Step.To = To;
		Steps.FindOrAdd(From).Add(Step);
		Step.To = From;
		Steps.FindOrAdd(To).Add(Step);
	}

	bool FOutlineTracer::GetIsNode(const FIntPoint& Point) const
	{
		const TArray<FStep>& PointSteps = Steps[Point];
		if (PointSteps.Num() != 2)
		{
			return true;
		}
		const FIntPoint& First = PointSteps[0].To;
		const FIntPoint& Second = PointSteps[1].To;
		return First.X != Second.X && First.Y != Second.Y;
	}

	FOutline FOutlineTracer::Trace()
	{
		FOutline Outline;
		TMap<FIntPoint, int32> NodeByPoint;
		for (const FIntPoint& Point : Points)
		{
			if (GetIsNode(Point))
			{
				NodeByPoint.Add(Point, Outline.Nodes.Add(FVector2D(Grid.Lines[0][Point.X], Grid.Lines[1][Point.Y])));
			}
		}
		for (const FIntPoint& Point : Points)
		{
			if (not NodeByPoint.Contains(Point))
			{
				continue;
			}
			for (const FStep& FirstStep : Steps[Point])
			{
				FStraightSide Side;
				FIntPoint Previous = Point;
				FStep Step = FirstStep;
				for (;;)
				{
					for (const int32 Owner : Step.Owners)
					{
						if (Owner != NoOwner)
						{
							Side.Owners.AddUnique(Owner);
						}
					}
					if (NodeByPoint.Contains(Step.To))
					{
						break;
					}
					const TArray<FStep>& NextSteps = Steps[Step.To];
					const FIntPoint Current = Step.To;
					Step = NextSteps[0].To == Previous ? NextSteps[1] : NextSteps[0];
					Previous = Current;
				}
				Side.StartNode = NodeByPoint[Point];
				Side.EndNode = NodeByPoint[Step.To];
				Side.Owners.Sort();
				// Each side is met from both of its ends.
				if (Side.StartNode < Side.EndNode)
				{
					Outline.Sides.Add(MoveTemp(Side));
				}
			}
		}
		return Outline;
	}

	/** @brief Replaces steps in the outline that are too short for two bends. */
	struct FStepSmoother
	{
		explicit FStepSmoother(TArray<FRect>& InOutCells)
			: Cells(InOutCells)
		{
		}

		FOutline Outline;
		// The S-bends, with the owners of the side they belong to.
		TArray<FShieldRailCurve> Bends;
		TArray<TArray<int32>> BendOwners;

		void Smooth();

	private:
		TArray<FRect>& Cells;

		/** @return Whether a cell was changed, so that the outline has to be made again. */
		bool SmoothStep(int32 StepIndex);
		bool GetIsHandledAt(int32 StepIndex, int32 InnerNode, int32 OuterNode, bool& bOutCellsChanged);
		bool MoveLowerSideOut(const FStraightSide& Lower, const FVector2D& Inner, const FVector2D& Outer);
	};

	void FStepSmoother::Smooth()
	{
		const int32 LargestRoundCount = 4 * Cells.Num() + 2;
		for (int32 Round = 0; Round < LargestRoundCount; ++Round)
		{
			const FFieldGrid Grid(Cells);
			Outline = FOutlineTracer(Grid).Trace();
			Bends.Reset();
			BendOwners.Reset();
			bool bHaveCellsChanged = false;
			for (int32 SideIndex = 0; SideIndex < Outline.Sides.Num() && not bHaveCellsChanged; ++SideIndex)
			{
				bHaveCellsChanged = SmoothStep(SideIndex);
			}
			if (not bHaveCellsChanged)
			{
				return;
			}
		}
	}

	bool FStepSmoother::SmoothStep(const int32 StepIndex)
	{
		const int32 StartNode = Outline.Sides[StepIndex].StartNode;
		const int32 EndNode = Outline.Sides[StepIndex].EndNode;
		if (FVector2D::Distance(Outline.Nodes[StartNode], Outline.Nodes[EndNode]) >= Radius + StepMargin)
		{
			return false;
		}
		bool bHaveCellsChanged = false;
		if (not GetIsHandledAt(StepIndex, StartNode, EndNode, bHaveCellsChanged))
		{
			GetIsHandledAt(StepIndex, EndNode, StartNode, bHaveCellsChanged);
		}
		return bHaveCellsChanged;
	}

	bool FStepSmoother::GetIsHandledAt(
		const int32 StepIndex, const int32 InnerNode, const int32 OuterNode, bool& bOutCellsChanged)
	{
		// The outer node is the corner of the platform that sticks out, the inner one where the lower side meets it.
		const TArray<int32> OuterSides = Outline.GetSidesAt(OuterNode);
		if (OuterSides.Num() != 2)
		{
			return false;
		}
		const int32 HigherIndex = OuterSides[0] == StepIndex ? OuterSides[1] : OuterSides[0];
		const FVector2D Along = Outline.GetDirectionFrom(HigherIndex, OuterNode);
		const int32* LowerIndex = nullptr;
		const TArray<int32> InnerSides = Outline.GetSidesAt(InnerNode);
		LowerIndex = InnerSides.FindByPredicate([this, StepIndex, InnerNode, &Along](const int32 SideIndex)
		{
			return SideIndex != StepIndex &&
				FVector2D::DotProduct(Outline.GetDirectionFrom(SideIndex, InnerNode), Along) < -0.9;
		});
		if (LowerIndex == nullptr)
		{
			return false;
		}
		FStraightSide& Lower = Outline.Sides[*LowerIndex];
		const bool bInnerIsStart = Lower.StartNode == InnerNode;
		TOptional<FVector2D>& CutHere = bInnerIsStart ? Lower.CutStart : Lower.CutEnd;
		const TOptional<FVector2D>& CutThere = bInnerIsStart ? Lower.CutEnd : Lower.CutStart;
		if (CutHere.IsSet())
		{
			return false;
		}
		const FVector2D Inner = Outline.Nodes[InnerNode];
		const FVector2D Outer = Outline.Nodes[OuterNode];
		const double StepLength = FVector2D::Distance(Inner, Outer);
		const double ArcAngle = FMath::Acos(1.0 - StepLength / (2.0 * Radius));
		const double BendLength = 2.0 * Radius * FMath::Sin(ArcAngle);
		const double FreeLength = FVector2D::Distance(
			CutThere.Get(Outline.Nodes[Lower.GetOtherNode(InnerNode)]), Inner);
		if (FreeLength < BendLength + StepMargin + (CutThere.IsSet() ? 0.0 : Radius))
		{
			bOutCellsChanged = MoveLowerSideOut(Lower, Inner, Outer);
			return true;
		}
		const FVector2D BendStart = Inner - Along * BendLength;
		const double Side = FVector2D::CrossProduct(Along, Outer - Inner) > 0.0 ? 1.0 : -1.0;
		FShieldRailCurve Bend;
		Bend.Segments.Add({BendStart, ShieldRailMath::GetYaw(Along), Radius * ArcAngle, Side / Radius});
		const FShieldRailSegment FirstArc = Bend.Segments[0];
		Bend.Segments.Add({
			FirstArc.GetPoint(FirstArc.Length), FirstArc.GetYawAt(FirstArc.Length), Radius * ArcAngle, -Side / Radius
		});
		CutHere = BendStart;
		Bends.Add(MoveTemp(Bend));
		BendOwners.Add(Lower.Owners);
		return true;
	}

	/** Where there is no length for an S-bend the lower side is put in line with the higher one. */
	bool FStepSmoother::MoveLowerSideOut(const FStraightSide& Lower, const FVector2D& Inner, const FVector2D& Outer)
	{
		constexpr double SameSide = 2.0;
		const int32 Axis = FMath::Abs(Outer.Y - Inner.Y) > FMath::Abs(Outer.X - Inner.X) ? 1 : 0;
		const double From = Axis == 1 ? Inner.Y : Inner.X;
		const double To = Axis == 1 ? Outer.Y : Outer.X;
		const int32 Side = To > From ? Axis + 2 : Axis;
		bool bHasChanged = false;
		for (const int32 Owner : Lower.Owners)
		{
			if (FMath::Abs(Cells[Owner].Sides[Side] - From) < SameSide)
			{
				Cells[Owner].Sides[Side] = To;
				bHasChanged = true;
			}
		}
		return bHasChanged;
	}

	/** @brief Turns a curve in the group's frame into one in the world. */
	FShieldRailCurve GetInWorld(const FShieldRailCurve& Curve, const FShieldRailRegion& Frame)
	{
		const double FrameYaw = FMath::DegreesToRadians(Frame.YawDegrees);
		FShieldRailCurve Moved = Curve;
		for (FShieldRailSegment& Segment : Moved.Segments)
		{
			Segment.Start = Frame.Centre + ShieldRailMath::GetDirection(FrameYaw) * Segment.Start.X +
				ShieldRailMath::GetRight(FrameYaw) * Segment.Start.Y;
			Segment.Yaw += FrameYaw;
		}
		return Moved;
	}

	TArray<TArray<FShieldRailRegion>> GetGroups(const TArray<FShieldRailRegion>& Regions, const double WidestGap)
	{
		TArray<FShieldRailRegion> Sorted = Regions;
		Sorted.Sort([](const FShieldRailRegion& Left, const FShieldRailRegion& Right) { return Left.Id < Right.Id; });
		TArray<int32> GroupOf;
		for (int32 Index = 0; Index < Sorted.Num(); ++Index)
		{
			GroupOf.Add(Index);
			for (int32 OtherIndex = 0; OtherIndex < Index; ++OtherIndex)
			{
				if (GroupOf[OtherIndex] == GroupOf[Index] ||
					not GetDoTouch(Sorted[Index], Sorted[OtherIndex], WidestGap))
				{
					continue;
				}
				const int32 Kept = FMath::Min(GroupOf[OtherIndex], GroupOf[Index]);
				const int32 Replaced = FMath::Max(GroupOf[OtherIndex], GroupOf[Index]);
				for (int32& Group : GroupOf)
				{
					Group = Group == Replaced ? Kept : Group;
				}
			}
		}
		TArray<TArray<FShieldRailRegion>> Groups;
		for (int32 GroupId = 0; GroupId < Sorted.Num(); ++GroupId)
		{
			TArray<FShieldRailRegion> Group;
			for (int32 Index = 0; Index < Sorted.Num(); ++Index)
			{
				if (GroupOf[Index] == GroupId)
				{
					Group.Add(Sorted[Index]);
				}
			}
			if (not Group.IsEmpty())
			{
				Groups.Add(MoveTemp(Group));
			}
		}
		return Groups;
	}
}

TArray<TArray<FShieldRailRegion>> ShieldRailLoopOutline::GetTouchingGroups(const TArray<FShieldRailRegion>& Regions)
{
	return ShieldRailLoopOutlinePrivate::GetGroups(Regions, ShieldRailLoopOutlinePrivate::LargestGap);
}

bool ShieldRailLoopOutline::GetDoPlatesTouch(const FShieldRailRegion& First, const FShieldRailRegion& Second)
{
	return ShieldRailLoopOutlinePrivate::GetDoTouch(First, Second, ShieldRailLoopOutlinePrivate::LargestPlateGap);
}

TArray<TArray<FShieldRailRegion>> ShieldRailLoopOutline::GetPlateGroups(const TArray<FShieldRailRegion>& Regions)
{
	return ShieldRailLoopOutlinePrivate::GetGroups(Regions, ShieldRailLoopOutlinePrivate::LargestPlateGap);
}

TArray<FShieldRailOutlineSide> ShieldRailLoopOutline::GetSides(const TArray<FShieldRailRegion>& Group)
{
	using namespace ShieldRailLoopOutlinePrivate;
	TArray<FShieldRailOutlineSide> Sides;
	if (Group.IsEmpty())
	{
		return Sides;
	}
	TArray<FRect> Platforms;
	for (const FShieldRailRegion& Region : Group)
	{
		Platforms.Add(GetRectInFrame(Region, Group[0]));
	}
	TArray<FRect> Cells = GetCells(Platforms);
	FStepSmoother Smoother(Cells);
	Smoother.Smooth();
	const auto AddSide = [&Sides, &Group](const FShieldRailCurve& Curve, const TArray<int32>& Owners)
	{
		FShieldRailOutlineSide Side;
		Side.Curve = GetInWorld(Curve, Group[0]);
		for (const int32 Owner : Owners)
		{
			Side.RegionIds.Add(Group[Owner].Id);
		}
		Sides.Add(MoveTemp(Side));
	};
	const FOutline& Outline = Smoother.Outline;
	for (const FStraightSide& Side : Outline.Sides)
	{
		FShieldRailCurve Curve;
		Curve.Segments.Add(FShieldRailSegment::MakeStraight(
			Side.CutStart.Get(Outline.Nodes[Side.StartNode]), Side.CutEnd.Get(Outline.Nodes[Side.EndNode])));
		AddSide(Curve, Side.Owners);
	}
	for (int32 BendIndex = 0; BendIndex < Smoother.Bends.Num(); ++BendIndex)
	{
		AddSide(Smoother.Bends[BendIndex], Smoother.BendOwners[BendIndex]);
	}
	return Sides;
}
