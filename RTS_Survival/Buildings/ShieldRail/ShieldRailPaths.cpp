// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailPaths.h"

#include "Algo/Reverse.h"
#include "ShieldRailDetour.h"
#include "ShieldRailJunctions.h"

namespace ShieldRailPathsPrivate
{
	constexpr double SmallestPointGap = 25.0;
	constexpr double StraightAngle = 1.0e-4;
	constexpr double SmallestLead = 50.0;
	constexpr double LeadMargin = 1.05;
	constexpr double LeadPadding = 5.0;
	// A line that doubles back sharper than this has no bend that fits.
	constexpr double SharpestTurnDegrees = 150.0;
	constexpr double LargestTurnForRoomDegrees = 170.0;
	constexpr double HeightStep = 200.0;
	constexpr double BlockedStep = 100.0;
	constexpr double RiseTolerance = 0.5;
	constexpr double FixedHeightTolerance = 5.0;

	using FLine = TArray<FVector2D>;

	double GetLineLength(const FLine& Line)
	{
		double Length = 0.0;
		for (int32 PointIndex = 1; PointIndex < Line.Num(); ++PointIndex)
		{
			Length += FVector2D::Distance(Line[PointIndex - 1], Line[PointIndex]);
		}
		return Length;
	}

	FLine RemoveRepeatedPoints(const FLine& Line)
	{
		FLine Cleaned;
		for (const FVector2D& Point : Line)
		{
			if (Cleaned.IsEmpty() || FVector2D::Distance(Cleaned.Last(), Point) > SmallestPointGap)
			{
				Cleaned.Add(Point);
			}
		}
		return Cleaned;
	}

	/** Keeps only the points that the line needs to stay within the tolerance (Ramer-Douglas-Peucker). */
	FLine SimplifyLine(const FLine& Line, const double Tolerance)
	{
		TArray<bool> bIsKept;
		bIsKept.Init(false, Line.Num());
		bIsKept[0] = true;
		bIsKept.Last() = true;
		TArray<FIntPoint> Parts;
		Parts.Add(FIntPoint(0, Line.Num() - 1));
		while (not Parts.IsEmpty())
		{
			const FIntPoint Part = Parts.Pop();
			double FurthestGap = Tolerance;
			int32 Furthest = INDEX_NONE;
			for (int32 PointIndex = Part.X + 1; PointIndex < Part.Y; ++PointIndex)
			{
				const double Gap = ShieldRailMath::GetDistanceToStretch(Line[PointIndex], Line[Part.X], Line[Part.Y]);
				if (Gap > FurthestGap)
				{
					FurthestGap = Gap;
					Furthest = PointIndex;
				}
			}
			if (Furthest != INDEX_NONE)
			{
				bIsKept[Furthest] = true;
				Parts.Add(FIntPoint(Part.X, Furthest));
				Parts.Add(FIntPoint(Furthest, Part.Y));
			}
		}
		FLine Simplified;
		for (int32 PointIndex = 0; PointIndex < Line.Num(); ++PointIndex)
		{
			if (bIsKept[PointIndex])
			{
				Simplified.Add(Line[PointIndex]);
			}
		}
		return Simplified;
	}

	double GetTurnAt(const FLine& Line, const int32 PointIndex)
	{
		if (PointIndex <= 0 || PointIndex >= Line.Num() - 1)
		{
			return 0.0;
		}
		return ShieldRailMath::WrapAngle(
			ShieldRailMath::GetYaw(Line[PointIndex + 1] - Line[PointIndex]) -
			ShieldRailMath::GetYaw(Line[PointIndex] - Line[PointIndex - 1]));
	}

	/** @return Length a bend of the smallest radius takes from each side of a corner. */
	double GetRoomForTurn(const double Turn)
	{
		const double Limited = FMath::Min(FMath::Abs(Turn), FMath::DegreesToRadians(LargestTurnForRoomDegrees));
		return ShieldRailKit::SmallestRadius * FMath::Tan(Limited * 0.5);
	}

	/** @return How much length the corners of a line are short, with a penalty for doubling back. */
	double GetMissingRoom(const FLine& Line)
	{
		constexpr double DoublingBackPenalty = 20000.0;
		double Missing = 0.0;
		double PreviousRoom = 0.0;
		for (int32 PointIndex = 0; PointIndex + 1 < Line.Num(); ++PointIndex)
		{
			const double NextTurn = GetTurnAt(Line, PointIndex + 1);
			const double NextRoom = GetRoomForTurn(NextTurn);
			Missing += FMath::Max(
				0.0, PreviousRoom + NextRoom - FVector2D::Distance(Line[PointIndex], Line[PointIndex + 1]));
			Missing += DoublingBackPenalty * FMath::Max(
				0.0, FMath::Abs(NextTurn) - FMath::DegreesToRadians(SharpestTurnDegrees));
			PreviousRoom = NextRoom;
		}
		return Missing;
	}

	/** @brief Tries ways to give corners that are too close together more room, and keeps the best. */
	struct FCornerFitter
	{
		FLine Line;
		bool bKeepsStartYaw = false;
		bool bKeepsEndYaw = false;

		void Fit();

	private:
		FLine BestLine;
		double BestScore = 0.0;
		bool bHasBest = false;
		double CurrentMissing = 0.0;

		void Consider(const FLine& Candidate, double Deviation);
		void ConsiderReplacingPair(int32 PointIndex, const FVector2D& Point, double Deviation);
		void ConsiderSliding(int32 CornerIndex, int32 OuterIndex, double Shortage);
		void ConsiderSide(int32 PointIndex);
	};

	bool GetIsSameYaw(const FVector2D& First, const FVector2D& Second)
	{
		return FMath::Abs(ShieldRailMath::WrapAngle(ShieldRailMath::GetYaw(First) - ShieldRailMath::GetYaw(Second))) <=
			StraightAngle;
	}

	void FCornerFitter::Consider(const FLine& Candidate, const double Deviation)
	{
		const int32 LastIndex = Candidate.Num() - 1;
		for (int32 PointIndex = 1; PointIndex <= LastIndex; ++PointIndex)
		{
			if (FVector2D::Distance(Candidate[PointIndex - 1], Candidate[PointIndex]) < 1.0)
			{
				return;
			}
		}
		if (bKeepsStartYaw && not GetIsSameYaw(Candidate[1] - Candidate[0], Line[1] - Line[0]))
		{
			return;
		}
		if (bKeepsEndYaw &&
			not GetIsSameYaw(Candidate[LastIndex] - Candidate[LastIndex - 1], Line.Last() - Line.Last(1)))
		{
			return;
		}
		const double Missing = GetMissingRoom(Candidate);
		const double Score = Missing * 2.0 + Deviation;
		if (Missing >= CurrentMissing - 1.0 || (bHasBest && Score >= BestScore - 1.0e-6))
		{
			return;
		}
		bHasBest = true;
		BestScore = Score;
		BestLine = Candidate;
	}

