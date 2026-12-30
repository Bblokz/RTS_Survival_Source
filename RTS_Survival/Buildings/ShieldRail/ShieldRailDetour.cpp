// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailDetour.h"

#include "Algo/Reverse.h"
#include "ShieldRailNetwork.h"

namespace ShieldRailDetourPrivate
{
	constexpr double Radius = ShieldRailKit::SmallestRadius;
	constexpr double SampleStep = 100.0;
	// The search turns in steps of 15 degrees.
	constexpr double TurnStep = UE_DOUBLE_PI / 12.0;
	constexpr double StraightStep = 300.0;
	constexpr int32 LargestTurnStepCount = 18;
	constexpr double CellSize = 150.0;
	constexpr int32 LargestVisitCount = 2000;
	// What a radian of turning is worth in length, so that a way with few bends wins.
	constexpr double TurnCost = Radius * 0.35;
	constexpr double ChangeCost = 60.0;
	constexpr double YawChoiceCost = 300.0;
	// An arc that goes on further than this would make a loop in the track.
	constexpr double LongestArcTurn = UE_DOUBLE_PI * 1.1;

	struct FPose
	{
		FVector2D Location = FVector2D::ZeroVector;
		double Yaw = 0.0;
	};

	double GetTurn(const FShieldRailCurve& Curve)
	{
		double Turn = 0.0;
		for (const FShieldRailSegment& Segment : Curve.Segments)
		{
			Turn += FMath::Abs(Segment.Curvature) * Segment.Length;
		}
		return Turn;
	}

	double GetCost(const FShieldRailCurve& Curve)
	{
		return Curve.GetLength() + GetTurn(Curve) * TurnCost;
	}

	double GetPositiveAngle(const double Angle)
	{
		const double Wrapped = FMath::Fmod(Angle, UE_DOUBLE_TWO_PI);
		const double Positive = Wrapped < 0.0 ? Wrapped + UE_DOUBLE_TWO_PI : Wrapped;
		// Just short of a full turn is rounding, not a turn.
		return Positive > UE_DOUBLE_TWO_PI - 1.0e-7 ? 0.0 : Positive;
	}

	/** Appends a piece and moves the pose to its end. */
	void AddPiece(const double Curvature, const double Length, FPose& InOutPose, FShieldRailCurve& OutCurve)
	{
		constexpr double Shortest = 1.0e-3;
		if (Length < Shortest)
		{
			return;
		}
		const FShieldRailSegment Segment{InOutPose.Location, InOutPose.Yaw, Length, Curvature};
		OutCurve.Segments.Add(Segment);
		InOutPose = {Segment.GetPoint(Length), Segment.GetYawAt(Length)};
	}

	/**
	 * @brief An arc, a straight and an arc of the smallest radius between two poses, for one choice of turning sides.
	 * @param FirstSide 1 turns towards growing yaw, -1 the other way.
	 */
	bool MakeArcStraightArc(
		const FPose& From, const FPose& To, const double FirstSide, const double LastSide, FShieldRailCurve& OutCurve)
	{
		const FVector2D FirstCentre = From.Location + ShieldRailMath::GetRight(From.Yaw) * FirstSide * Radius;
		const FVector2D LastCentre = To.Location + ShieldRailMath::GetRight(To.Yaw) * LastSide * Radius;
		const FVector2D Between = LastCentre - FirstCentre;
		const double Distance = Between.Size();
		double StraightYaw = From.Yaw;
		double StraightLength = Distance;
		if (FirstSide == LastSide)
		{
			StraightYaw = Distance > 1.0e-3 ? ShieldRailMath::GetYaw(Between) : From.Yaw;
		}
		else
		{
			if (Distance < 2.0 * Radius)
			{
				return false;
			}
			StraightLength = FMath::Sqrt(FMath::Square(Distance) - FMath::Square(2.0 * Radius));
			StraightYaw = ShieldRailMath::GetYaw(Between) + FirstSide * FMath::Atan2(2.0 * Radius, StraightLength);
		}
		const double FirstTurn = GetPositiveAngle((StraightYaw - From.Yaw) * FirstSide);
		const double LastTurn = GetPositiveAngle((To.Yaw - StraightYaw) * LastSide);
		if (FirstTurn > LongestArcTurn || LastTurn > LongestArcTurn)
		{
			return false;
		}
		OutCurve = FShieldRailCurve();
		FPose Pose = From;
		AddPiece(FirstSide / Radius, FirstTurn * Radius, Pose, OutCurve);
		AddPiece(0.0, StraightLength, Pose, OutCurve);
		AddPiece(LastSide / Radius, LastTurn * Radius, Pose, OutCurve);
		constexpr double EndTolerance = 0.5;
		return not OutCurve.Segments.IsEmpty() && FVector2D::Distance(Pose.Location, To.Location) < EndTolerance;
	}

