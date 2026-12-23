// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ForgeMeltRoute.h"

#include "Algo/BinarySearch.h"
#include "ForgeMeltRouteGround.h"
#include "ForgeMeltRouteStairs.h"

namespace ForgeMeltRoutePrivate
{
	using namespace ForgeMeltRouteRules;

	// Knots nearer together than this are one.
	constexpr double SmallestKnotGap = 1.0;

	/** The bed limits and wishes at the knots of one flow channel. */
	struct FFlowProfile
	{
		TArray<double> Distances;
		TArray<double> Ground;
		TArray<double> Wanted;
		TArray<double> Highest;
		TArray<double> Needed;
	};

	/** A rule that may keep a stair away, and what the player is told then. */
	struct FStairCause
	{
		EForgeMeltIgnoredRule Rule = EForgeMeltIgnoredRule::None;
		EForgeMeltRefusal Refusal = EForgeMeltRefusal::None;
	};

	FForgeMeltKnot GetKnotAt(const TArray<FForgeMeltKnot>& Knots, const double Distance)
	{
		if (Knots.IsEmpty())
		{
			return FForgeMeltKnot();
		}
		const int32 NextIndex = Algo::LowerBoundBy(Knots, Distance, &FForgeMeltKnot::Distance);
		if (NextIndex == 0)
		{
			return Knots[0];
		}
		if (NextIndex >= Knots.Num())
		{
			return Knots.Last();
		}
		const FForgeMeltKnot& Previous = Knots[NextIndex - 1];
		const FForgeMeltKnot& Next = Knots[NextIndex];
		const double Alpha = (Distance - Previous.Distance) /
			FMath::Max(Next.Distance - Previous.Distance, UE_DOUBLE_SMALL_NUMBER);
		return {Distance, FMath::Lerp(Previous.Bed, Next.Bed, Alpha), FMath::Lerp(Previous.Ground, Next.Ground, Alpha)};
	}

	TArray<FVector2D> GetStraights(const FForgeMeltCurve& Curve)
	{
		TArray<FVector2D> Straights;
		double SegmentStart = 0.0;
		for (const FForgeMeltSegment& Segment : Curve.Segments)
		{
			const double SegmentEnd = SegmentStart + Segment.Length;
			if (Segment.GetIsBend())
			{
				SegmentStart = SegmentEnd;
				continue;
			}
			if (not Straights.IsEmpty() && FMath::Abs(Straights.Last().Y - SegmentStart) < SameSpot)
			{
				Straights.Last().Y = SegmentEnd;
			}
			else
			{
				Straights.Add(FVector2D(SegmentStart, SegmentEnd));
			}
			SegmentStart = SegmentEnd;
		}
		return Straights;
	}

	/** @return The knots of a flow channel along the line: its ends, the rims of its pools and the stations between. */
	TArray<double> GetFlowDistances(const FForgeMeltRouteGround& Ground, const double From, const double To)
	{
		constexpr double PoolRadius = ForgeMeltKit::PoolRadius;
		const bool bHasRims = To - From > 2.0 * (PoolRadius + SmallestKnotGap);
		const double Rims[] = {From + PoolRadius, To - PoolRadius};
		int32 RimIndex = bHasRims ? 0 : 2;
		TArray<double> Distances;
		Distances.Add(From);
		for (int32 StationIndex = Ground.GetIndexBefore(From) + 1; StationIndex <= Ground.EndIndex; ++StationIndex)
		{
			const double Station = Ground.Distances[StationIndex];
			if (Station >= To - SmallestKnotGap)
			{
				break;
			}
			if (Station <= From + SmallestKnotGap)
			{
				continue;
			}
			while (RimIndex < 2 && Rims[RimIndex] < Station - SmallestKnotGap)
			{
				Distances.Add(Rims[RimIndex++]);
			}
			const bool bIsAtRim = RimIndex < 2 && FMath::Abs(Rims[RimIndex] - Station) <= SmallestKnotGap;
			Distances.Add(bIsAtRim ? Rims[RimIndex++] : Station);
		}
		while (RimIndex < 2)
		{
			Distances.Add(Rims[RimIndex++]);
		}
		Distances.Add(To);
		return Distances;
	}