	void FCornerFitter::ConsiderReplacingPair(const int32 PointIndex, const FVector2D& Point, const double Deviation)
	{
		FLine Candidate = Line;
		Candidate[PointIndex] = Point;
		Candidate.RemoveAt(PointIndex + 1);
		Consider(Candidate, Deviation);
	}

	void FCornerFitter::ConsiderSliding(const int32 CornerIndex, const int32 OuterIndex, const double Shortage)
	{
		constexpr double SmallestLegLeft = 50.0;
		if (CornerIndex <= 0 || CornerIndex >= Line.Num() - 1 || not Line.IsValidIndex(OuterIndex))
		{
			return;
		}
		const FVector2D Leg = Line[OuterIndex] - Line[CornerIndex];
		if (Leg.Size() <= Shortage + SmallestLegLeft)
		{
			return;
		}
		FLine Candidate = Line;
		Candidate[CornerIndex] += Leg.GetSafeNormal() * Shortage;
		Consider(Candidate, Shortage * 0.5);
	}

	void FCornerFitter::ConsiderSide(const int32 PointIndex)
	{
		const FVector2D From = Line[PointIndex];
		const FVector2D To = Line[PointIndex + 1];
		const double Shortage = GetRoomForTurn(GetTurnAt(Line, PointIndex)) +
			GetRoomForTurn(GetTurnAt(Line, PointIndex + 1)) - FVector2D::Distance(From, To);
		if (Shortage <= 0.5)
		{
			return;
		}
		for (const int32 CornerIndex : {PointIndex, PointIndex + 1})
		{
			if (CornerIndex > 0 && CornerIndex < Line.Num() - 1)
			{
				FLine Candidate = Line;
				Candidate.RemoveAt(CornerIndex);
				Consider(Candidate, ShieldRailMath::GetDistanceToStretch(
					         Line[CornerIndex], Line[CornerIndex - 1], Line[CornerIndex + 1]));
			}
		}
		if (PointIndex > 0 && PointIndex + 1 < Line.Num() - 1)
		{
			ConsiderReplacingPair(PointIndex, (From + To) * 0.5, FVector2D::Distance(From, To) * 0.5);
			const FVector2D Before = From - Line[PointIndex - 1];
			const FVector2D After = Line[PointIndex + 2] - To;
			const double Denominator = FVector2D::CrossProduct(Before, After);
			const bool bDoMeet = FMath::Abs(Denominator) > 1.0e-6;
			const double BeforeAlpha = bDoMeet ? FVector2D::CrossProduct(To - From, After) / Denominator : 0.0;
			const double AfterAlpha = bDoMeet ? FVector2D::CrossProduct(To - From, Before) / Denominator : 0.0;
			if (BeforeAlpha > 0.0 && AfterAlpha < 0.0)
			{
				// Both sides carried on until they meet.
				ConsiderReplacingPair(PointIndex, From + Before * BeforeAlpha, (Before * BeforeAlpha).Size() * 0.5);
			}
		}
		ConsiderSliding(PointIndex, PointIndex - 1, Shortage);
		ConsiderSliding(PointIndex + 1, PointIndex + 2, Shortage);
	}

	void FCornerFitter::Fit()
	{
		const int32 LargestStepCount = 4 * Line.Num() + 8;
		for (int32 Step = 0; Step < LargestStepCount; ++Step)
		{
			CurrentMissing = GetMissingRoom(Line);
			if (CurrentMissing < 1.0)
			{
				return;
			}
			bHasBest = false;
			for (int32 PointIndex = 0; PointIndex + 1 < Line.Num(); ++PointIndex)
			{
				ConsiderSide(PointIndex);
			}
			if (not bHasBest)
			{
				return;
			}
			Line = BestLine;
		}
	}

	/**
	 * @brief Places the first corner after an end with a fixed direction, far enough out for the bend there.
	 * @param End The joined end.
	 * @param Direction The way the track leaves it.
	 * @param Lead Shortest straight.
	 * @param InOutRest The points after it; those the lead runs past are removed, the last one always stays.
	 */
	FVector2D GetLeadCorner(const FVector2D& End, const FVector2D& Direction, const double Lead, FLine& InOutRest)
	{
		constexpr int32 LargestRounds = 12;
		const double ShortestLead = FMath::Max(Lead, SmallestLead);
		double Length = ShortestLead;
		for (int32 Round = 0; Round < LargestRounds; ++Round)
		{
			const FVector2D Corner = End + Direction * Length;
			while (InOutRest.Num() > 1)
			{
				const FVector2D ToNext = InOutRest[0] - Corner;
				const bool bIsPassed = FVector2D::Distance(InOutRest[0], End) < Length * 1.2;
				const bool bIsBehind = FVector2D::DotProduct(ToNext, Direction) < -0.5 * ToNext.Size() &&
					ToNext.Size() < ShieldRailKit::SmallestRadius;
				if (not bIsPassed && not bIsBehind)
				{
					break;
				}
				InOutRest.RemoveAt(0);
			}
			const double Turn = FMath::Abs(ShieldRailMath::WrapAngle(
				ShieldRailMath::GetYaw(InOutRest[0] - Corner) - ShieldRailMath::GetYaw(Direction)));
			const double BendRoom = FMath::Min(GetRoomForTurn(Turn) * LeadMargin, 2.0 * ShieldRailKit::SmallestRadius);
			const double Wanted = FMath::Max(ShortestLead, BendRoom + (Turn > 0.01 ? LeadPadding : 0.0));
			if (Wanted <= Length + 1.0)
			{
				break;
			}
			Length = Wanted;
		}
		return End + Direction * Length;
	}

