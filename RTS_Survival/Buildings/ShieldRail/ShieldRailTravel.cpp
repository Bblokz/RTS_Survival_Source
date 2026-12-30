// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailTravel.h"

#include "ShieldRailNetwork.h"

namespace ShieldRailTravelPrivate
{
	constexpr double PointSpacing = 100.0;
	// How far before and after a junction its bend starts and ends.
	constexpr double BendLength = 800.0;
	constexpr double SmallestBendDegrees = 3.0;
	// The junctions have a bend for the same turns; see ShieldRailRules::LargestTurnDegrees.
	constexpr double LargestTurnDegrees = 100.0;
	// A turn is a little slower, so that a straight way wins between two that are as long.
	constexpr double TurnCostPerDegree = 5.0;
	constexpr double JunctionClearance = 700.0;
	// Past a switch before a car can go back over it, and what that costs next to the distance.
	constexpr double TurnBackRoom = 1000.0;
	constexpr double TurnBackCost = 2500.0;

	/** @brief A drive over one stretch. */
	struct FLeg
	{
		int32 StretchId = INDEX_NONE;
		double From = 0.0;
		double To = 0.0;
		// Drives back to where it began from there; not used when negative.
		double TurnsAt = -1.0;
	};

	/** @brief The best way found to one end of a stretch. */
	struct FReached
	{
		FShieldRailStretchEnd End;
		double Cost = 0.0;
		FLeg Leg;
		int32 Previous = INDEX_NONE;
		bool bIsDone = false;
	};

	bool GetIsBuilt(const FShieldRailNetwork& Network, const FShieldRailStretch& Stretch)
	{
		const FShieldRailTrack* Track = Network.FindTrack(Stretch.TrackId);
		return Track != nullptr && Track->bIsBuilt && Track->Source != EShieldRailTrackSource::Supply;
	}

	bool GetIsOpen(const FShieldRailNetwork& Network, const FShieldRailStretch& Stretch, const double From, const double To)
	{
		const double Low = FMath::Min(From, To);
		const double High = FMath::Max(From, To);
		return GetIsBuilt(Network, Stretch) &&
			not Network.GetCutsOnStretch(Stretch).ContainsByPredicate([Low, High](const FVector2D& Cut)
			{
				return Cut.X <= High && Cut.Y >= Low;
			});
	}

	/** @brief Dijkstra over the ends of the stretches; the direction of travel matters, because cars do not turn round. */
	class FSearch
	{
	public:
		FSearch(const FShieldRailNetwork& InNetwork, const FShieldRailSpot& InFrom, const FShieldRailSpot& InGoal)
			: Network(InNetwork), From(InFrom), Goal(InGoal)
		{
		}

		bool Run(TArray<FLeg>& OutLegs)
		{
			const FShieldRailStretch* Start = Network.FindStretch(From.StretchId);
			const FShieldRailStretch* End = Network.FindStretch(Goal.StretchId);
			if (Start == nullptr || End == nullptr)
			{
				return false;
			}
			if (Start == End && GetIsOpen(Network, *Start, From.Distance, Goal.Distance))
			{
				OutLegs = {{From.StretchId, From.Distance, Goal.Distance}};
				return true;
			}
			TryLeg(*Start, From.Distance, true, 0.0, INDEX_NONE);
			TryLeg(*Start, From.Distance, false, 0.0, INDEX_NONE);
			for (int32 Current = FindNext(); Current != INDEX_NONE && Reached[Current].Cost < BestCost; Current = FindNext())
			{
				Reached[Current].bIsDone = true;
				LeaveJunction(Current);
			}
			CollectLegs(OutLegs);
			return not OutLegs.IsEmpty();
		}

	private:
		const FShieldRailNetwork& Network;
		FShieldRailSpot From;
		FShieldRailSpot Goal;
		TArray<FReached> Reached;
		double BestCost = UE_DOUBLE_BIG_NUMBER;
		int32 BestPrevious = INDEX_NONE;
		FLeg LastLeg;

		int32 FindNext() const
		{
			int32 Next = INDEX_NONE;
			for (int32 Index = 0; Index < Reached.Num(); ++Index)
			{
				if (not Reached[Index].bIsDone && (Next == INDEX_NONE || Reached[Index].Cost < Reached[Next].Cost))
				{
					Next = Index;
				}
			}
			return Next;
		}