	/** Brings a bed that starts high over the ground down to it over some length instead of at once. */
	void AddStartFade(const double StartBed, FFlowProfile& InOutProfile)
	{
		constexpr double FadeLength = 1200.0;
		const double LevelEnd = InOutProfile.Distances[0] + ForgeMeltKit::PoolRadius;
		const int32 FirstIndex = InOutProfile.Distances.IndexOfByPredicate([LevelEnd](const double Distance)
		{
			return Distance > LevelEnd + SameSpot;
		});
		if (FirstIndex == INDEX_NONE)
		{
			return;
		}
		const double StartHeight = FMath::Max(0.0, StartBed - InOutProfile.Wanted[FirstIndex]);
		for (int32 KnotIndex = FirstIndex; KnotIndex < InOutProfile.Distances.Num(); ++KnotIndex)
		{
			const double Alpha = (InOutProfile.Distances[KnotIndex] - LevelEnd) / FadeLength;
			InOutProfile.Wanted[KnotIndex] += StartHeight * FMath::Max(0.0, 1.0 - Alpha);
		}
	}

	/** @param EndBed Level of the pool it ends in; unset at the end of the line. */
	FFlowProfile MakeFlowProfile(
		const FForgeMeltRouteGround& Ground, const FForgeMeltFlowReach& Reach, const double To,
		const TOptional<double>& EndBed)
	{
		FFlowProfile Profile;
		Profile.Distances = GetFlowDistances(Ground, Reach.Start, To);
		const int32 KnotCount = Profile.Distances.Num();
		double HighestBed = Reach.StartBed;
		for (const double Distance : Profile.Distances)
		{
			const double GroundHeight = Ground.GetValue(Ground.Centre, Distance);
			HighestBed = FMath::Min(HighestBed, GroundHeight + ForgeMeltRules::LargestPierHeight);
			if (EndBed.IsSet() && Distance >= To - ForgeMeltKit::PoolRadius - SameSpot)
			{
				HighestBed = FMath::Min(HighestBed, EndBed.GetValue());
			}
			Profile.Ground.Add(GroundHeight);
			Profile.Highest.Add(HighestBed);
			Profile.Needed.Add(Ground.GetValue(Ground.Top, Distance) - FlowAllowance);
			Profile.Wanted.Add(Ground.GetValue(Ground.Smooth, Distance));
		}
		// Metal cannot rise: the highest ground that is still to come sets the level before it. That bridges the dips.
		if (EndBed.IsSet())
		{
			Profile.Wanted.Last() = FMath::Max(Profile.Wanted.Last(), EndBed.GetValue());
		}
		for (int32 KnotIndex = KnotCount - 2; KnotIndex >= 0; --KnotIndex)
		{
			const double Step = Profile.Distances[KnotIndex + 1] - Profile.Distances[KnotIndex];
			Profile.Wanted[KnotIndex] = FMath::Max(Profile.Wanted[KnotIndex], Profile.Wanted[KnotIndex + 1]);
			Profile.Needed[KnotIndex] = FMath::Max(Profile.Needed[KnotIndex], Profile.Needed[KnotIndex + 1]);
			Profile.Highest[KnotIndex] = FMath::Min(
				Profile.Highest[KnotIndex], Profile.Highest[KnotIndex + 1] + LargestFall * Step);
		}
		AddStartFade(Reach.StartBed, Profile);
		return Profile;
	}

	void AddTooHighParts(const FForgeMeltRoutePart& Part, TArray<FForgeMeltFailure>& OutFailures)
	{
		constexpr double Rounding = 1.0;
		constexpr double HalfStation = StationStep * 0.5;
		bool bIsGoingOn = false;
		for (const FForgeMeltKnot& Knot : Part.Knots)
		{
			if (Knot.Bed - Knot.Ground <= ForgeMeltRules::LargestPierHeight + Rounding)
			{
				bIsGoingOn = false;
				continue;
			}
			const double Distance = Part.LineStart + Knot.Distance;
			if (not bIsGoingOn)
			{
				OutFailures.Add({EForgeMeltRefusal::TooHigh, FMath::Max(Part.LineStart, Distance - HalfStation), Distance});
			}
			OutFailures.Last().EndDistance = FMath::Min(Part.LineEnd, Distance + HalfStation);
			bIsGoingOn = true;
		}
	}