	/**
	 * @brief How far every spot is from the end, round whatever is in the way but without looking at bends. It guides the
	 * search, and tells at once when there is no way at all. It also knows for most spots whether they are free without
	 * looking at every obstacle again.
	 */
	class FDistanceField
	{
	public:
		FDistanceField(
			const FShieldRailClearances& Clearances, const FVector2D& From, const FVector2D& To, double LargestLength);

		/** @return No more than the length of any way from a point to the end; unset when there is none. */
		TOptional<double> GetLeastLength(const FVector2D& Point) const;
		bool GetIsFree(const FVector2D& Point) const;
		bool GetIsCurveFree(const FShieldRailCurve& Curve) const;

	private:
		struct FOpenCell
		{
			double Distance = 0.0;
			int32 Index = INDEX_NONE;

			bool operator<(const FOpenCell& Other) const { return Distance < Other.Distance; }
		};

		static constexpr double Unreached = 1.0e18;
		// From any point in a cell the middle is at most this part of a cell away.
		static constexpr double HalfDiagonal = 0.7072;
		const FShieldRailClearances& M_Clearances;
		double M_CellSize = 200.0;
		int32 M_CellsPerSide = 0;
		FVector2D M_Corner = FVector2D::ZeroVector;
		TArray<double> M_Distances;
		// The spare room in the middle of each cell; worked out when it is asked for.
		mutable TArray<double> M_SpareRooms;

		int32 GetCellIndex(const FVector2D& Point) const;
		FVector2D GetCellCentre(int32 CellIndex) const;
		double GetSpareRoomInCell(int32 CellIndex) const;
	};

	FDistanceField::FDistanceField(
		const FShieldRailClearances& Clearances, const FVector2D& From, const FVector2D& To, const double LargestLength)
		: M_Clearances(Clearances)
	{
		constexpr double LargestCellCount = 64.0;
		M_CellSize = FMath::Max(M_CellSize, LargestLength / LargestCellCount);
		M_CellsPerSide = FMath::CeilToInt32(LargestLength / M_CellSize) + 4;
		M_Corner = (From + To) * 0.5 - FVector2D(M_CellsPerSide * M_CellSize * 0.5);
		M_Distances.Init(Unreached, M_CellsPerSide * M_CellsPerSide);
		M_SpareRooms.Init(Unreached, M_Distances.Num());
		const double LargestAround = LargestLength + 2.0 * M_CellSize;
		TArray<FOpenCell> Open;
		const int32 FirstCell = GetCellIndex(To);
		M_Distances[FirstCell] = 0.0;
		Open.HeapPush({0.0, FirstCell});
		while (not Open.IsEmpty())
		{
			FOpenCell Current;
			Open.HeapPop(Current, EAllowShrinking::No);
			if (Current.Distance > M_Distances[Current.Index])
			{
				continue;
			}
			const FIntPoint Cell(Current.Index % M_CellsPerSide, Current.Index / M_CellsPerSide);
			for (int32 Neighbour = 0; Neighbour < 9; ++Neighbour)
			{
				const FIntPoint Step(Neighbour % 3 - 1, Neighbour / 3 - 1);
				const FIntPoint Next = Cell + Step;
				if (FMath::Min(Next.X, Next.Y) < 0 || FMath::Max(Next.X, Next.Y) >= M_CellsPerSide)
				{
					continue;
				}
				const int32 NextIndex = Next.Y * M_CellsPerSide + Next.X;
				const double Distance = Current.Distance + FVector2D(Step).Size() * M_CellSize;
				const FVector2D Centre = GetCellCentre(NextIndex);
				if (Distance < M_Distances[NextIndex] &&
					FVector2D::Distance(Centre, From) + FVector2D::Distance(Centre, To) <= LargestAround &&
					GetSpareRoomInCell(NextIndex) > -M_CellSize * HalfDiagonal)
				{
					M_Distances[NextIndex] = Distance;
					Open.HeapPush({Distance, NextIndex});
				}
			}
		}
	}