		void TryLeg(const FShieldRailStretch& Stretch, const double Distance, const bool bToStart, const double Cost,
		            const int32 Previous)
		{
			const double To = bToStart ? 0.0 : Stretch.Curve.GetLength();
			if (not GetIsOpen(Network, Stretch, Distance, To))
			{
				return;
			}
			const FShieldRailStretchEnd End{Stretch.Id, bToStart};
			const double NewCost = Cost + FMath::Abs(To - Distance);
			FReached* Known = Reached.FindByPredicate([&End](const FReached& Other) { return Other.End == End; });
			if (Known == nullptr)
			{
				Reached.Add({End, NewCost, {Stretch.Id, Distance, To}, Previous});
				return;
			}
			if (not Known->bIsDone && NewCost < Known->Cost)
			{
				*Known = {End, NewCost, {Stretch.Id, Distance, To}, Previous};
			}
		}

		void TryGoal(const FShieldRailStretch& Stretch, const double Distance, const double Cost, const int32 Previous)
		{
			const double NewCost = Cost + FMath::Abs(Goal.Distance - Distance);
			if (Stretch.Id == Goal.StretchId && NewCost < BestCost &&
				GetIsOpen(Network, Stretch, Distance, Goal.Distance))
			{
				BestCost = NewCost;
				BestPrevious = Previous;
				LastLeg = {Stretch.Id, Distance, Goal.Distance};
			}
		}

		void LeaveJunction(const int32 Current)
		{
			const FReached Arrival = Reached[Current];
			const FShieldRailStretch* Stretch = Network.FindStretch(Arrival.End.StretchId);
			const int32 NodeId = Arrival.End.bAtStart ? Stretch->StartNodeId : Stretch->EndNodeId;
			const double ArrivingYaw = Network.GetOutwardYaw(Arrival.End) + UE_DOUBLE_PI;
			const TArray<FShieldRailStretchEnd> Exits = Network.GetEndsAtNode(NodeId);
			const bool bIsPlainCrossing = Network.GetIsPlainCrossing(Exits);
			for (const FShieldRailStretchEnd& Exit : Exits)
			{
				if (bIsPlainCrossing && Network.GetIsPassing(Exit.StretchId) != Network.GetIsPassing(Arrival.End.StretchId))
				{
					continue;
				}
				const double Turn = FMath::RadiansToDegrees(FMath::Abs(
					ShieldRailMath::WrapAngle(Network.GetOutwardYaw(Exit) - ArrivingYaw)));
				const FShieldRailStretch* Next = Network.FindStretch(Exit.StretchId);
				if (Exit == Arrival.End || Turn > LargestTurnDegrees || Next == nullptr)
				{
					continue;
				}
				const double Cost = Arrival.Cost + Turn * TurnCostPerDegree;
				const double Distance = Exit.bAtStart ? 0.0 : Next->Curve.GetLength();
				TryGoal(*Next, Distance, Cost, Current);
				TryLeg(*Next, Distance, not Exit.bAtStart, Cost, Current);
				TryTurnBack(*Next, Exit, Cost, Current);
			}
		}

		/** Drives in just far enough to come back over the same junction. */
		void TryTurnBack(const FShieldRailStretch& Stretch, const FShieldRailStretchEnd& Exit, const double Cost,
		                 const int32 Previous)
		{
			const double Length = Stretch.Curve.GetLength();
			const double Distance = Exit.bAtStart ? 0.0 : Length;
			const double TurnsAt = Exit.bAtStart ? TurnBackRoom : Length - TurnBackRoom;
			const FShieldRailTrack* Track = Network.FindTrack(Stretch.TrackId);
			const bool bIsDeadEnd = Track != nullptr && (Track->Source == EShieldRailTrackSource::Exit ||
				Track->Source == EShieldRailTrackSource::Spur);
			if (bIsDeadEnd || Length < TurnBackRoom || not GetIsOpen(Network, Stretch, Distance, TurnsAt))
			{
				return;
			}
			const FReached New{Exit, Cost + 2.0 * TurnBackRoom + TurnBackCost, {Stretch.Id, Distance, Distance, TurnsAt}, Previous};
			FReached* Known = Reached.FindByPredicate([&Exit](const FReached& Other) { return Other.End == Exit; });
			if (Known == nullptr)
			{
				Reached.Add(New);
				return;
			}
			if (not Known->bIsDone && New.Cost < Known->Cost)
			{
				*Known = New;
			}
		}