	FForgeMeltRoutePart MakeFlowPart(
		const FForgeMeltRouteGround& Ground, const FForgeMeltFlowReach& Reach, const double To,
		const TOptional<double>& EndBed)
	{
		const FFlowProfile Profile = MakeFlowProfile(Ground, Reach, To, EndBed);
		FForgeMeltRoutePart Part;
		Part.LineStart = Reach.Start;
		Part.LineEnd = To;
		double LowestBed = Reach.StartBed;
		double WantedBed = Reach.StartBed;
		for (int32 KnotIndex = 0; KnotIndex < Profile.Distances.Num(); ++KnotIndex)
		{
			const double Distance = Profile.Distances[KnotIndex];
			double Bed = Reach.StartBed;
			if (Distance > Reach.Start + ForgeMeltKit::PoolRadius + SameSpot)
			{
				const double Fall = LargestFall * (Distance - Profile.Distances[KnotIndex - 1]);
				LowestBed = FMath::Max(LowestBed - Fall, FMath::Min(Profile.Needed[KnotIndex], LowestBed));
				WantedBed = FMath::Max(WantedBed - Fall, FMath::Min(Profile.Wanted[KnotIndex], WantedBed));
				Bed = FMath::Max(LowestBed, FMath::Min(WantedBed, Profile.Highest[KnotIndex]));
				Bed = FMath::Min(Bed, Part.Knots.Last().Bed);
			}
			if (EndBed.IsSet() && Distance >= To - ForgeMeltKit::PoolRadius - SameSpot)
			{
				Bed = EndBed.GetValue();
			}
			Part.Knots.Add({Distance - Reach.Start, Bed, Profile.Ground[KnotIndex]});
		}
		return Part;
	}

	/** A flow channel over ground it cannot climb, only for the preview: it lies on the ground, uphill too. */
	FForgeMeltRoutePart MakeRefusedPart(
		const FForgeMeltRouteGround& Ground, const FForgeMeltFlowReach& Reach, const double To)
	{
		FForgeMeltRoutePart Part;
		Part.LineStart = Reach.Start;
		Part.LineEnd = To;
		double Bed = Reach.StartBed;
		for (const double Distance : GetFlowDistances(Ground, Reach.Start, To))
		{
			if (Distance > Reach.Start)
			{
				Bed = Reach.GetIsReached(Ground, Distance)
					      ? Reach.GetHighestBed(Ground, Distance)
					      : FMath::Max(Ground.GetValue(Ground.Smooth, Distance), Bed - LargestFall * StationStep);
			}
			Part.Knots.Add({Distance - Reach.Start, Bed, Ground.GetValue(Ground.Centre, Distance)});
		}
		return Part;
	}

	FForgeMeltRoutePart MakeStairPart(const FForgeMeltRouteGround& Ground, const FForgeMeltStairPlace& Place)
	{
		FForgeMeltRoutePart Part;
		Part.Kind = EForgeMeltChannelKind::Stair;
		Part.LineStart = Place.LineStart;
		Part.LineEnd = Place.LineEnd;
		Part.StepCount = Place.StepCount;
		const double Length = Place.LineEnd - Place.LineStart;
		const auto AddKnot = [&Part, &Ground, &Place, Length](const double Distance)
		{
			Part.Knots.Add({
				Distance, FMath::Lerp(Place.FootBed, Place.HeadBed, Distance / Length),
				Ground.GetValue(Ground.Centre, Place.LineStart + Distance)
			});
		};
		AddKnot(0.0);
		for (int32 StepIndex = 0; StepIndex < Place.StepCount; ++StepIndex)
		{
			AddKnot(ForgeMeltKit::PoolRadius + ForgeMeltKit::StairFootLength +
				ForgeMeltKit::StepSpacing * (StepIndex + 0.5));
		}
		AddKnot(Length);
		return Part;
	}

	/** @return Where the ground past a blocked spot has stopped rising, with room for a flow channel on both sides. */
	double GetHillTop(const FForgeMeltRouteGround& Ground, const FForgeMeltFlowReach& Reach)
	{
		constexpr double LevelLength = 600.0;
		const int32 FirstIndex = FMath::Max(
			Reach.BlockIndex, Ground.GetIndexAfter(Reach.Start + ForgeMeltRules::ShortestFlowChannel));
		for (int32 StationIndex = FirstIndex; StationIndex <= Ground.EndIndex; ++StationIndex)
		{
			const double Distance = Ground.Distances[StationIndex];
			if (Ground.Length - Distance < ForgeMeltRules::ShortestFlowChannel)
			{
				break;
			}
			if (Ground.GetHighest(Ground.Top, Distance, Distance + LevelLength) <= Ground.Top[StationIndex] + FlowAllowance)
			{
				return Distance;
			}
		}
		return Ground.Length;
	}