	/** Puts a corner in front of each end with a fixed direction. */
	FLine AddLeads(const FLine& Line, const FShieldRailSmoothing& Smoothing)
	{
		const bool bBothFixed = Smoothing.StartYaw.IsSet() && Smoothing.EndYaw.IsSet();
		const FVector2D StartPoint = Line[0];
		const FVector2D EndPoint = Line.Last();
		FLine Middle(Line);
		Middle.RemoveAt(Middle.Num() - 1);
		Middle.RemoveAt(0);
		TOptional<FVector2D> StartCorner;
		TOptional<FVector2D> EndCorner;
		// With both ends fixed each corner depends on the other.
		const int32 RoundCount = bBothFixed ? 3 : 1;
		for (int32 Round = 0; Round < RoundCount; ++Round)
		{
			if (Smoothing.StartYaw.IsSet())
			{
				Middle.Add(EndCorner.Get(EndPoint));
				StartCorner = GetLeadCorner(
					StartPoint, ShieldRailMath::GetDirection(Smoothing.StartYaw.GetValue()), Smoothing.StartLead, Middle);
				Middle.RemoveAt(Middle.Num() - 1);
			}
			if (Smoothing.EndYaw.IsSet())
			{
				Algo::Reverse(Middle);
				Middle.Add(StartCorner.Get(StartPoint));
				EndCorner = GetLeadCorner(
					EndPoint, -ShieldRailMath::GetDirection(Smoothing.EndYaw.GetValue()), Smoothing.EndLead, Middle);
				Middle.RemoveAt(Middle.Num() - 1);
				Algo::Reverse(Middle);
			}
		}
		FLine WithLeads;
		WithLeads.Add(StartPoint);
		if (StartCorner.IsSet())
		{
			WithLeads.Add(StartCorner.GetValue());
		}
		WithLeads.Append(Middle);
		if (EndCorner.IsSet())
		{
			WithLeads.Add(EndCorner.GetValue());
		}
		WithLeads.Add(EndPoint);
		return WithLeads;
	}

	FLine RemoveStraightCorners(const FLine& Line)
	{
		FLine Cleaned;
		for (int32 PointIndex = 0; PointIndex < Line.Num(); ++PointIndex)
		{
			const bool bIsEnd = PointIndex == 0 || PointIndex == Line.Num() - 1;
			if (bIsEnd || FMath::Abs(GetTurnAt(Line, PointIndex)) > StraightAngle)
			{
				Cleaned.Add(Line[PointIndex]);
			}
		}
		return Cleaned;
	}

	/** @return Per corner how far before it its bend starts: as wide as preferred where both sides have the room. */
	TArray<double> GetBendLengths(const FLine& Line, const double PreferredRadius)
	{
		TArray<double> Needed;
		for (int32 PointIndex = 0; PointIndex < Line.Num(); ++PointIndex)
		{
			Needed.Add(GetRoomForTurn(GetTurnAt(Line, PointIndex)));
		}
		TArray<double> Lengths = Needed;
		for (int32 PointIndex = 1; PointIndex < Line.Num() - 1; ++PointIndex)
		{
			const double Need = Needed[PointIndex];
			if (Need < 1.0e-6)
			{
				continue;
			}
			const double Before = FVector2D::Distance(Line[PointIndex - 1], Line[PointIndex]);
			const double After = FVector2D::Distance(Line[PointIndex], Line[PointIndex + 1]);
			double BeforeShare = Before * Need / (Need + Needed[PointIndex - 1]);
			double AfterShare = After * Need / (Need + Needed[PointIndex + 1]);
			if (FMath::Min(BeforeShare, AfterShare) < Need)
			{
				BeforeShare = FMath::Max(BeforeShare, FMath::Min(Before - Needed[PointIndex - 1], Need));
				AfterShare = FMath::Max(AfterShare, FMath::Min(After - Needed[PointIndex + 1], Need));
			}
			const double Preferred = PreferredRadius * FMath::Tan(FMath::Abs(GetTurnAt(Line, PointIndex)) * 0.5);
			Lengths[PointIndex] = FMath::Max(1.0, FMath::Min3(Preferred, BeforeShare, AfterShare));
		}
		return Lengths;
	}

	void BuildCurve(
		const FLine& Line, const TArray<double>& BendLengths, FShieldRailCurve& OutCurve,
		TArray<FShieldRailFailure>& OutFailures)
	{
		constexpr double RadiusTolerance = 0.995;
		double Distance = 0.0;
		for (int32 PointIndex = 0; PointIndex + 1 < Line.Num(); ++PointIndex)
		{
			const FVector2D Side = Line[PointIndex + 1] - Line[PointIndex];
			const FVector2D Direction = Side.GetSafeNormal();
			const double Yaw = ShieldRailMath::GetYaw(Side);
			const double From = BendLengths[PointIndex];
			const double To = Side.Size() - BendLengths[PointIndex + 1];
			if (To - From > 0.5)
			{
				OutCurve.Segments.Add({Line[PointIndex] + Direction * From, Yaw, To - From, 0.0});
				Distance += To - From;
			}
			const double Turn = GetTurnAt(Line, PointIndex + 1);
			if (BendLengths[PointIndex + 1] <= 1.0e-6)
			{
				continue;
			}
			const double Radius = BendLengths[PointIndex + 1] / FMath::Tan(FMath::Abs(Turn) * 0.5);
			const double ArcLength = Radius * FMath::Abs(Turn);
			OutCurve.Segments.Add({
				Line[PointIndex] + Direction * To, Yaw, ArcLength, (Turn > 0.0 ? 1.0 : -1.0) / Radius
			});
			if (Radius < ShieldRailKit::SmallestRadius * RadiusTolerance)
			{
				OutFailures.Add({EShieldRailRefusal::TooTight, Distance, Distance + ArcLength});
			}
			Distance += ArcLength;
		}
	}

	/** Raises heights until no step between two of them is larger than allowed. */
	void LimitSlope(const double LargestStep, TArray<double>& InOutHeights)
	{
		for (int32 KnotIndex = 1; KnotIndex < InOutHeights.Num(); ++KnotIndex)
		{
			InOutHeights[KnotIndex] = FMath::Max(InOutHeights[KnotIndex], InOutHeights[KnotIndex - 1] - LargestStep);
		}
		for (int32 KnotIndex = InOutHeights.Num() - 2; KnotIndex >= 0; --KnotIndex)
		{
			InOutHeights[KnotIndex] = FMath::Max(InOutHeights[KnotIndex], InOutHeights[KnotIndex + 1] - LargestStep);
		}
	}