	double FDistanceField::GetSpareRoomInCell(const int32 CellIndex) const
	{
		double& SpareRoom = M_SpareRooms[CellIndex];
		if (SpareRoom >= Unreached)
		{
			SpareRoom = M_Clearances.GetSpareRoom(GetCellCentre(CellIndex));
		}
		return SpareRoom;
	}

	bool FDistanceField::GetIsFree(const FVector2D& Point) const
	{
		const int32 CellIndex = GetCellIndex(Point);
		if (CellIndex == INDEX_NONE)
		{
			return M_Clearances.GetIsFree(Point);
		}
		const double SpareRoom = GetSpareRoomInCell(CellIndex);
		if (FMath::Abs(SpareRoom) > M_CellSize * HalfDiagonal)
		{
			return SpareRoom > 0.0;
		}
		return M_Clearances.GetIsFree(Point);
	}

	bool FDistanceField::GetIsCurveFree(const FShieldRailCurve& Curve) const
	{
		for (const FShieldRailSegment& Segment : Curve.Segments)
		{
			const int32 StepCount = FMath::Max(1, FMath::CeilToInt32(Segment.Length / SampleStep));
			for (int32 StepIndex = 0; StepIndex <= StepCount; ++StepIndex)
			{
				if (not GetIsFree(Segment.GetPoint(Segment.Length * StepIndex / StepCount)))
				{
					return false;
				}
			}
		}
		return true;
	}

	int32 FDistanceField::GetCellIndex(const FVector2D& Point) const
	{
		const FVector2D Offset = (Point - M_Corner) / M_CellSize;
		const FIntPoint Cell(FMath::FloorToInt32(Offset.X), FMath::FloorToInt32(Offset.Y));
		const bool bIsInside = FMath::Min(Cell.X, Cell.Y) >= 0 && FMath::Max(Cell.X, Cell.Y) < M_CellsPerSide;
		return bIsInside ? Cell.Y * M_CellsPerSide + Cell.X : INDEX_NONE;
	}

	FVector2D FDistanceField::GetCellCentre(const int32 CellIndex) const
	{
		return M_Corner +
			FVector2D(CellIndex % M_CellsPerSide + 0.5, CellIndex / M_CellsPerSide + 0.5) * M_CellSize;
	}

	TOptional<double> FDistanceField::GetLeastLength(const FVector2D& Point) const
	{
		// Steps between eight neighbours are up to a twelfth longer than the straight way.
		constexpr double StepShare = 0.92;
		constexpr double Rounding = 1.5;
		const int32 CellIndex = GetCellIndex(Point);
		if (CellIndex == INDEX_NONE || M_Distances[CellIndex] >= Unreached)
		{
			return TOptional<double>();
		}
		return FMath::Max(0.0, M_Distances[CellIndex] * StepShare - Rounding * M_CellSize);
	}

	/** @return The cheapest free curve straight from one pose to the other, if any costs less than the limits. */
	bool FindDirectCurve(
		const FDistanceField& Field, const FPose& From, const FPose& To, const double LargestCost,
		const double LargestLength, FShieldRailCurve& OutCurve)
	{
		double BestCost = LargestCost;
		bool bIsFound = false;
		for (const double FirstSide : {1.0, -1.0})
		{
			for (const double LastSide : {1.0, -1.0})
			{
				FShieldRailCurve Curve;
				if (not MakeArcStraightArc(From, To, FirstSide, LastSide, Curve))
				{
					continue;
				}
				const double Cost = GetCost(Curve);
				if (Cost < BestCost && Curve.GetLength() <= LargestLength && Field.GetIsCurveFree(Curve))
				{
					BestCost = Cost;
					OutCurve = MoveTemp(Curve);
					bIsFound = true;
				}
			}
		}
		return bIsFound;
	}

	/** @brief Searches over short arcs and straights, and tries to finish directly from every pose on the way. */
	class FWayFinder
	{
	public:
		FWayFinder(
			const FShieldRailClearances& Clearances, const FVector2D& From, const FVector2D& To,
			const TArray<double>& ToYaws, double LargestLength);

		bool Find(const TArray<double>& FromYaws, FShieldRailCurve& OutCurve);