	/**
	 * @brief Finds a stair, and when none fits, which rule is to blame.
	 * @param OutPlace The stair, also one that breaks the rule to blame, when there is one.
	 * @param OutRefusal Why it cannot stand there; none when it can.
	 * @return Whether there is a place to show.
	 */
	bool FindStair(
		const FForgeMeltRouteGround& Ground, const FForgeMeltFlowReach& Reach, FForgeMeltStairSettings Settings,
		FForgeMeltStairPlace& OutPlace, EForgeMeltRefusal& OutRefusal)
	{
		OutRefusal = EForgeMeltRefusal::None;
		Settings.IgnoredRule = EForgeMeltIgnoredRule::None;
		if (FForgeMeltStairSearch(Ground, Reach, Settings).FindBest(OutPlace))
		{
			return true;
		}
		if (Ground.Length - Reach.Start < ForgeMeltRoute::GetStairLength(ForgeMeltRules::SmallestStepCount))
		{
			OutRefusal = EForgeMeltRefusal::TooShort;
			return false;
		}
		const FStairCause Causes[] = {
			{EForgeMeltIgnoredRule::StraightLine, EForgeMeltRefusal::StairOnBend},
			{EForgeMeltIgnoredRule::PartLengths, EForgeMeltRefusal::TooShort},
			{EForgeMeltIgnoredRule::PoolRoom, EForgeMeltRefusal::NoRoomForPool}
		};
		for (const FStairCause& Cause : Causes)
		{
			Settings.IgnoredRule = Cause.Rule;
			if (FForgeMeltStairSearch(Ground, Reach, Settings).FindBest(OutPlace))
			{
				OutRefusal = Cause.Refusal;
				return true;
			}
		}
		OutRefusal = EForgeMeltRefusal::TooSteep;
		return false;
	}

	void AddStairFailure(
		const EForgeMeltRefusal Refusal, const double FlowStart, const FForgeMeltStairPlace& Place,
		const double LineLength, TArray<FForgeMeltFailure>& OutFailures)
	{
		if (Refusal == EForgeMeltRefusal::None)
		{
			return;
		}
		if (Refusal != EForgeMeltRefusal::TooShort)
		{
			OutFailures.Add({Refusal, Place.LineStart, Place.LineEnd});
			return;
		}
		// The stair is fine, the flow channel before or after it is not.
		const double Before = Place.LineStart - FlowStart;
		if (Before > SameSpot && Before < ForgeMeltRules::ShortestFlowChannel)
		{
			OutFailures.Add({Refusal, FlowStart, Place.LineStart});
		}
		const double After = LineLength - Place.LineEnd;
		if (After > SameSpot && After < ForgeMeltRules::ShortestFlowChannel)
		{
			OutFailures.Add({Refusal, Place.LineEnd, LineLength});
		}
	}

	void AddFlowPart(
		const FForgeMeltRouteGround& Ground, const FForgeMeltFlowReach& Reach, const double To,
		const TOptional<double>& EndBed, FForgeMeltRoute& OutRoute)
	{
		OutRoute.Parts.Add(MakeFlowPart(Ground, Reach, To, EndBed));
		AddTooHighParts(OutRoute.Parts.Last(), OutRoute.Failures);
	}

	/** Covers the stretch up to the hill top with a refused channel. @return Where it ends. */
	double AddRefusedPart(
		const FForgeMeltRouteGround& Ground, const FForgeMeltFlowReach& Reach, const EForgeMeltRefusal Refusal,
		FForgeMeltRoute& OutRoute)
	{
		const double HillTop = GetHillTop(Ground, Reach);
		const double BlockStart = FMath::Max(
			Reach.Start, Ground.Distances[Reach.BlockIndex] - ForgeMeltKit::PoolRadius);
		const double FailureStart = Refusal == EForgeMeltRefusal::TooShort ? Reach.Start : BlockStart;
		OutRoute.Failures.Add({Refusal, FMath::Min(FailureStart, HillTop), HillTop});
		OutRoute.Parts.Add(MakeRefusedPart(Ground, Reach, HillTop));
		return HillTop;
	}