	/** Rounds off the heights, without going under the ground. */
	TArray<double> GetAveragedHeights(const TArray<double>& Heights, const TArray<double>& Grounds)
	{
		constexpr int32 LargestReach = 2;
		TArray<double> Averaged;
		for (int32 KnotIndex = 0; KnotIndex < Heights.Num(); ++KnotIndex)
		{
			const int32 Reach = FMath::Min3(LargestReach, KnotIndex, Heights.Num() - 1 - KnotIndex);
			double Sum = 0.0;
			for (int32 Neighbour = KnotIndex - Reach; Neighbour <= KnotIndex + Reach; ++Neighbour)
			{
				Sum += Heights[Neighbour];
			}
			Averaged.Add(FMath::Max(Sum / (2 * Reach + 1), Grounds[KnotIndex]));
		}
		return Averaged;
	}

	/** Joins an end to track near it and moves it there. */
	void JoinEnd(
		const FShieldRailJunctionSolver& Solver, const double SnapDistance, const bool bIsStart, FLine& InOutLine,
		FShieldRailSmoothing& InOutSmoothing, FShieldRailTrackPlan& OutPlan)
	{
		constexpr double FirstGuessDegrees = 30.0;
		const int32 EndIndex = bIsStart ? 0 : InOutLine.Num() - 1;
		const FVector2D Inward = InOutLine[bIsStart ? 1 : EndIndex - 1] - InOutLine[EndIndex];
		FShieldRailJoinSpot Spot;
		EShieldRailRefusal Refusal = Solver.FindJoinSpot(InOutLine[EndIndex], SnapDistance, FirstGuessDegrees, Spot);
		if (Refusal == EShieldRailRefusal::None && Spot.Join.Kind == EShieldRailJoinKind::Track)
		{
			const double Angle = FMath::Abs(FMath::RadiansToDegrees(
				ShieldRailMath::WrapAngle(ShieldRailMath::GetYaw(Inward) - Spot.Yaw)));
			Refusal = Solver.FindJoinSpot(InOutLine[EndIndex], SnapDistance, FMath::Min(Angle, 180.0 - Angle), Spot);
		}
		if (Refusal != EShieldRailRefusal::None)
		{
			// No track near is fine: the end stays free.
			OutPlan.Refusal = Refusal == EShieldRailRefusal::NoRoomForJunction ? Refusal : OutPlan.Refusal;
			return;
		}
		InOutLine[EndIndex] = Spot.Location;
		(bIsStart ? OutPlan.StartJoin : OutPlan.EndJoin) = Spot.Join;
		if (Spot.Join.Kind == EShieldRailJoinKind::Node)
		{
			(bIsStart ? InOutSmoothing.StartYaw : InOutSmoothing.EndYaw) = bIsStart ? Spot.Yaw : Spot.Yaw + UE_DOUBLE_PI;
		}
	}

	/** @brief The part of a dragged track that runs on over the platform where its end is joined. */
	struct FPlatformRun
	{
		const FShieldRailObstacle* Platform = nullptr;
		double Length = 0.0;

		/** @return The length that has no bend: over the platform and its sill. */
		double GetStraightLength() const { return Platform == nullptr ? 0.0 : Length + 200.0; }
	};

	FPlatformRun GetPlatformRun(
		const FShieldRailTerrain& Terrain, const FShieldRailJoin& Join, const FVector2D& End,
		const TOptional<double>& InwardYaw)
	{
		constexpr double Step = 5.0;
		constexpr double LongestRun = 20000.0;
		FPlatformRun Run;
		if (Join.Kind != EShieldRailJoinKind::Node || not InwardYaw.IsSet())
		{
			return Run;
		}
		Run.Platform = Terrain.BlockedAreas.FindByPredicate([&End](const FShieldRailObstacle& Area)
		{
			return Area.GetDistance(End) <= 0.0;
		});
		const FVector2D Direction = ShieldRailMath::GetDirection(InwardYaw.GetValue());
		while (Run.Platform != nullptr && Run.Length < LongestRun &&
			Run.Platform->GetDistance(End + Direction * Run.Length) <= 0.0)
		{
			Run.Length += Step;
		}
		return Run;
	}

	/** Lets a line begin where the track has left the platform; that part is always straight. */
	void MoveStartPastPlatform(const FPlatformRun& Run, const double Yaw, FLine& InOutLine)
	{
		const FVector2D PastEdge = InOutLine[0] + ShieldRailMath::GetDirection(Yaw) * Run.GetStraightLength();
		InOutLine.RemoveAll([&Run](const FVector2D& Point) { return Run.Platform->GetDistance(Point) <= 0.0; });
		InOutLine.Insert(PastEdge, 0);
	}

	/** Makes a dragged line into a curve, with the straight parts over the platforms at its ends. */
	bool MakeCurveFromPlatforms(
		const FLine& Line, const FShieldRailSmoothing& Smoothing, const FPlatformRun& StartRun,
		const FPlatformRun& EndRun, FShieldRailTrackPlan& OutPlan)
	{
		FLine Outside = Line;
		if (StartRun.Platform != nullptr)
		{
			MoveStartPastPlatform(StartRun, Smoothing.StartYaw.GetValue(), Outside);
		}
		if (EndRun.Platform != nullptr)
		{
			Algo::Reverse(Outside);
			MoveStartPastPlatform(EndRun, Smoothing.EndYaw.GetValue() + UE_DOUBLE_PI, Outside);
			Algo::Reverse(Outside);
		}
		FShieldRailCurve Curve;
		const bool bHasCurve = ShieldRailPaths::MakeSmoothCurve(Outside, Smoothing, Curve, OutPlan.Failures);
		if (not bHasCurve)
		{
			return false;
		}
		for (FShieldRailFailure& Failure : OutPlan.Failures)
		{
			Failure.StartDistance += StartRun.GetStraightLength();
			Failure.EndDistance += StartRun.GetStraightLength();
		}
		if (StartRun.Platform != nullptr)
		{
			OutPlan.Curve.Segments.Add(FShieldRailSegment::MakeStraight(Line[0], Outside[0]));
		}
		OutPlan.Curve.Segments.Append(Curve.Segments);
		if (EndRun.Platform != nullptr)
		{
			OutPlan.Curve.Segments.Add(FShieldRailSegment::MakeStraight(Outside.Last(), Line.Last()));
		}
		OutPlan.Curve.MergeSplitSegments();
		return true;
	}