		void CollectLegs(TArray<FLeg>& OutLegs) const
		{
			if (BestCost >= UE_DOUBLE_BIG_NUMBER)
			{
				return;
			}
			OutLegs.Add(LastLeg);
			for (int32 Index = BestPrevious; Index != INDEX_NONE; Index = Reached[Index].Previous)
			{
				const FLeg& Leg = Reached[Index].Leg;
				if (Leg.TurnsAt < 0.0)
				{
					OutLegs.Insert(Leg, 0);
					continue;
				}
				OutLegs.Insert({Leg.StretchId, Leg.TurnsAt, Leg.To}, 0);
				OutLegs.Insert({Leg.StretchId, Leg.From, Leg.TurnsAt}, 0);
			}
		}
	};

	void AddPoint(const FVector& Point, FShieldRailWay& InOutRoute)
	{
		constexpr double Tiny = 1.0;
		const double Step = InOutRoute.Points.IsEmpty() ? 0.0 : FVector::Distance(InOutRoute.Points.Last(), Point);
		if (InOutRoute.Points.IsEmpty() || Step > Tiny)
		{
			InOutRoute.Distances.Add(InOutRoute.GetLength() + Step);
			InOutRoute.Points.Add(Point);
		}
	}

	/** @brief Legs that follow straight on over plain crossings, so that a bend at either end can take more than one of them. */
	struct FRun
	{
		TArray<FLeg, TInlineAllocator<2>> Legs;

		double GetLength() const
		{
			double Length = 0.0;
			for (const FLeg& Leg : Legs)
			{
				Length += FMath::Abs(Leg.To - Leg.From);
			}
			return Length;
		}

		FVector GetLocation(const FShieldRailNetwork& Network, double Along) const
		{
			for (const FLeg& Leg : Legs)
			{
				const double Length = FMath::Abs(Leg.To - Leg.From);
				if (Along <= Length || &Leg == &Legs.Last())
				{
					return Network.FindStretch(Leg.StretchId)->Curve.GetLocation(
						Leg.From + (Leg.To < Leg.From ? -Along : Along));
				}
				Along -= Length;
			}
			return FVector::ZeroVector;
		}
	};

	/** Adds a part of a run, its last point included. */
	void AddPart(const FShieldRailNetwork& Network, const FRun& Run, const double From, const double To, FShieldRailWay& InOutRoute)
	{
		const int32 StepCount = FMath::Max(1, FMath::CeilToInt32(FMath::Abs(To - From) / PointSpacing));
		for (int32 StepIndex = 0; StepIndex <= StepCount; ++StepIndex)
		{
			AddPoint(Run.GetLocation(Network, FMath::Lerp(From, To, static_cast<double>(StepIndex) / StepCount)), InOutRoute);
		}
	}

	/** Adds a bend from the last point to the next one that leans to the junction between them. */
	void AddBend(const FVector& Junction, const FVector& To, FShieldRailWay& InOutRoute)
	{
		const FVector Start = InOutRoute.Points.Last();
		const int32 StepCount = FMath::Max(2, FMath::CeilToInt32(FVector::Distance(Start, To) / PointSpacing));
		for (int32 StepIndex = 1; StepIndex <= StepCount; ++StepIndex)
		{
			const double Alpha = static_cast<double>(StepIndex) / StepCount;
			AddPoint(FMath::Lerp(FMath::Lerp(Start, Junction, Alpha), FMath::Lerp(Junction, To, Alpha), Alpha), InOutRoute);
		}
	}

	/** @return How much of both runs the bend between them takes; zero when they run straight on. */
	double GetBendLength(const FShieldRailNetwork& Network, const FRun& RunBefore, const FRun& RunAfter)
	{
		const FLeg& Before = RunBefore.Legs.Last();
		const FLeg& After = RunAfter.Legs[0];
		const FShieldRailStretch& First = *Network.FindStretch(Before.StretchId);
		const FShieldRailStretch& Second = *Network.FindStretch(After.StretchId);
		const double FirstYaw = First.Curve.GetYawAt(Before.To) + (Before.To < Before.From ? UE_DOUBLE_PI : 0.0);
		const double SecondYaw = Second.Curve.GetYawAt(After.From) + (After.To < After.From ? UE_DOUBLE_PI : 0.0);
		const double Turn = FMath::RadiansToDegrees(FMath::Abs(ShieldRailMath::WrapAngle(SecondYaw - FirstYaw)));
		return Turn < SmallestBendDegrees
			       ? 0.0
			       : FMath::Min3(BendLength, RunBefore.GetLength() * 0.5, RunAfter.GetLength() * 0.5);
	}

	/** @return Whether a car drives back over the stretch it is on. */
	bool GetTurnsBack(const FLeg& Before, const FLeg& After)
	{
		return Before.StretchId == After.StretchId && Before.To == After.From &&
			(Before.To > Before.From) != (After.To > After.From);
	}