	/** Lets the metal run from pool to pool, with a stair wherever the ground stops it. */
	FForgeMeltRoute PlanParts(
		const FForgeMeltRouteGround& Ground, const FForgeMeltStairSettings& Settings, const double StartBed)
	{
		FForgeMeltRoute Route;
		if (Ground.Length < ForgeMeltRules::ShortestFlowChannel)
		{
			Route.Failures.Add({EForgeMeltRefusal::TooShort, 0.0, Ground.Length});
		}
		double Start = 0.0;
		double Bed = StartBed;
		while (Start < Ground.Length - SameSpot)
		{
			const FForgeMeltFlowReach Reach(Ground, Start, Bed);
			if (Reach.BlockIndex == INDEX_NONE)
			{
				AddFlowPart(Ground, Reach, Ground.Length, TOptional<double>(), Route);
				break;
			}
			FForgeMeltStairPlace Place;
			EForgeMeltRefusal Refusal = EForgeMeltRefusal::None;
			if (not FindStair(Ground, Reach, Settings, Place, Refusal))
			{
				Start = AddRefusedPart(Ground, Reach, Refusal, Route);
				Bed = Route.Parts.Last().Knots.Last().Bed;
				continue;
			}
			if (Place.LineStart > Start + SameSpot)
			{
				AddFlowPart(Ground, Reach, Place.LineStart, Place.FootBed, Route);
			}
			AddStairFailure(Refusal, Start, Place, Ground.Length, Route.Failures);
			Route.Parts.Add(MakeStairPart(Ground, Place));
			Start = Place.LineEnd;
			Bed = Place.HeadBed;
		}
		return Route;
	}

	/** @return A level on the ground at the start of the line from which metal gets out of the first pool. */
	double GetFreeStartBed(const FForgeMeltRouteGround& Ground)
	{
		const double PoolGround = Ground.GetHighest(
			Ground.Top, 0.0, FMath::Min(ForgeMeltKit::PoolRadius, Ground.Length)) - FlowAllowance;
		return FMath::Max(Ground.Smooth[0], FMath::Min(PoolGround, Ground.Centre[0] + ForgeMeltRules::LargestGroundGap));
	}

	TArray<FForgeMeltObstacle> GetObstaclesNearLine(
		const FForgeMeltCurve& Curve, const TArray<FForgeMeltObstacle>& BlockedAreas)
	{
		const double HalfLength = Curve.GetLength() * 0.5;
		const FVector2D Middle = Curve.GetPoint(HalfLength);
		return BlockedAreas.FilterByPredicate([&Middle, HalfLength](const FForgeMeltObstacle& Area)
		{
			return FVector2D::Distance(Area.BoundsCentre, Middle) <=
				HalfLength + Area.BoundsRadius + ForgeMeltKit::PoolRadius;
		});
	}

	void AddBlockedChannel(
		const FForgeMeltCurve& Curve, const FForgeMeltRoutePart& Part, const TArray<FForgeMeltObstacle>& Areas,
		TArray<FForgeMeltFailure>& OutBlocked)
	{
		const double Clearance = Part.Kind == EForgeMeltChannelKind::Stair
			                         ? ForgeMeltKit::StairHalfWidth
			                         : ForgeMeltKit::FoundationHalfWidth;
		FVector2D From = Curve.GetPoint(Part.LineStart);
		for (double Distance = Part.LineStart; Distance < Part.LineEnd - SameSpot; Distance += StationStep)
		{
			const double NextDistance = FMath::Min(Distance + StationStep, Part.LineEnd);
			const FVector2D To = Curve.GetPoint(NextDistance);
			const bool bIsBlocked = Areas.ContainsByPredicate([&From, &To, Clearance](const FForgeMeltObstacle& Area)
			{
				return Area.GetIsStretchWithin(From, To, Clearance);
			});
			if (bIsBlocked)
			{
				OutBlocked.Add({EForgeMeltRefusal::Blocked, Distance, NextDistance});
			}
			From = To;
		}
	}