	/** Finds what blocks a dragged track, apart from the platforms at its ends as far as it only leaves them. */
	void FindBlockedPartsPastPlatforms(
		const FShieldRailCurve& Curve, const TArray<FShieldRailObstacle>& BlockedAreas, const FPlatformRun& StartRun,
		const FPlatformRun& EndRun, TArray<FShieldRailFailure>& OutFailures)
	{
		// The gravel is clear of a platform only some metres past its edge.
		constexpr double PastEdge = ShieldRailKit::BedHalfWidthAtGround + BlockedStep;
		const double Length = Curve.GetLength();
		TArray<FShieldRailObstacle> OtherAreas;
		for (const FShieldRailObstacle& Area : BlockedAreas)
		{
			const bool bIsAtStart = &Area == StartRun.Platform;
			const bool bIsAtEnd = &Area == EndRun.Platform;
			if (not bIsAtStart && not bIsAtEnd)
			{
				OtherAreas.Add(Area);
				continue;
			}
			TArray<FShieldRailFailure> Failures;
			ShieldRailPaths::FindBlockedParts(Curve, {Area}, ShieldRailKit::BedHalfWidthAtGround, Failures);
			for (FShieldRailFailure& Failure : Failures)
			{
				Failure.StartDistance = FMath::Max(Failure.StartDistance, bIsAtStart ? StartRun.Length + PastEdge : 0.0);
				Failure.EndDistance = FMath::Min(
					Failure.EndDistance, bIsAtEnd ? Length - EndRun.Length - PastEdge : Length);
				if (Failure.EndDistance > Failure.StartDistance)
				{
					OutFailures.Add(Failure);
				}
			}
		}
		ShieldRailPaths::FindBlockedParts(Curve, OtherAreas, ShieldRailKit::BedHalfWidthAtGround, OutFailures);
	}

	TOptional<double> GetJoinedHeight(const FShieldRailNetwork& Network, const FShieldRailJoin& Join)
	{
		return Join.GetIsJoined() ? TOptional<double>(Network.GetJoinHeight(Join, 0.0)) : TOptional<double>();
	}
}

bool ShieldRailPaths::MakeSmoothCurve(
	const TArray<FVector2D>& Points, const FShieldRailSmoothing& Smoothing, FShieldRailCurve& OutCurve,
	TArray<FShieldRailFailure>& OutFailures)
{
	using namespace ShieldRailPathsPrivate;
	OutCurve = FShieldRailCurve();
	FLine Line = RemoveRepeatedPoints(Points);
	if (Line.Num() < 2 || GetLineLength(Line) < ShieldRailRules::ShortestTrack)
	{
		OutFailures.Add({EShieldRailRefusal::TooShort, 0.0, GetLineLength(Line)});
		return false;
	}
	if (Smoothing.LineTolerance > 0.0)
	{
		Line = SimplifyLine(Line, Smoothing.LineTolerance);
	}
	FCornerFitter Fitter;
	Fitter.Line = RemoveStraightCorners(AddLeads(Line, Smoothing));
	Fitter.bKeepsStartYaw = Smoothing.StartYaw.IsSet();
	Fitter.bKeepsEndYaw = Smoothing.EndYaw.IsSet();
	Fitter.Fit();
	const FLine Fitted = RemoveStraightCorners(Fitter.Line);
	BuildCurve(Fitted, GetBendLengths(Fitted, Smoothing.PreferredRadius), OutCurve, OutFailures);
	return not OutCurve.Segments.IsEmpty();
}

void ShieldRailPaths::SetHeights(
	const FShieldRailTerrain& Terrain, const TOptional<double>& StartHeight, const TOptional<double>& EndHeight,
	FShieldRailCurve& InOutCurve, TArray<FShieldRailFailure>& OutFailures)
{
	using namespace ShieldRailPathsPrivate;
	const double Length = InOutCurve.GetLength();
	const int32 StepCount = FMath::Max(1, FMath::CeilToInt32(Length / HeightStep));
	const double Step = Length / StepCount;
	TArray<double> Grounds;
	for (int32 KnotIndex = 0; KnotIndex <= StepCount; ++KnotIndex)
	{
		Grounds.Add(Terrain.GetGroundHeight(InOutCurve.GetPoint(Step * KnotIndex)));
	}
	TArray<double> Heights = Grounds;
	Heights[0] = StartHeight.Get(Heights[0]);
	Heights.Last() = EndHeight.Get(Heights.Last());
	const double LargestStep = Step * FMath::Tan(FMath::DegreesToRadians(ShieldRailKit::SteepestDegrees));
	LimitSlope(LargestStep, Heights);
	Heights = GetAveragedHeights(Heights, Grounds);
	LimitSlope(LargestStep, Heights);

	const bool bStartIsRaised = StartHeight.IsSet() && Heights[0] > StartHeight.GetValue() + FixedHeightTolerance;
	const bool bEndIsRaised = EndHeight.IsSet() && Heights.Last() > EndHeight.GetValue() + FixedHeightTolerance;
	for (int32 KnotIndex = 0; KnotIndex <= StepCount; ++KnotIndex)
	{
		const bool bIsTooSteep =
			Heights[KnotIndex] - Grounds[KnotIndex] > ShieldRailRules::LargestRise + RiseTolerance ||
			(KnotIndex == 0 && bStartIsRaised) || (KnotIndex == StepCount && bEndIsRaised);
		if (bIsTooSteep)
		{
			OutFailures.Add({
				EShieldRailRefusal::TooSteep, FMath::Max(0.0, Step * (KnotIndex - 0.5)),
				FMath::Min(Length, Step * (KnotIndex + 0.5))
			});
		}
	}
	Heights[0] = StartHeight.Get(Heights[0]);
	Heights.Last() = EndHeight.Get(Heights.Last());
	InOutCurve.Knots.Reset();
	for (int32 KnotIndex = 0; KnotIndex <= StepCount; ++KnotIndex)
	{
		InOutCurve.Knots.Add({Step * KnotIndex, Heights[KnotIndex], Grounds[KnotIndex]});
	}
	MergeFailures(OutFailures);
}