	TArray<FRun> MakeRuns(const FShieldRailNetwork& Network, const TArray<FLeg>& Legs)
	{
		TArray<FRun> Runs;
		for (const FLeg& Leg : Legs)
		{
			const FShieldRailStretch& Stretch = *Network.FindStretch(Leg.StretchId);
			const int32 StartNodeId = Leg.To < Leg.From ? Stretch.EndNodeId : Stretch.StartNodeId;
			const bool bRunsOn = not Runs.IsEmpty() && not GetTurnsBack(Runs.Last().Legs.Last(), Leg) &&
				Network.GetIsPlainCrossing(Network.GetEndsAtNode(StartNodeId));
			if (not bRunsOn)
			{
				Runs.AddDefaulted();
			}
			Runs.Last().Legs.Add(Leg);
		}
		return Runs;
	}

	void MakePoints(const FShieldRailNetwork& Network, const TArray<FLeg>& Legs, FShieldRailWay& OutRoute)
	{
		const TArray<FRun> Runs = MakeRuns(Network, Legs);
		double TakenAtStart = 0.0;
		for (int32 Index = 0; Index < Runs.Num(); ++Index)
		{
			const FRun& Run = Runs[Index];
			const double Length = Run.GetLength();
			const bool bIsLast = Index == Runs.Num() - 1;
			const bool bTurnsBack = not bIsLast && GetTurnsBack(Run.Legs.Last(), Runs[Index + 1].Legs[0]);
			const double Bend = bIsLast || bTurnsBack ? 0.0 : GetBendLength(Network, Run, Runs[Index + 1]);
			AddPart(Network, Run, TakenAtStart, Length - Bend, OutRoute);
			if (bTurnsBack)
			{
				OutRoute.Turns.Add(OutRoute.GetLength());
			}
			if (Bend > 0.0)
			{
				AddBend(Run.GetLocation(Network, Length), Runs[Index + 1].GetLocation(Network, Bend), OutRoute);
			}
			TakenAtStart = Bend;
		}
	}
}

FVector FShieldRailWay::GetLocation(const double Distance) const
{
	if (Points.IsEmpty())
	{
		return FVector::ZeroVector;
	}
	const int32 Next = Algo::UpperBound(Distances, Distance);
	if (Next <= 0 || Next >= Points.Num())
	{
		return Next <= 0 ? Points[0] : Points.Last();
	}
	const double Alpha = (Distance - Distances[Next - 1]) / (Distances[Next] - Distances[Next - 1]);
	return FMath::Lerp(Points[Next - 1], Points[Next], Alpha);
}

double FShieldRailWay::GetGapTo(const FVector& Point, const double FromDistance) const
{
	double Gap = UE_DOUBLE_BIG_NUMBER;
	for (int32 Index = 0; Index < Points.Num(); ++Index)
	{
		if (Distances[Index] >= FromDistance)
		{
			Gap = FMath::Min(Gap, FVector::Dist2D(Points[Index], Point));
		}
	}
	return Gap;
}

double FShieldRailWay::GetNextStop(const double Distance) const
{
	const double* Turn = Turns.FindByPredicate([Distance](const double Other) { return Other > Distance; });
	return Turn == nullptr ? GetLength() : *Turn;
}

TPair<FVector, FVector> FShieldRailWay::GetWheels(const double Distance, const double HalfWheelBase) const
{
	double Last = 0.0;
	for (const double Turn : Turns)
	{
		Last = Turn <= Distance ? Turn : Last;
	}
	return {
		GetLocation(FMath::Min(Distance + HalfWheelBase, GetNextStop(Distance))),
		GetLocation(FMath::Max(Distance - HalfWheelBase, Last))
	};
}

FVector ShieldRailTravel::GetLocation(const FShieldRailNetwork& Network, const FShieldRailSpot& Spot)
{
	const FShieldRailStretch* Stretch = Network.FindStretch(Spot.StretchId);
	return Stretch == nullptr ? FVector::ZeroVector : Stretch->Curve.GetLocation(Spot.Distance);
}