	/** Adds the stretches where a channel, a stair or a new pool between them touches a blocked area. */
	void AddBlockedParts(
		const FForgeMeltCurve& Curve, const TArray<FForgeMeltObstacle>& BlockedAreas, FForgeMeltRoute& InOutRoute)
	{
		const TArray<FForgeMeltObstacle> Areas = GetObstaclesNearLine(Curve, BlockedAreas);
		if (Areas.IsEmpty())
		{
			return;
		}
		TArray<FForgeMeltFailure> Blocked;
		for (int32 PartIndex = 0; PartIndex < InOutRoute.Parts.Num(); ++PartIndex)
		{
			const FForgeMeltRoutePart& Part = InOutRoute.Parts[PartIndex];
			AddBlockedChannel(Curve, Part, Areas, Blocked);
			const FVector2D PoolCentre = Curve.GetPoint(Part.LineEnd);
			const bool bIsPoolBlocked = PartIndex + 1 < InOutRoute.Parts.Num() &&
				Areas.ContainsByPredicate([&PoolCentre](const FForgeMeltObstacle& Area)
				{
					return not Area.Corners.IsEmpty() && Area.GetIsWithin(PoolCentre, ForgeMeltKit::PoolRadius);
				});
			if (bIsPoolBlocked)
			{
				Blocked.Add({
					EForgeMeltRefusal::Blocked, Part.LineEnd - ForgeMeltKit::PoolRadius,
					Part.LineEnd + ForgeMeltKit::PoolRadius
				});
			}
		}
		Blocked.StableSort([](const FForgeMeltFailure& First, const FForgeMeltFailure& Second)
		{
			return First.StartDistance < Second.StartDistance;
		});
		const int32 FirstBlocked = InOutRoute.Failures.Num();
		for (const FForgeMeltFailure& Stretch : Blocked)
		{
			const bool bGoesOn = InOutRoute.Failures.Num() > FirstBlocked &&
				Stretch.StartDistance <= InOutRoute.Failures.Last().EndDistance + SameSpot;
			if (not bGoesOn)
			{
				InOutRoute.Failures.Add(Stretch);
				continue;
			}
			double& EndDistance = InOutRoute.Failures.Last().EndDistance;
			EndDistance = FMath::Max(EndDistance, Stretch.EndDistance);
		}
	}
}

double ForgeMeltRoute::GetBed(const TArray<FForgeMeltKnot>& Knots, const double Distance)
{
	return ForgeMeltRoutePrivate::GetKnotAt(Knots, Distance).Bed;
}

double ForgeMeltRoute::GetGround(const TArray<FForgeMeltKnot>& Knots, const double Distance)
{
	return ForgeMeltRoutePrivate::GetKnotAt(Knots, Distance).Ground;
}

double ForgeMeltRoute::GetStairLength(const int32 StepCount)
{
	return 2.0 * ForgeMeltKit::PoolRadius + ForgeMeltKit::StairFootLength + ForgeMeltKit::StairHeadLength +
		ForgeMeltKit::StepSpacing * StepCount;
}

FForgeMeltRoute ForgeMeltRoute::PlanRoute(
	const FForgeMeltCurve& Curve, const FForgeMeltTerrain& Terrain, const TOptional<double>& StartBed)
{
	using namespace ForgeMeltRoutePrivate;
	const double Length = Curve.GetLength();
	if (Length < SmallestKnotGap)
	{
		FForgeMeltRoute Nothing;
		Nothing.Failures.Add({EForgeMeltRefusal::TooShort, 0.0, Length});
		return Nothing;
	}
	const FForgeMeltRouteGround Ground(Curve, Terrain);
	const double FirstBed = StartBed.IsSet() ? StartBed.GetValue() : GetFreeStartBed(Ground);
	FForgeMeltStairSettings Settings;
	Settings.Straights = GetStraights(Curve);
	FForgeMeltRoute Route = PlanParts(Ground, Settings, FirstBed);
	if (not Route.Failures.IsEmpty())
	{
		// The last climb may have too little room left for a stair; then the stair before it climbs all of it.
		Settings.bClimbsToEnd = true;
		FForgeMeltRoute OtherRoute = PlanParts(Ground, Settings, FirstBed);
		if (OtherRoute.Failures.IsEmpty())
		{
			Route = MoveTemp(OtherRoute);
		}
	}
	for (FForgeMeltRoutePart& Part : Route.Parts)
	{
		Part.Curve = Curve.GetPart(Part.LineStart, Part.LineEnd);
		// The heights are in the knots of the part.
		Part.Curve.Knots.Reset();
	}
	AddBlockedParts(Curve, Terrain.BlockedAreas, Route);
	Route.Failures.StableSort([](const FForgeMeltFailure& First, const FForgeMeltFailure& Second)
	{
		return First.StartDistance < Second.StartDistance;
	});
	return Route;
}