void ShieldRailPaths::FindBlockedParts(
	const FShieldRailCurve& Curve, const TArray<FShieldRailObstacle>& BlockedAreas, const double Clearance,
	TArray<FShieldRailFailure>& OutFailures)
{
	const double Length = Curve.GetLength();
	const int32 StepCount = FMath::Max(1, FMath::CeilToInt32(Length / ShieldRailPathsPrivate::BlockedStep));
	const double Step = Length / StepCount;
	// Most of a map is nowhere near the curve.
	TArray<const FShieldRailObstacle*> NearAreas;
	for (const FShieldRailObstacle& Area : BlockedAreas)
	{
		if (Curve.GetGapTo(Area.BoundsCentre) <= Area.BoundsRadius + Clearance)
		{
			NearAreas.Add(&Area);
		}
	}
	for (int32 StepIndex = 0; StepIndex <= StepCount && not NearAreas.IsEmpty(); ++StepIndex)
	{
		const FVector2D Point = Curve.GetPoint(Step * StepIndex);
		const bool bIsBlocked = NearAreas.ContainsByPredicate([&Point, Clearance](const FShieldRailObstacle* Area)
		{
			return Area->GetIsWithin(Point, Clearance);
		});
		if (bIsBlocked)
		{
			OutFailures.Add({
				EShieldRailRefusal::Blocked, FMath::Max(0.0, Step * (StepIndex - 0.5)),
				FMath::Min(Length, Step * (StepIndex + 0.5))
			});
		}
	}
	MergeFailures(OutFailures);
}

void ShieldRailPaths::MergeFailures(TArray<FShieldRailFailure>& InOutFailures)
{
	for (int32 FailureIndex = InOutFailures.Num() - 1; FailureIndex >= 1; --FailureIndex)
	{
		FShieldRailFailure& Previous = InOutFailures[FailureIndex - 1];
		const FShieldRailFailure& Failure = InOutFailures[FailureIndex];
		if (Previous.Reason == Failure.Reason && Failure.StartDistance >= Previous.StartDistance &&
			Failure.StartDistance - Previous.EndDistance < 1.0)
		{
			Previous.EndDistance = FMath::Max(Previous.EndDistance, Failure.EndDistance);
			InOutFailures.RemoveAt(FailureIndex);
		}
	}
}

bool ShieldRailPaths::GetDoJunctionBendsFit(
	const FShieldRailNetwork& Network, const int32 TrackId, const TArray<FShieldRailObstacle>& BlockedAreas)
{
	const FShieldRailJunctionSolver Solver(Network);
	TSet<int32> NodeIds;
	for (const FShieldRailStretch& Stretch : Network.GetStretches())
	{
		if (Stretch.TrackId == TrackId)
		{
			NodeIds.Add(Stretch.StartNodeId);
			NodeIds.Add(Stretch.EndNodeId);
		}
	}
	const auto GetIsOnTrack = [&Network, TrackId](const FShieldRailArm& Arm)
	{
		const FShieldRailStretch* Stretch = Network.FindStretch(Arm.End.StretchId);
		return Stretch != nullptr && Stretch->TrackId == TrackId;
	};
	for (const int32 NodeId : NodeIds)
	{
		const FShieldRailJunction* Junction = Solver.FindJunction(NodeId);
		if (Junction == nullptr)
		{
			continue;
		}
		for (const FShieldRailRoute& Route : Junction->Routes)
		{
			const bool bIsNew = GetIsOnTrack(Junction->GetArms()[Route.FirstArm]) ||
				GetIsOnTrack(Junction->GetArms()[Route.SecondArm]);
			if (Route.GetIsStraightOn() || not bIsNew)
			{
				continue;
			}
			TArray<FShieldRailFailure> Failures;
			FindBlockedParts(Route.Curve, BlockedAreas, BendClearance, Failures);
			if (not Failures.IsEmpty())
			{
				return false;
			}
		}
	}
	return true;
}

namespace ShieldRailPathsPrivate
{
	/** @brief One try at a dragged track, and which of its joins is in the way when it did not work out. */
	struct FDragTry
	{
		FShieldRailTrackPlan Plan;
		// As they were found; a plan that stops halfway has lost one.
		FShieldRailJoin StartJoin;
		FShieldRailJoin EndJoin;
		bool bWentRound = false;
		bool bIsStartInTheWay = false;
		bool bIsEndInTheWay = false;

		bool GetIsComplete() const { return Plan.GetIsAllowed() && not Plan.bStopsAtObstacle; }
	};

	/** Which track a detour stays clear of. */
	enum class ETrackAvoidance : uint8
	{
		None,
		// All but what the line crosses anyway.
		NotCrossed,
		All
	};

	/** @brief Turns a line whose ends are joined already into track; one instance per try. */
	class FDragPlanner
	{
	public:
		FDragPlanner(const FShieldRailNetwork& Network, const FShieldRailTerrain& Terrain, const ETrackAvoidance Avoidance)
			: M_Network(Network)
			, M_Terrain(Terrain)
			, M_Avoidance(Avoidance)
		{
		}

		FDragTry Try(const FLine& DraggedLine, double SnapDistance);

	private:
		const FShieldRailNetwork& M_Network;
		const FShieldRailTerrain& M_Terrain;
		const ETrackAvoidance M_Avoidance;
		FPlatformRun M_StartRun;
		FPlatformRun M_EndRun;
		FDragTry M_Try;

		static double GetLockedLength(const FShieldRailJoin& Join, const FPlatformRun& Run);
		bool MakeCurve(const FLine& DraggedLine, double SnapDistance);
		TArray<FShieldRailFailure> GetBlockedParts() const;
		void TakeEndsOffObstacles();
		void GoRoundObstacles();
		void StopAtObstacle(double FreeLength);
		void FindTightBends();
		void AddToNetwork();
	};

	double FDragPlanner::GetLockedLength(const FShieldRailJoin& Join, const FPlatformRun& Run)
	{
		constexpr double JointLock = 100.0;
		if (Run.Platform != nullptr)
		{
			// Until the gravel is clear of the platform.
			return Run.Length + ShieldRailDetour::Clearance + BlockedStep;
		}
		if (Join.Kind == EShieldRailJoinKind::Track)
		{
			return ShieldRailDetour::JunctionLock;
		}
		return Join.GetIsJoined() ? JointLock : 0.0;
	}

	bool FDragPlanner::MakeCurve(const FLine& DraggedLine, const double SnapDistance)
	{
		FShieldRailTrackPlan& Plan = M_Try.Plan;
		FShieldRailSmoothing Smoothing;
		FLine Line = DraggedLine;
		if (SnapDistance > 0.0)
		{
			Line = SimplifyLine(Line, Smoothing.LineTolerance);
			const FShieldRailJunctionSolver Solver(M_Network);
			JoinEnd(Solver, SnapDistance, true, Line, Smoothing, Plan);
			JoinEnd(Solver, SnapDistance, false, Line, Smoothing, Plan);
		}
		M_StartRun = GetPlatformRun(M_Terrain, Plan.StartJoin, Line[0], Smoothing.StartYaw);
		const TOptional<double> BackYaw = Smoothing.EndYaw.IsSet()
			                                  ? TOptional<double>(Smoothing.EndYaw.GetValue() + UE_DOUBLE_PI)
			                                  : TOptional<double>();
		M_EndRun = GetPlatformRun(M_Terrain, Plan.EndJoin, Line.Last(), BackYaw);
		if (not MakeCurveFromPlatforms(Line, Smoothing, M_StartRun, M_EndRun, Plan))
		{
			Plan.Refusal = EShieldRailRefusal::TooShort;
			return false;
		}
		return true;
	}