	private:
		struct FVisit
		{
			FPose Pose;
			double Cost = 0.0;
			double Length = 0.0;
			int32 Previous = INDEX_NONE;
			// Which start direction it comes from; also keeps their cells apart.
			int32 StartIndex = 0;
			int32 TurnSteps = 0;
			int32 Side = 0;
		};

		struct FOpen
		{
			double Estimate = 0.0;
			int32 Index = INDEX_NONE;

			bool operator<(const FOpen& Other) const
			{
				return Estimate != Other.Estimate ? Estimate < Other.Estimate : Index < Other.Index;
			}
		};

		const FVector2D M_From;
		const FVector2D M_To;
		const TArray<double>& M_ToYaws;
		const double M_LargestLength;
		const FDistanceField M_Field;
		TArray<FVisit> M_Visits;
		TArray<FOpen> M_Open;
		TSet<FIntVector4> M_Closed;
		double M_BestCost = TNumericLimits<double>::Max();
		int32 M_BestVisit = INDEX_NONE;
		FShieldRailCurve M_BestFinish;

		void Push(const FVisit& Visit);
		void TryFinish(int32 VisitIndex);
		void TryMove(int32 VisitIndex, int32 Side);
		FIntVector4 GetCell(const FVisit& Visit) const;
		FShieldRailCurve MakeSmoothWay() const;
	};

	FWayFinder::FWayFinder(
		const FShieldRailClearances& Clearances, const FVector2D& From, const FVector2D& To,
		const TArray<double>& ToYaws, const double LargestLength)
		: M_From(From)
		, M_To(To)
		, M_ToYaws(ToYaws)
		, M_LargestLength(LargestLength)
		, M_Field(Clearances, From, To, LargestLength)
	{
	}

	FIntVector4 FWayFinder::GetCell(const FVisit& Visit) const
	{
		const FVector2D Offset = (Visit.Pose.Location - M_From) / CellSize;
		return FIntVector4(FMath::RoundToInt32(Offset.X), FMath::RoundToInt32(Offset.Y), Visit.TurnSteps, Visit.StartIndex);
	}

	void FWayFinder::Push(const FVisit& Visit)
	{
		const TOptional<double> LeastLength = M_Field.GetLeastLength(Visit.Pose.Location);
		if (not LeastLength.IsSet())
		{
			return;
		}
		const double Left = FMath::Max(LeastLength.GetValue(), FVector2D::Distance(Visit.Pose.Location, M_To));
		if (Visit.Length + Left > M_LargestLength || Visit.Cost + Left >= M_BestCost)
		{
			return;
		}
		M_Open.HeapPush({Visit.Cost + Left, M_Visits.Add(Visit)});
	}

	void FWayFinder::TryFinish(const int32 VisitIndex)
	{
		const FVisit Visit = M_Visits[VisitIndex];
		for (int32 YawIndex = 0; YawIndex < M_ToYaws.Num(); ++YawIndex)
		{
			const double CostSoFar = Visit.Cost + (YawIndex == 0 ? 0.0 : YawChoiceCost);
			FShieldRailCurve Finish;
			if (FindDirectCurve(M_Field, Visit.Pose, {M_To, M_ToYaws[YawIndex]}, M_BestCost - CostSoFar,
			                    M_LargestLength - Visit.Length, Finish))
			{
				M_BestCost = CostSoFar + GetCost(Finish);
				M_BestVisit = VisitIndex;
				M_BestFinish = MoveTemp(Finish);
			}
		}
	}

	void FWayFinder::TryMove(const int32 VisitIndex, const int32 Side)
	{
		FVisit Next = M_Visits[VisitIndex];
		const double Length = Side == 0 ? StraightStep : Radius * TurnStep;
		FShieldRailCurve Step;
		AddPiece(Side / Radius, Length, Next.Pose, Step);
		Next.Cost += Length + (Side == 0 ? 0.0 : TurnStep * TurnCost) + (Side == Next.Side ? 0.0 : ChangeCost);
		Next.Length += Length;
		Next.Previous = VisitIndex;
		Next.TurnSteps += Side;
		Next.Side = Side;
		if (FMath::Abs(Next.TurnSteps) <= LargestTurnStepCount && not M_Closed.Contains(GetCell(Next)) &&
			M_Field.GetIsCurveFree(Step))
		{
			Push(Next);
		}
	}