namespace ShieldRailTravelPrivate
{
	/** @return The place along a curve nearest to a point that is in none of the areas; the gap is huge without one. */
	double FindNearestOutside(
		const FShieldRailCurve& Curve, const FVector2D& Point, const TArray<FShieldRailObstacle>& Areas, double& OutGap)
	{
		constexpr double Step = 100.0;
		const double Length = Curve.GetLength();
		const int32 StepCount = FMath::Max(1, FMath::CeilToInt32(Length / Step));
		double Nearest = 0.0;
		OutGap = UE_DOUBLE_BIG_NUMBER;
		for (int32 StepIndex = 0; StepIndex <= StepCount; ++StepIndex)
		{
			const double Distance = Length * StepIndex / StepCount;
			const FVector2D Place = Curve.GetPoint(Distance);
			const double Gap = FVector2D::Distance(Place, Point);
			if (Gap < OutGap && not ShieldRailTravel::GetIsKeptFree(Areas, Place))
			{
				OutGap = Gap;
				Nearest = Distance;
			}
		}
		return Nearest;
	}
}

bool ShieldRailTravel::GetIsKeptFree(const TArray<FShieldRailObstacle>& Areas, const FVector2D& Point)
{
	return Areas.ContainsByPredicate([&Point](const FShieldRailObstacle& Area) { return Area.GetDistance(Point) <= 0.0; });
}

FShieldRailSpot ShieldRailTravel::FindNearestSpot(
	const FShieldRailNetwork& Network, const FVector2D& Point, const bool bWithExit,
	const TArray<FShieldRailObstacle>& KeptFree)
{
	FShieldRailSpot Nearest;
	double NearestGap = UE_DOUBLE_BIG_NUMBER;
	for (const FShieldRailStretch& Stretch : Network.GetStretches())
	{
		const FShieldRailTrack* Track = Network.FindTrack(Stretch.TrackId);
		if (not bWithExit && Track != nullptr && Track->Source == EShieldRailTrackSource::Exit)
		{
			continue;
		}
		double Gap = 0.0;
		double Distance = Stretch.Curve.GetNearestDistance(Point, Gap);
		if (GetIsKeptFree(KeptFree, Stretch.Curve.GetPoint(Distance)))
		{
			Distance = ShieldRailTravelPrivate::FindNearestOutside(Stretch.Curve, Point, KeptFree, Gap);
		}
		if (Gap < NearestGap && ShieldRailTravelPrivate::GetIsOpen(Network, Stretch, Distance, Distance))
		{
			NearestGap = Gap;
			Nearest = {Stretch.Id, Distance};
		}
	}
	return Nearest;
}

FTransform ShieldRailTravel::GetPlace(const FShieldRailNetwork& Network, const FShieldRailSpot& Spot)
{
	const FShieldRailCurve& Curve = Network.FindStretch(Spot.StretchId)->Curve;
	const FRotator Direction(0.0, Curve.GetDirection3D(Spot.Distance).Rotation().Yaw, 0.0);
	return FTransform(Direction, Curve.GetLocation(Spot.Distance));
}

TArray<FShieldRailSpot> ShieldRailTravel::GetParkingSpots(
	const FShieldRailNetwork& Network, const double Spacing, const TArray<FShieldRailObstacle>& KeptFree)
{
	using namespace ShieldRailTravelPrivate;
	TArray<FShieldRailSpot> Spots;
	for (const FShieldRailStretch& Stretch : Network.GetStretches())
	{
		const FShieldRailTrack* Track = Network.FindTrack(Stretch.TrackId);
		const double Room = Stretch.Curve.GetLength() - 2.0 * JunctionClearance;
		// Nobody waits in the door of the HQ, and passing tracks stay free for cars that let others by.
		const bool bIsKeptFree = Track != nullptr &&
			(Track->Source == EShieldRailTrackSource::Exit || Track->Source == EShieldRailTrackSource::Passing ||
				Track->Source == EShieldRailTrackSource::Spur);
		if (Room < 0.0 || bIsKeptFree)
		{
			continue;
		}
		const int32 Count = 1 + FMath::FloorToInt32(Room / Spacing);
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const double Distance = JunctionClearance + Room * (Index + 0.5) / Count;
			if (GetIsOpen(Network, Stretch, Distance, Distance) && not GetIsKeptFree(KeptFree, Stretch.Curve.GetPoint(Distance)))
			{
				Spots.Add({Stretch.Id, Distance});
			}
		}
	}
	return Spots;
}

bool ShieldRailTravel::FindRoute(
	const FShieldRailNetwork& Network, const FShieldRailSpot& From, const FShieldRailSpot& Goal,
	FShieldRailWay& OutRoute)
{
	TArray<ShieldRailTravelPrivate::FLeg> Legs;
	OutRoute = FShieldRailWay();
	OutRoute.Goal = Goal;
	if (not ShieldRailTravelPrivate::FSearch(Network, From, Goal).Run(Legs))
	{
		return false;
	}
	ShieldRailTravelPrivate::MakePoints(Network, Legs, OutRoute);
	return true;
}