	TArray<FShieldRailFailure> FDragPlanner::GetBlockedParts() const
	{
		TArray<FShieldRailFailure> Failures;
		FindBlockedPartsPastPlatforms(M_Try.Plan.Curve, M_Terrain.BlockedAreas, M_StartRun, M_EndRun, Failures);
		return Failures;
	}

	/** An end in the open that was dragged onto an obstacle stops before it. */
	void FDragPlanner::TakeEndsOffObstacles()
	{
		constexpr double EndTolerance = 1.0;
		FShieldRailTrackPlan& Plan = M_Try.Plan;
		FShieldRailClearances Clearances;
		Clearances.Add(M_Terrain.BlockedAreas, ShieldRailDetour::Clearance);
		const TArray<FVector2D> Blocked = Clearances.GetBlockedParts(Plan.Curve);
		if (Blocked.IsEmpty())
		{
			return;
		}
		const double Length = Plan.Curve.GetLength();
		const bool bCutsStart = not Plan.StartJoin.GetIsJoined() && Blocked[0].X < EndTolerance;
		const bool bCutsEnd = not Plan.EndJoin.GetIsJoined() && Blocked.Last().Y > Length - EndTolerance;
		const double From = bCutsStart ? Blocked[0].Y : 0.0;
		const double To = bCutsEnd ? Blocked.Last().X : Length;
		if ((bCutsStart || bCutsEnd) && To - From >= ShieldRailRules::ShortestTrack)
		{
			Plan.Curve = Plan.Curve.GetPart(From, To);
		}
	}

	/** Keeps the part of the track before the first obstacle that it cannot get past. */
	void FDragPlanner::StopAtObstacle(const double FreeLength)
	{
		constexpr double ShortestRest = 1200.0;
		FShieldRailTrackPlan& Plan = M_Try.Plan;
		if (FreeLength < GetLockedLength(Plan.StartJoin, M_StartRun) + ShortestRest)
		{
			return;
		}
		Plan.Curve = Plan.Curve.GetPart(0.0, FreeLength);
		Plan.EndJoin = FShieldRailJoin();
		Plan.bStopsAtObstacle = true;
		M_EndRun = FPlatformRun();
	}

	void FDragPlanner::GoRoundObstacles()
	{
		FShieldRailTrackPlan& Plan = M_Try.Plan;
		TakeEndsOffObstacles();
		FShieldRailDetourRules Rules;
		Rules.StartLocked = GetLockedLength(Plan.StartJoin, M_StartRun);
		Rules.EndLocked = GetLockedLength(Plan.EndJoin, M_EndRun);
		Rules.bCanTurnStart = not Plan.StartJoin.GetIsJoined();
		Rules.bCanTurnEnd = not Plan.EndJoin.GetIsJoined();
		FShieldRailClearances Clearances;
		Clearances.Add(M_Terrain.BlockedAreas, ShieldRailDetour::Clearance);
		if (M_Avoidance != ETrackAvoidance::None)
		{
			Clearances.AddTrack(M_Network, Plan.Curve, M_Avoidance == ETrackAvoidance::All);
		}
		const double Length = Plan.Curve.GetLength();
		for (const FShieldRailFailure& Failure : GetBlockedParts())
		{
			M_Try.bIsStartInTheWay |= Plan.StartJoin.GetIsJoined() && Failure.StartDistance < Rules.StartLocked;
			M_Try.bIsEndInTheWay |= Plan.EndJoin.GetIsJoined() && Failure.EndDistance > Length - Rules.EndLocked;
		}
		double FreeLength = 0.0;
		if (Rules.StartLocked + Rules.EndLocked < Length &&
			not ShieldRailDetour::GoRound(Clearances, Rules, Plan.Curve, FreeLength))
		{
			StopAtObstacle(FreeLength);
		}
		M_Try.bWentRound = true;
		FindTightBends();
	}

	/** Looks for bends that are too tight again, after the curve was changed. */
	void FDragPlanner::FindTightBends()
	{
		constexpr double RadiusTolerance = 0.995;
		FShieldRailTrackPlan& Plan = M_Try.Plan;
		Plan.Failures.Reset();
		double Distance = 0.0;
		for (const FShieldRailSegment& Segment : Plan.Curve.Segments)
		{
			if (FMath::Abs(Segment.Curvature) * ShieldRailKit::SmallestRadius * RadiusTolerance > 1.0)
			{
				Plan.Failures.Add({EShieldRailRefusal::TooTight, Distance, Distance + Segment.Length});
			}
			Distance += Segment.Length;
		}
	}

	void FDragPlanner::AddToNetwork()
	{
		FShieldRailTrackPlan& Plan = M_Try.Plan;
		FShieldRailNewTrack NewTrack;
		NewTrack.StartJoin = Plan.StartJoin;
		NewTrack.EndJoin = Plan.EndJoin;
		Plan.Network = M_Network;
		Plan.Refusal = Plan.Network.AddTrack(Plan.Curve, NewTrack, Plan.TrackId);
		if (not Plan.GetIsAllowed())
		{
			return;
		}
		if (not ShieldRailPaths::GetDoJunctionBendsFit(Plan.Network, Plan.TrackId, M_Terrain.BlockedAreas))
		{
			Plan.Refusal = EShieldRailRefusal::Blocked;
			M_Try.bIsStartInTheWay |= Plan.StartJoin.Kind == EShieldRailJoinKind::Track;
			M_Try.bIsEndInTheWay |= Plan.EndJoin.Kind == EShieldRailJoinKind::Track;
			return;
		}
		TArray<FShieldRailTrackRange> Slabs;
		const double Length = Plan.Curve.GetLength();
		if (M_StartRun.Length > 0.0)
		{
			Slabs.Add(FShieldRailTrackRange{EShieldRailRangeKind::Slab, 0.0, M_StartRun.Length});
		}
		if (M_EndRun.Length > 0.0)
		{
			Slabs.Add(FShieldRailTrackRange{EShieldRailRangeKind::Slab, Length - M_EndRun.Length, Length});
		}
		if (not Slabs.IsEmpty())
		{
			Plan.Network.SetTrackRanges(Plan.TrackId, Slabs);
		}
	}