	bool FWayFinder::Find(const TArray<double>& FromYaws, FShieldRailCurve& OutCurve)
	{
		for (int32 YawIndex = 0; YawIndex < FromYaws.Num(); ++YawIndex)
		{
			FVisit Start;
			Start.Pose = {M_From, FromYaws[YawIndex]};
			Start.Cost = YawIndex == 0 ? 0.0 : YawChoiceCost;
			Start.StartIndex = YawIndex;
			Push(Start);
		}
		int32 VisitCount = 0;
		while (not M_Open.IsEmpty() && VisitCount < LargestVisitCount)
		{
			FOpen Current;
			M_Open.HeapPop(Current, EAllowShrinking::No);
			if (Current.Estimate >= M_BestCost)
			{
				break;
			}
			bool bIsKnown = false;
			M_Closed.Add(GetCell(M_Visits[Current.Index]), &bIsKnown);
			if (bIsKnown)
			{
				continue;
			}
			++VisitCount;
			TryFinish(Current.Index);
			for (const int32 Side : {0, 1, -1})
			{
				TryMove(Current.Index, Side);
			}
		}
		if (M_BestVisit == INDEX_NONE)
		{
			return false;
		}
		OutCurve = MakeSmoothWay();
		return true;
	}

	/** Replaces the steps of the search by direct curves over as long a part as possible. */
	FShieldRailCurve FWayFinder::MakeSmoothWay() const
	{
		TArray<FPose> Poses;
		for (int32 VisitIndex = M_BestVisit; VisitIndex != INDEX_NONE; VisitIndex = M_Visits[VisitIndex].Previous)
		{
			Poses.Add(M_Visits[VisitIndex].Pose);
		}
		Algo::Reverse(Poses);
		const double FinishLength = M_BestFinish.GetLength();
		TArray<double> Costs = {0.0};
		for (int32 PoseIndex = 1; PoseIndex < Poses.Num(); ++PoseIndex)
		{
			const double Turn = FMath::Abs(Poses[PoseIndex].Yaw - Poses[PoseIndex - 1].Yaw);
			const double Length = Turn > TurnStep * 0.5 ? Radius * TurnStep : StraightStep;
			Costs.Add(Costs.Last() + Length + Turn * TurnCost);
		}
		Poses.Add({M_To, M_BestFinish.GetYawAt(FinishLength)});
		Costs.Add(Costs.Last() + GetCost(M_BestFinish));

		constexpr double Tolerance = 1.0;
		FShieldRailCurve Way;
		int32 PoseIndex = 0;
		while (PoseIndex + 1 < Poses.Num())
		{
			for (int32 Next = Poses.Num() - 1; Next > PoseIndex; --Next)
			{
				FShieldRailCurve Direct;
				const double LargestCost = Costs[Next] - Costs[PoseIndex] + Tolerance;
				const bool bIsDirect = FindDirectCurve(
					M_Field, Poses[PoseIndex], Poses[Next], LargestCost, M_LargestLength, Direct);
				if (bIsDirect)
				{
					Way.Append(Direct);
					PoseIndex = Next;
					break;
				}
				if (Next == PoseIndex + 1)
				{
					// The step itself; the last one is the finish.
					FPose Pose = Poses[PoseIndex];
					const double Turn = Poses[Next].Yaw - Pose.Yaw;
					if (Next == Poses.Num() - 1)
					{
						Way.Append(M_BestFinish);
					}
					else if (FMath::Abs(Turn) > TurnStep * 0.5)
					{
						AddPiece(FMath::Sign(Turn) / Radius, Radius * TurnStep, Pose, Way);
					}
					else
					{
						AddPiece(0.0, StraightStep, Pose, Way);
					}
					PoseIndex = Next;
					break;
				}
			}
		}
		Way.MergeSplitSegments();
		return Way;
	}

	/** @return The wanted yaw first, then others for an end that may turn. */
	TArray<double> GetYaws(const double Wanted, const bool bCanTurn)
	{
		TArray<double> Yaws = {Wanted};
		for (int32 Step = 1; bCanTurn && Step <= 3; ++Step)
		{
			Yaws.Add(Wanted + Step * UE_DOUBLE_PI / 6.0);
			Yaws.Add(Wanted - Step * UE_DOUBLE_PI / 6.0);
		}
		return Yaws;
	}