	FDragTry FDragPlanner::Try(const FLine& DraggedLine, const double SnapDistance)
	{
		FShieldRailTrackPlan& Plan = M_Try.Plan;
		const bool bHasCurve = MakeCurve(DraggedLine, SnapDistance);
		M_Try.StartJoin = Plan.StartJoin;
		M_Try.EndJoin = Plan.EndJoin;
		if (not bHasCurve)
		{
			return M_Try;
		}
		if (not GetBlockedParts().IsEmpty())
		{
			GoRoundObstacles();
		}
		Plan.Failures.Append(GetBlockedParts());
		ShieldRailPaths::SetHeights(
			M_Terrain, GetJoinedHeight(M_Network, Plan.StartJoin), GetJoinedHeight(M_Network, Plan.EndJoin), Plan.Curve,
			Plan.Failures);
		if (Plan.Refusal == EShieldRailRefusal::None && not Plan.Failures.IsEmpty())
		{
			Plan.Refusal = Plan.Failures[0].Reason;
		}
		if (Plan.GetIsAllowed())
		{
			AddToNetwork();
		}
		return M_Try;
	}

	bool GetDoesCrossTrack(const FShieldRailNetwork& Network, const FShieldRailCurve& Curve)
	{
		return Network.GetStretches().ContainsByPredicate([&Curve](const FShieldRailStretch& Stretch)
		{
			return not FShieldRailCurve::GetCrossings(Curve, Stretch.Curve).IsEmpty();
		});
	}

	/** @brief Tries a line clear of other track first; where that is impossible it may cross track. */
	FDragTry TryLine(
		const FShieldRailNetwork& Network, const FLine& Line, const FShieldRailTerrain& Terrain, const double SnapDistance)
	{
		FDragTry First = FDragPlanner(Network, Terrain, ETrackAvoidance::NotCrossed).Try(Line, SnapDistance);
		if (First.GetIsComplete() || not First.bWentRound || Network.GetStretches().IsEmpty())
		{
			return First;
		}
		FDragTry Second = FDragPlanner(Network, Terrain, ETrackAvoidance::None).Try(Line, SnapDistance);
		if (Second.GetIsComplete() || (Second.Plan.GetIsAllowed() && not First.Plan.GetIsAllowed()))
		{
			return Second;
		}
		if (First.Plan.Refusal != EShieldRailRefusal::Blocked || not GetDoesCrossTrack(Network, First.Plan.Curve))
		{
			return First;
		}
		// The shortest way round met track where no crossing fits; the other side may be free.
		FDragTry Third = FDragPlanner(Network, Terrain, ETrackAvoidance::All).Try(Line, SnapDistance);
		return Third.GetIsComplete() ? Third : First;
	}

	/** Moves the end of a line along the track that it joins. @return Whether that track goes on there. */
	bool SlideEnd(const FShieldRailNetwork& Network, const FShieldRailJoin& Join, const double Shift, FVector2D& OutEnd)
	{
		if (Join.Kind != EShieldRailJoinKind::Track)
		{
			return false;
		}
		const double Distance = Join.TrackDistance + Shift;
		const FShieldRailTrack* Track = Network.FindTrack(Join.TrackId);
		if (Track == nullptr || Distance < 0.0 || Distance > Track->Length)
		{
			return false;
		}
		const FShieldRailStretch* Stretch = Network.FindStretchOnTrack(Join.TrackId, Distance);
		if (Stretch == nullptr)
		{
			return false;
		}
		OutEnd = Stretch->Curve.GetPoint(Distance - Stretch->TrackStart);
		return true;
	}

	/** Slides the joins that something is in the way of along their track until the line fits. */
	bool TrySlidingJoins(
		const FShieldRailNetwork& Network, const FLine& Line, const FShieldRailTerrain& Terrain,
		const double SnapDistance, const FDragTry& First, FDragTry& OutTry)
	{
		constexpr double Shifts[] = {600.0, -600.0, 1200.0, -1200.0, 2000.0, -2000.0, 3000.0, -3000.0};
		for (const double Shift : Shifts)
		{
			FLine Slid = Line;
			const bool bHasStartMoved =
				First.bIsStartInTheWay && SlideEnd(Network, First.StartJoin, Shift, Slid[0]);
			const bool bHasEndMoved = First.bIsEndInTheWay && SlideEnd(Network, First.EndJoin, Shift, Slid.Last());
			if (not bHasStartMoved && not bHasEndMoved)
			{
				continue;
			}
			OutTry = TryLine(Network, Slid, Terrain, SnapDistance);
			if (OutTry.GetIsComplete())
			{
				return true;
			}
		}
		return false;
	}
}

FShieldRailTrackPlan ShieldRailPaths::PlanDraggedTrack(
	const FShieldRailNetwork& Network, const TArray<FVector2D>& Points, const FShieldRailTerrain& Terrain,
	const double SnapDistance)
{
	using namespace ShieldRailPathsPrivate;
	const TArray<FVector2D> Line = RemoveRepeatedPoints(Points);
	if (Line.Num() < 2)
	{
		FShieldRailTrackPlan Plan;
		Plan.Refusal = EShieldRailRefusal::TooShort;
		return Plan;
	}
	const FDragTry First = TryLine(Network, Line, Terrain, SnapDistance);
	if (First.GetIsComplete())
	{
		return First.Plan;
	}
	FDragTry Slid;
	if (TrySlidingJoins(Network, Line, Terrain, SnapDistance, First, Slid))
	{
		return Slid.Plan;
	}
	const bool bLosesItsJoin = First.Plan.bStopsAtObstacle && not First.Plan.StartJoin.GetIsJoined();
	if (not bLosesItsJoin)
	{
		return First.Plan;
	}
	// Only the end was joined; laid from there, the part that fits is of use.
	FLine Reversed = Line;
	Algo::Reverse(Reversed);
	const FDragTry FromEnd = TryLine(Network, Reversed, Terrain, SnapDistance);
	return FromEnd.Plan.GetIsAllowed() && FromEnd.Plan.StartJoin.GetIsJoined() ? FromEnd.Plan : First.Plan;
}