	/** Grows a part until it begins and ends some way before and after everything that blocks it. */
	FVector2D GetReplacedPart(
		const TArray<FVector2D>& Blocked, const int32 FirstIndex, const double Lead, const FVector2D& Free)
	{
		FVector2D Part(Blocked[FirstIndex].X - Lead, Blocked[FirstIndex].Y + Lead);
		for (int32 Index = FirstIndex + 1; Index < Blocked.Num() && Blocked[Index].X <= Part.Y; ++Index)
		{
			Part.Y = Blocked[Index].Y + Lead;
		}
		return FVector2D(FMath::Max(Part.X, Free.X), FMath::Min(Part.Y, Free.Y));
	}

	/** @return Whether a point is cut off from another, whatever bends a way would have. */
	bool GetIsCutOff(
		const FShieldRailClearances& Clearances, const FVector2D& From, const FVector2D& To, const double LargestLength)
	{
		const FShieldRailClearances Reachable = Clearances.GetReachable(From, To, LargestLength);
		return not FDistanceField(Reachable, From, To, LargestLength).GetLeastLength(From).IsSet();
	}

	double GetLargestLength(const FShieldRailDetourRules& Rules, const FVector2D& Part)
	{
		return (Part.Y - Part.X) * (1.0 + Rules.LargestExtraShare) + Rules.LargestExtraLength;
	}

	bool ReplacePart(
		const FShieldRailClearances& Clearances, const FShieldRailDetourRules& Rules, const FVector2D& Part,
		FShieldRailCurve& InOutCurve)
	{
		constexpr double EndTolerance = 1.0;
		const double Length = InOutCurve.GetLength();
		const bool bIsAtStart = Part.X < EndTolerance;
		const bool bIsAtEnd = Part.Y > Length - EndTolerance;
		FShieldRailCurve Way;
		const bool bIsFound = ShieldRailDetour::FindWay(
			Clearances, InOutCurve.GetPoint(Part.X),
			GetYaws(InOutCurve.GetYawAt(Part.X), bIsAtStart && Rules.bCanTurnStart), InOutCurve.GetPoint(Part.Y),
			GetYaws(InOutCurve.GetYawAt(Part.Y), bIsAtEnd && Rules.bCanTurnEnd),
			GetLargestLength(Rules, Part), Way);
		if (not bIsFound)
		{
			return false;
		}
		FShieldRailCurve Changed;
		if (not bIsAtStart)
		{
			Changed.Append(InOutCurve.GetPart(0.0, Part.X));
		}
		Changed.Append(Way);
		if (not bIsAtEnd)
		{
			Changed.Append(InOutCurve.GetPart(Part.Y, Length));
		}
		Changed.Knots.Reset();
		Changed.MergeSplitSegments();
		InOutCurve = MoveTemp(Changed);
		return true;
	}
}

void FShieldRailClearances::MakeBuckets() const
{
	bM_HasBuckets = true;
	M_Buckets.Reset();
	for (int32 Index = 0; Index < M_Entries.Num(); ++Index)
	{
		const FEntry& Entry = M_Entries[Index];
		const FVector2D Reach(Entry.Obstacle.BoundsRadius + Entry.Clearance + BucketSize);
		const FVector2D Least = (Entry.Obstacle.BoundsCentre - Reach) / BucketSize;
		const FVector2D Most = (Entry.Obstacle.BoundsCentre + Reach) / BucketSize;
		for (int32 X = FMath::FloorToInt32(Least.X); X <= FMath::FloorToInt32(Most.X); ++X)
		{
			for (int32 Y = FMath::FloorToInt32(Least.Y); Y <= FMath::FloorToInt32(Most.Y); ++Y)
			{
				M_Buckets.FindOrAdd(FIntPoint(X, Y)).Add(Index);
			}
		}
	}
}

const TArray<int32>* FShieldRailClearances::FindEntriesNear(const FVector2D& Point) const
{
	if (not bM_HasBuckets)
	{
		MakeBuckets();
	}
	return M_Buckets.Find(
		FIntPoint(FMath::FloorToInt32(Point.X / BucketSize), FMath::FloorToInt32(Point.Y / BucketSize)));
}

void FShieldRailClearances::Add(const TArray<FShieldRailObstacle>& Obstacles, const double Clearance)
{
	bM_HasBuckets = false;
	for (const FShieldRailObstacle& Obstacle : Obstacles)
	{
		if (not Obstacle.Corners.IsEmpty())
		{
			M_Entries.Add({Obstacle, Clearance});
		}
	}
}

void FShieldRailClearances::AddTrack(
	const FShieldRailNetwork& Network, const FShieldRailCurve& Wanted, const bool bWithCrossed)
{
	constexpr double PieceLength = 400.0;
	constexpr double JoinReach = 2.0 * ShieldRailKit::SmallestRadius;
	constexpr double Spacing = ShieldRailRules::SmallestTrackSpacing + 20.0;
	const FVector2D Ends[] = {Wanted.GetPoint(0.0), Wanted.GetPoint(Wanted.GetLength())};
	TArray<FShieldRailObstacle> Pieces;
	for (const FShieldRailStretch& Stretch : Network.GetStretches())
	{
		if (not bWithCrossed && not FShieldRailCurve::GetCrossings(Wanted, Stretch.Curve).IsEmpty())
		{
			continue;
		}
		const double Length = Stretch.Curve.GetLength();
		const int32 PieceCount = FMath::Max(1, FMath::CeilToInt32(Length / PieceLength));
		for (int32 PieceIndex = 0; PieceIndex < PieceCount; ++PieceIndex)
		{
			const FVector2D From = Stretch.Curve.GetPoint(Length * PieceIndex / PieceCount);
			const FVector2D To = Stretch.Curve.GetPoint(Length * (PieceIndex + 1) / PieceCount);
			const bool bIsNearEnd = ShieldRailMath::GetDistanceToStretch(Ends[0], From, To) < JoinReach ||
				ShieldRailMath::GetDistanceToStretch(Ends[1], From, To) < JoinReach;
			if (not bIsNearEnd)
			{
				Pieces.Add(FShieldRailObstacle::MakePolygon({From, To}));
			}
		}
	}
	Add(Pieces, Spacing);
}

bool FShieldRailClearances::GetIsFree(const FVector2D& Point) const
{
	const TArray<int32>* Near = FindEntriesNear(Point);
	return Near == nullptr || not Near->ContainsByPredicate([this, &Point](const int32 Index)
	{
		return M_Entries[Index].Obstacle.GetIsWithin(Point, M_Entries[Index].Clearance);
	});
}

double FShieldRailClearances::GetSpareRoom(const FVector2D& Point) const
{
	// More than any caller asks for.
	double Least = BucketSize;
	const TArray<int32>* Near = FindEntriesNear(Point);
	if (Near == nullptr)
	{
		return Least;
	}
	for (const int32 Index : *Near)
	{
		const FEntry& Entry = M_Entries[Index];
		const double AtLeast =
			FVector2D::Distance(Point, Entry.Obstacle.BoundsCentre) - Entry.Obstacle.BoundsRadius - Entry.Clearance;
		if (AtLeast < Least)
		{
			Least = FMath::Min(Least, Entry.Obstacle.GetDistance(Point) - Entry.Clearance);
		}
	}
	return Least;
}

bool FShieldRailClearances::GetIsCurveFree(const FShieldRailCurve& Curve) const
{
	for (const FShieldRailSegment& Segment : Curve.Segments)
	{
		const int32 StepCount = FMath::Max(1, FMath::CeilToInt32(Segment.Length / ShieldRailDetourPrivate::SampleStep));
		for (int32 StepIndex = 0; StepIndex <= StepCount; ++StepIndex)
		{
			if (not GetIsFree(Segment.GetPoint(Segment.Length * StepIndex / StepCount)))
			{
				return false;
			}
		}
	}
	return true;
}

TArray<FVector2D> FShieldRailClearances::GetBlockedParts(const FShieldRailCurve& Curve) const
{
	const double Length = Curve.GetLength();
	const int32 StepCount = FMath::Max(1, FMath::CeilToInt32(Length / (ShieldRailDetourPrivate::SampleStep * 0.5)));
	const double Step = Length / StepCount;
	TArray<FVector2D> Parts;
	bool bWasFree = true;
	for (int32 StepIndex = 0; StepIndex <= StepCount; ++StepIndex)
	{
		const bool bIsFree = GetIsFree(Curve.GetPoint(Step * StepIndex));
		if (not bIsFree)
		{
			const double To = FMath::Min(Length, Step * (StepIndex + 1));
			if (bWasFree)
			{
				Parts.Add(FVector2D(FMath::Max(0.0, Step * (StepIndex - 1)), To));
			}
			Parts.Last().Y = To;
		}
		bWasFree = bIsFree;
	}
	return Parts;
}

FShieldRailClearances FShieldRailClearances::GetShrunk(const double Shrinkage) const
{
	FShieldRailClearances Shrunk;
	for (const FEntry& Entry : M_Entries)
	{
		if (Entry.Clearance > Shrinkage)
		{
			Shrunk.M_Entries.Add({Entry.Obstacle, Entry.Clearance - Shrinkage});
		}
	}
	return Shrunk;
}

FShieldRailClearances FShieldRailClearances::GetReachable(
	const FVector2D& From, const FVector2D& To, const double LargestLength) const
{
	FShieldRailClearances Reachable;
	for (const FEntry& Entry : M_Entries)
	{
		const double Around = FVector2D::Distance(Entry.Obstacle.BoundsCentre, From) +
			FVector2D::Distance(Entry.Obstacle.BoundsCentre, To);
		if (Around - 2.0 * (Entry.Obstacle.BoundsRadius + Entry.Clearance) <= LargestLength)
		{
			Reachable.M_Entries.Add(Entry);
		}
	}
	return Reachable;
}

bool ShieldRailDetour::FindWay(
	const FShieldRailClearances& Clearances, const FVector2D& From, const TArray<double>& FromYaws,
	const FVector2D& To, const TArray<double>& ToYaws, const double LargestLength, FShieldRailCurve& OutCurve)
{
	const FShieldRailClearances Reachable = Clearances.GetReachable(From, To, LargestLength);
	if (not Reachable.GetIsFree(From) || not Reachable.GetIsFree(To))
	{
		return false;
	}
	return ShieldRailDetourPrivate::FWayFinder(Reachable, From, To, ToYaws, LargestLength).Find(FromYaws, OutCurve);
}

bool ShieldRailDetour::GoRound(
	const FShieldRailClearances& Clearances, const FShieldRailDetourRules& Rules, FShieldRailCurve& InOutCurve,
	double& OutFreeLength)
{
	using namespace ShieldRailDetourPrivate;
	// Room to swing out before the obstacle and back after it; the first that works is taken.
	constexpr double Leads[] = {2000.0, 3500.0, 1200.0, 6000.0, 600.0, 1.0e6};
	constexpr int32 LargestRoundCount = 24;
	// Track may lie a little nearer than a new way keeps; only what really blocks is replaced.
	const FShieldRailClearances Needed = Clearances.GetShrunk(Margin - 2.0);
	for (int32 Round = 0; Round < LargestRoundCount; ++Round)
	{
		const double Length = InOutCurve.GetLength();
		const FVector2D Free(Rules.StartLocked, Length - Rules.EndLocked);
		TArray<FVector2D> Blocked = Needed.GetBlockedParts(InOutCurve);
		Blocked.RemoveAll([&Free](const FVector2D& Part) { return Part.Y <= Free.X || Part.X >= Free.Y; });
		OutFreeLength = Blocked.IsEmpty() ? Length : Blocked[0].X;
		if (Blocked.IsEmpty())
		{
			return true;
		}
		bool bIsPassed = false;
		FVector2D PreviousPart(-1.0, -1.0);
		for (int32 LeadIndex = 0; LeadIndex < UE_ARRAY_COUNT(Leads); ++LeadIndex)
		{
			const double Lead = Leads[LeadIndex];
			// The longest part has all the ways of the shorter ones; without one there the rest is no use.
			if (LeadIndex == 1 && GetIsCutOff(Clearances, InOutCurve.GetPoint(Free.X), InOutCurve.GetPoint(Free.Y),
			                                 GetLargestLength(Rules, Free)))
			{
				break;
			}
			const FVector2D Part = GetReplacedPart(Blocked, 0, Lead, Free);
			if (Part.Y - Part.X < 1.0 || Part.Equals(PreviousPart, 1.0))
			{
				continue;
			}
			PreviousPart = Part;
			bIsPassed = ReplacePart(Clearances, Rules, Part, InOutCurve);
			if (bIsPassed)
			{
				break;
			}
		}
		if (not bIsPassed)
		{
			return false;
		}
	}
	return false;
}
