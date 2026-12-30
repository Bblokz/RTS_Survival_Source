// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailTrainLine.h"

#include "RTS_Survival/Buildings/ShieldRail/ShieldRailJunctions.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailNetwork.h"

namespace ShieldRailTrainRoutesPrivate
{
	constexpr double PointSpacing = 60.0;
	// Track is under the train when it is this near and about parallel to it.
	constexpr double LargestHeadingGap = 60.0;
	constexpr double LargestHeadingTurnDegrees = 25.0;
	constexpr double SamePoint = 1.0;

	/** @brief A drive over one stretch, with the bend that leads into it. */
	struct FLeg
	{
		int32 StretchId = INDEX_NONE;
		double From = 0.0;
		double To = 0.0;
		// How much the bend takes of the track before and after the junction; zero for straight on.
		double Trim = 0.0;
		FShieldRailCurve Bend;

		double GetLength() const { return FMath::Abs(To - From); }
	};

	/** @brief One way on from the end of a stretch. */
	struct FExit
	{
		FShieldRailStretchEnd End;
		double Trim = 0.0;
		// Positive to the right.
		double TurnDegrees = 0.0;
		FShieldRailCurve Bend;

		/** @return Whether its bend fits on the straight track before it. Straight on always goes, also where a bend still ends. */
		bool GetFits(const double PlainLength) const { return Trim <= 0.0 || Trim <= PlainLength; }
	};

	/** @brief The track as a train sees it: where it may go on from an end, and how far a stretch is open. */
	class FTrackView
	{
	public:
		FTrackView(const FShieldRailNetwork& InNetwork, const FShieldRailTrainAccess& InAccess)
			: Network(InNetwork), Junctions(InNetwork), Access(InAccess)
		{
		}

		const FShieldRailNetwork& Network;
		const FShieldRailJunctionSolver Junctions;
		const FShieldRailTrainAccess& Access;

		bool GetMayUse(const FShieldRailStretch& Stretch) const
		{
			const FShieldRailTrack* Track = Network.FindTrack(Stretch.TrackId);
			if (Track == nullptr || not Track->bIsBuilt || Track->Source == EShieldRailTrackSource::Supply)
			{
				return false;
			}
			const bool bIsForOthers = Track->Source == EShieldRailTrackSource::Exit ||
				Track->Source == EShieldRailTrackSource::Passing || Track->Source == EShieldRailTrackSource::Spur;
			return not bIsForOthers || Access.OwnTrackIds.Contains(Track->Id);
		}

		bool GetIsLoop(const int32 StretchId) const
		{
			const FShieldRailStretch* Stretch = Network.FindStretch(StretchId);
			const FShieldRailTrack* Track = Stretch == nullptr ? nullptr : Network.FindTrack(Stretch->TrackId);
			return Track != nullptr && Track->Source == EShieldRailTrackSource::Loop;
		}

		/** @return How far a stretch is open from one distance towards another; that other one when nothing is cut. */
		double GetOpenUntil(const FShieldRailStretch& Stretch, const double From, const double To) const
		{
			double Until = To;
			for (const FVector2D& Cut : Network.GetCutsOnStretch(Stretch))
			{
				if (To >= From && Cut.Y >= From)
				{
					Until = FMath::Min(Until, FMath::Max(From, Cut.X));
				}
				if (To < From && Cut.X <= From)
				{
					Until = FMath::Max(Until, FMath::Min(From, Cut.Y));
				}
			}
			return Until;
		}

		bool GetIsOpen(const FShieldRailStretch& Stretch, const double From, const double To) const
		{
			return FMath::IsNearlyEqual(GetOpenUntil(Stretch, From, To), To);
		}

		TArray<FExit> GetExits(const FShieldRailStretchEnd& Arrival) const
		{
			TArray<FExit> Exits;
			const FShieldRailStretch* Stretch = Network.FindStretch(Arrival.StretchId);
			const int32 NodeId = Arrival.bAtStart ? Stretch->StartNodeId : Stretch->EndNodeId;
			const FShieldRailJunction* Junction = Junctions.FindJunction(NodeId);
			if (Junction == nullptr)
			{
				AddPlainExits(NodeId, Arrival, Exits);
				return Exits;
			}
			const int32 Arm = Junction->FindArm(Arrival);
			for (const FShieldRailRoute& Route : Junction->Routes)
			{
				if (Arm == INDEX_NONE || Route.bIsTooTight || not Route.GetUsesArm(Arm))
				{
					continue;
				}
				const bool bFromFirst = Route.FirstArm == Arm;
				AddExit(Junction->GetArms()[bFromFirst ? Route.SecondArm : Route.FirstArm].End, Arrival, Exits);
				if (not Exits.IsEmpty() && not Route.GetIsStraightOn())
				{
					Exits.Last().Trim = Route.Trim;
					Exits.Last().Bend = bFromFirst ? Route.Curve : Route.Curve.GetReversed();
				}
			}
			Exits.RemoveAll([this](const FExit& Exit) { return not GetMayUse(*Network.FindStretch(Exit.End.StretchId)); });
			return Exits;
		}

	private:
		void AddPlainExits(const int32 NodeId, const FShieldRailStretchEnd& Arrival, TArray<FExit>& OutExits) const
		{
			for (const FShieldRailStretchEnd& End : Network.GetEndsAtNode(NodeId))
			{
				if (not (End == Arrival) && GetMayUse(*Network.FindStretch(End.StretchId)))
				{
					AddExit(End, Arrival, OutExits);
				}
			}
		}

		void AddExit(const FShieldRailStretchEnd& End, const FShieldRailStretchEnd& Arrival, TArray<FExit>& OutExits) const
		{
			const double ArrivingYaw = Network.GetOutwardYaw(Arrival) + UE_DOUBLE_PI;
			FExit& Exit = OutExits.AddDefaulted_GetRef();
			Exit.End = End;
			Exit.TurnDegrees = FMath::RadiansToDegrees(
				ShieldRailMath::WrapAngle(Network.GetOutwardYaw(End) - ArrivingYaw));
		}
	};

	/** Adds a part of the plain legs, by the distance along all of them. */
	void AddPlainPart(
		const FShieldRailNetwork& Network, const TArray<FLeg>& Legs, const double From, const double To,
		FShieldRailTrainLine& OutLine)
	{
		double LegStart = 0.0;
		for (const FLeg& Leg : Legs)
		{
			const double Length = Leg.GetLength();
			const double First = FMath::Max(From, LegStart);
			const double Last = FMath::Min(To, LegStart + Length);
			const FShieldRailCurve& Curve = Network.FindStretch(Leg.StretchId)->Curve;
			const int32 StepCount = FMath::Max(1, FMath::CeilToInt32((Last - First) / PointSpacing));
			for (int32 Step = 0; Step <= StepCount && Last > First; ++Step)
			{
				const double Along = FMath::Lerp(First, Last, static_cast<double>(Step) / StepCount) - LegStart;
				OutLine.AddPoint(Curve.GetLocation(Leg.From + (Leg.To < Leg.From ? -Along : Along)));
			}
			LegStart += Length;
		}
	}

	/** The rails of a bend, with the height of the track before and after it. */
	void AddBend(const FShieldRailCurve& Bend, const double EndHeight, FShieldRailTrainLine& OutLine)
	{
		const double StartHeight = OutLine.Points.IsEmpty() ? EndHeight : OutLine.Points.Last().Z;
		const double Start = OutLine.GetLength();
		const double Length = Bend.GetLength();
		const int32 StepCount = FMath::Max(2, FMath::CeilToInt32(Length / PointSpacing));
		for (int32 Step = 0; Step <= StepCount; ++Step)
		{
			const double Alpha = static_cast<double>(Step) / StepCount;
			OutLine.AddPoint(FVector(Bend.GetPoint(Length * Alpha), FMath::Lerp(StartHeight, EndHeight, Alpha)));
		}
		OutLine.Bends.Add(FVector2D(Start, OutLine.GetLength()));
	}

	FShieldRailTrainLine MakeLine(const FShieldRailNetwork& Network, const TArray<FLeg>& Legs)
	{
		FShieldRailTrainLine Line;
		double PlainFrom = 0.0;
		double LegStart = 0.0;
		for (const FLeg& Leg : Legs)
		{
			if (Leg.Trim > 0.0)
			{
				AddPlainPart(Network, Legs, PlainFrom, LegStart - Leg.Trim, Line);
				PlainFrom = LegStart + Leg.Trim;
				FShieldRailTrainLine After;
				AddPlainPart(Network, Legs, PlainFrom, PlainFrom + PointSpacing, After);
				AddBend(Leg.Bend, After.Points.IsEmpty() ? Line.Points.Last().Z : After.Points[0].Z, Line);
			}
			LegStart += Leg.GetLength();
		}
		AddPlainPart(Network, Legs, PlainFrom, LegStart, Line);
		return Line;
	}

	/** @brief The best way found to one end of a stretch. */
	struct FReached
	{
		FShieldRailStretchEnd End;
		double Cost = 0.0;
		// Straight track since the start or the last bend: a new bend has to fit on it.
		double PlainLength = 0.0;
		FLeg Leg;
		int32 Previous = INDEX_NONE;
		bool bIsDone = false;
	};

	/** @brief Dijkstra over the ends of the stretches. */
	class FSearch
	{
	public:
		FSearch(const FTrackView& InView, const FShieldRailSpot& InGoal) : View(InView), Goal(InGoal)
		{
		}

		bool Run(const FShieldRailHeading& From, TArray<FLeg>& OutLegs)
		{
			const FShieldRailStretch* Start = View.Network.FindStretch(From.Spot.StretchId);
			if (Start == nullptr || View.Network.FindStretch(Goal.StretchId) == nullptr)
			{
				return false;
			}
			const double Ahead = (Goal.Distance - From.Spot.Distance) * (From.bForward ? 1.0 : -1.0);
			if (Start->Id == Goal.StretchId && Ahead >= 0.0 && View.GetIsOpen(*Start, From.Spot.Distance, Goal.Distance))
			{
				OutLegs = {FLeg{Start->Id, From.Spot.Distance, Goal.Distance}};
				return true;
			}
			Reach(*Start, FLeg{Start->Id, From.Spot.Distance, From.bForward ? Start->Curve.GetLength() : 0.0}, 0.0, 0.0,
			      INDEX_NONE);
			for (int32 Current = FindNext(); Current != INDEX_NONE && Reached[Current].Cost < BestCost; Current = FindNext())
			{
				Reached[Current].bIsDone = true;
				Leave(Current);
			}
			Collect(OutLegs);
			return not OutLegs.IsEmpty();
		}

	private:
		const FTrackView& View;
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

		void Reach(const FShieldRailStretch& Stretch, const FLeg& Leg, const double Cost, const double PlainLength,
		           const int32 Previous)
		{
			if (not View.GetIsOpen(Stretch, Leg.From, Leg.To))
			{
				return;
			}
			const FReached New{{Stretch.Id, Leg.To < Leg.From || Leg.To <= 0.0}, Cost + Leg.GetLength(),
				PlainLength + Leg.GetLength(), Leg, Previous};
			FReached* Known = Reached.FindByPredicate([&New](const FReached& Other) { return Other.End == New.End; });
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

		void Leave(const int32 Current)
		{
			const FReached Arrival = Reached[Current];
			for (const FExit& Exit : View.GetExits(Arrival.End))
			{
				if (not Exit.GetFits(Arrival.PlainLength))
				{
					continue;
				}
				const FShieldRailStretch& Next = *View.Network.FindStretch(Exit.End.StretchId);
				const double Length = Next.Curve.GetLength();
				FLeg Leg{Next.Id, Exit.End.bAtStart ? 0.0 : Length, Exit.End.bAtStart ? Length : 0.0, Exit.Trim, Exit.Bend};
				const double PlainLength = Exit.Trim > 0.0 ? -Exit.Trim : Arrival.PlainLength;
				Reach(Next, Leg, Arrival.Cost, PlainLength, Current);
				TryGoal(Next, Leg, Arrival.Cost, Current);
			}
		}

		void TryGoal(const FShieldRailStretch& Stretch, FLeg Leg, const double Cost, const int32 Previous)
		{
			// The front can only stop behind the bend that led here.
			const double Farthest = Stretch.Curve.GetLength();
			const double Along = FMath::Min(Farthest, FMath::Max(FMath::Abs(Goal.Distance - Leg.From), Leg.Trim));
			Leg.To = Leg.From + (Leg.To < Leg.From ? -Along : Along);
			if (Stretch.Id == Goal.StretchId && Cost + Along < BestCost && View.GetIsOpen(Stretch, Leg.From, Leg.To))
			{
				BestCost = Cost + Along;
				BestPrevious = Previous;
				LastLeg = Leg;
			}
		}

		void Collect(TArray<FLeg>& OutLegs) const
		{
			if (BestCost >= UE_DOUBLE_BIG_NUMBER)
			{
				return;
			}
			OutLegs.Add(LastLeg);
			for (int32 Index = BestPrevious; Index != INDEX_NONE; Index = Reached[Index].Previous)
			{
				OutLegs.Insert(Reached[Index].Leg, 0);
			}
		}
	};

	/**
	 * @brief Follows one side of the track: at every junction the way that turns most to that side.
	 * It comes back from a way that ends and tries the next one.
	 */
	class FWalk
	{
	public:
		FWalk(const FTrackView& InView, const double InSide, const double InStopBeforeCut, const bool bInKeepsToLoop)
			: View(InView), Side(InSide), StopBeforeCut(InStopBeforeCut), bKeepsToLoop(bInKeepsToLoop)
		{
		}

		FShieldRailLap Run(const FShieldRailHeading& From)
		{
			const FShieldRailStretch* Start = View.Network.FindStretch(From.Spot.StretchId);
			if (Start == nullptr)
			{
				return Best;
			}
			Follow({Start->Id, From.Spot.Distance, From.bForward ? Start->Curve.GetLength() : 0.0}, 0.0, 0.0);
			return Best;
		}

	private:
		struct FEndKeys : TDefaultMapKeyFuncs<FShieldRailStretchEnd, double, false>
		{
			static bool Matches(const FShieldRailStretchEnd& A, const FShieldRailStretchEnd& B) { return A == B; }
			static uint32 GetKeyHash(const FShieldRailStretchEnd& End) { return End.StretchId * 2 + (End.bAtStart ? 1 : 0); }
		};

		struct FEndSet : DefaultKeyFuncs<FShieldRailStretchEnd>
		{
			static bool Matches(const FShieldRailStretchEnd& A, const FShieldRailStretchEnd& B) { return A == B; }
			static uint32 GetKeyHash(const FShieldRailStretchEnd& End) { return FEndKeys::GetKeyHash(End); }
		};

		const FTrackView& View;
		double Side;
		double StopBeforeCut;
		bool bKeepsToLoop;
		TArray<FLeg> Legs;
		// How far it had driven at every end it passed. An end that led nowhere stays in, so it is not tried again.
		TMap<FShieldRailStretchEnd, double, FDefaultSetAllocator, FEndKeys> EndsSeen;
		TSet<FShieldRailStretchEnd, FEndSet> DeadEnds;
		FShieldRailLap Best;

		/** @return Whether this way leads into a round; if not, the longest way so far is kept. */
		bool Follow(FLeg Leg, const double DrivenBefore, const double PlainBefore)
		{
			const FShieldRailStretch& Stretch = *View.Network.FindStretch(Leg.StretchId);
			const double WantedEnd = Leg.To;
			Leg.To = View.GetOpenUntil(Stretch, Leg.From, WantedEnd);
			Legs.Add(Leg);
			if (not FMath::IsNearlyEqual(Leg.To, WantedEnd))
			{
				KeepIfLonger(true);
				Legs.Pop();
				return false;
			}
			const FShieldRailStretchEnd End{Leg.StretchId, Leg.To < Leg.From || Leg.To <= 0.0};
			const double Driven = DrivenBefore + Leg.GetLength();
			if (const double* Before = EndsSeen.Find(End))
			{
				Best = FShieldRailLap();
				Best.LapLength = Driven - *Before;
				Best.Line = MakeLine(View.Network, Legs);
				return true;
			}
			const bool bFoundRound = not DeadEnds.Contains(End) && GoOn(End, Driven, PlainBefore + Leg.GetLength());
			Legs.Pop();
			return bFoundRound;
		}

		bool GoOn(const FShieldRailStretchEnd& End, const double Driven, const double PlainLength)
		{
			EndsSeen.Add(End, Driven);
			const TArray<FLeg> Ways = GetWaysOn(End, PlainLength);
			for (const FLeg& Way : Ways)
			{
				if (Follow(Way, Driven, Way.Trim > 0.0 ? -Way.Trim : PlainLength))
				{
					return true;
				}
			}
			EndsSeen.Remove(End);
			DeadEnds.Add(End);
			if (Ways.IsEmpty())
			{
				KeepIfLonger(false);
			}
			return false;
		}

		void KeepIfLonger(const bool bIsStoppedByCut)
		{
			const TArray<FLeg> WholeWay = Legs;
			if (bIsStoppedByCut)
			{
				TakeBack(StopBeforeCut);
			}
			FShieldRailTrainLine Line = MakeLine(View.Network, Legs);
			if (Best.Line.Points.IsEmpty() || Line.GetLength() > Best.Line.GetLength())
			{
				Best.Line = MoveTemp(Line);
				Best.bIsStoppedByCut = bIsStoppedByCut;
			}
			Legs = WholeWay;
		}

		void TakeBack(double Length)
		{
			while (not Legs.IsEmpty() && Length > 0.0)
			{
				FLeg& Last = Legs.Last();
				const double Room = Last.GetLength() - Last.Trim;
				if (Room >= Length)
				{
					Last.To += Last.To < Last.From ? Length : -Length;
					return;
				}
				// What is left of the leg before has to lose the part that the bend took of it too.
				Length = FMath::Max(0.0, Length - FMath::Max(0.0, Room)) + Last.Trim;
				Legs.Pop();
			}
		}

		/** @return The ways on, the one that turns most to its side first. */
		TArray<FLeg> GetWaysOn(const FShieldRailStretchEnd& Arrival, const double PlainLength) const
		{
			TArray<FExit> Exits = View.GetExits(Arrival);
			Exits.RemoveAll([PlainLength](const FExit& Exit) { return not Exit.GetFits(PlainLength); });
			// It may start on other track, but does not leave the loop again.
			if (bKeepsToLoop && Exits.ContainsByPredicate([this](const FExit& Exit) { return View.GetIsLoop(Exit.End.StretchId); }))
			{
				Exits.RemoveAll([this](const FExit& Exit) { return not View.GetIsLoop(Exit.End.StretchId); });
			}
			Exits.StableSort([this](const FExit& A, const FExit& B) { return A.TurnDegrees * Side > B.TurnDegrees * Side; });
			TArray<FLeg> Ways;
			for (const FExit& Exit : Exits)
			{
				const double Length = View.Network.FindStretch(Exit.End.StretchId)->Curve.GetLength();
				Ways.Add(FLeg{Exit.End.StretchId, Exit.End.bAtStart ? 0.0 : Length, Exit.End.bAtStart ? Length : 0.0, Exit.Trim,
					Exit.Bend});
			}
			return Ways;
		}
	};
}

FVector FShieldRailTrainLine::GetLocation(const double Distance) const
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

FVector2D FShieldRailTrainLine::GetDirection(const double Distance) const
{
	if (Points.Num() < 2)
	{
		return FVector2D(1.0, 0.0);
	}
	const int32 Next = FMath::Clamp(static_cast<int32>(Algo::UpperBound(Distances, Distance)), 1, Points.Num() - 1);
	return FVector2D(Points[Next] - Points[Next - 1]).GetSafeNormal();
}

double FShieldRailTrainLine::GetPlanStart(const double Distance) const
{
	const FVector2D* Bend = Bends.FindByPredicate([Distance](const FVector2D& Other)
	{
		return Other.X < Distance && Other.Y > Distance;
	});
	return Bend == nullptr ? Distance : Bend->Y;
}

double FShieldRailTrainLine::GetBendStart(const double Distance) const
{
	const FVector2D* Bend = Bends.FindByPredicate([Distance](const FVector2D& Other)
	{
		return Other.X < Distance && Other.Y > Distance;
	});
	return Bend == nullptr ? Distance : Bend->X;
}

bool FShieldRailTrainLine::GetPassesNear(
	const FVector2D& Point, const double Reach, const double From, const double To) const
{
	for (int32 Index = 0; Index < Points.Num(); ++Index)
	{
		if (Distances[Index] >= From && Distances[Index] <= To && FVector2D::Distance(FVector2D(Points[Index]), Point) <= Reach)
		{
			return true;
		}
	}
	return false;
}

void FShieldRailTrainLine::AddPoint(const FVector& Point)
{
	const double Step = Points.IsEmpty() ? 0.0 : FVector::Distance(Points.Last(), Point);
	if (Points.IsEmpty() || Step > ShieldRailTrainRoutesPrivate::SamePoint)
	{
		Distances.Add(GetLength() + Step);
		Points.Add(Point);
	}
}

void FShieldRailTrainLine::Append(const FShieldRailTrainLine& Next)
{
	const double Start = GetLength();
	for (const FVector& Point : Next.Points)
	{
		AddPoint(Point);
	}
	// The first point may lie a little beside the last one; the bends move with it.
	const double Shift = GetLength() - Next.GetLength();
	for (const FVector2D& Bend : Next.Bends)
	{
		Bends.Add(FVector2D(FMath::Max(Start, Bend.X + Shift), Bend.Y + Shift));
	}
}

void FShieldRailTrainLine::CutAfter(const double Distance)
{
	if (Distance >= GetLength())
	{
		return;
	}
	const FVector End = GetLocation(Distance);
	const int32 Kept = Algo::LowerBound(Distances, Distance);
	Points.SetNum(Kept);
	Distances.SetNum(Kept);
	AddPoint(End);
	Bends.RemoveAll([Distance](const FVector2D& Bend) { return Bend.X >= Distance; });
}

void FShieldRailTrainLine::CutBefore(const double Distance)
{
	if (Distance <= 0.0 || Points.IsEmpty())
	{
		return;
	}
	FShieldRailTrainLine Rest;
	Rest.AddPoint(GetLocation(Distance));
	for (int32 Index = Algo::UpperBound(Distances, Distance); Index < Points.Num(); ++Index)
	{
		Rest.AddPoint(Points[Index]);
	}
	const double Shift = GetLength() - Rest.GetLength();
	for (const FVector2D& Bend : Bends)
	{
		if (Bend.Y > Shift + ShieldRailTrainRoutesPrivate::SamePoint)
		{
			Rest.Bends.Add(Bend - FVector2D(Shift, Shift));
		}
	}
	*this = MoveTemp(Rest);
}

FShieldRailTrainLine FShieldRailTrainLine::GetReversed() const
{
	FShieldRailTrainLine Reversed;
	const double Length = GetLength();
	for (int32 Index = Points.Num() - 1; Index >= 0; --Index)
	{
		Reversed.Points.Add(Points[Index]);
		Reversed.Distances.Add(Length - Distances[Index]);
	}
	for (int32 Index = Bends.Num() - 1; Index >= 0; --Index)
	{
		Reversed.Bends.Add(FVector2D(Length - Bends[Index].Y, Length - Bends[Index].X));
	}
	return Reversed;
}

FShieldRailHeading ShieldRailTrainRoutes::FindHeading(
	const FShieldRailNetwork& Network, const FVector2D& Point, const FVector2D& Direction,
	const FShieldRailTrainAccess& Access)
{
	using namespace ShieldRailTrainRoutesPrivate;
	const FTrackView View(Network, Access);
	const double SmallestDot = FMath::Cos(FMath::DegreesToRadians(LargestHeadingTurnDegrees));
	FShieldRailHeading Nearest;
	double NearestGap = LargestHeadingGap;
	for (const FShieldRailStretch& Stretch : Network.GetStretches())
	{
		double Gap = 0.0;
		const double Distance = Stretch.Curve.GetNearestDistance(Point, Gap);
		const double Dot = ShieldRailMath::GetDirection(Stretch.Curve.GetYawAt(Distance)).Dot(Direction);
		if (Gap < NearestGap && FMath::Abs(Dot) >= SmallestDot && View.GetMayUse(Stretch))
		{
			NearestGap = Gap;
			Nearest = {{Stretch.Id, Distance}, Dot > 0.0};
		}
	}
	return Nearest;
}

bool ShieldRailTrainRoutes::FindWay(
	const FShieldRailNetwork& Network, const FShieldRailHeading& From, const FShieldRailSpot& Goal,
	const FShieldRailTrainAccess& Access, FShieldRailTrainLine& OutLine)
{
	using namespace ShieldRailTrainRoutesPrivate;
	const FTrackView View(Network, Access);
	TArray<FLeg> Legs;
	if (not FSearch(View, Goal).Run(From, Legs))
	{
		return false;
	}
	OutLine = MakeLine(Network, Legs);
	return OutLine.Points.Num() > 1;
}

FShieldRailLap ShieldRailTrainRoutes::FindLap(
	const FShieldRailNetwork& Network, const FShieldRailHeading& From, const FShieldRailTrainAccess& Access,
	const double StopBeforeCut)
{
	using namespace ShieldRailTrainRoutesPrivate;
	const FTrackView View(Network, Access);
	const auto GetBetter = [](const FShieldRailLap& First, const FShieldRailLap& Second)
	{
		if (First.GetIsClosed() != Second.GetIsClosed())
		{
			return First.GetIsClosed() ? First : Second;
		}
		return First.Line.GetLength() >= Second.Line.GetLength() ? First : Second;
	};
	// With the outside of the loop on one hand that hand leads along the outside; the other one stays inside, and is shorter.
	const FShieldRailLap OnLoop = GetBetter(
		FWalk(View, -1.0, StopBeforeCut, true).Run(From), FWalk(View, 1.0, StopBeforeCut, true).Run(From));
	if (OnLoop.GetIsClosed() || OnLoop.bIsStoppedByCut)
	{
		return OnLoop;
	}
	// The ground left a gap in the loop; a link may lead round it.
	return GetBetter(OnLoop, GetBetter(
		                 FWalk(View, -1.0, StopBeforeCut, false).Run(From), FWalk(View, 1.0, StopBeforeCut, false).Run(From)));
}

bool ShieldRailTrainRoutes::GetIsWhole(const FShieldRailNetwork& Network, const FVector2D& Point)
{
	constexpr double UnderTheWheels = 200.0;
	double Nearest = UnderTheWheels;
	bool bIsWhole = true;
	for (const FShieldRailStretch& Stretch : Network.GetStretches())
	{
		double Gap = 0.0;
		const double Distance = Stretch.Curve.GetNearestDistance(Point, Gap);
		if (Gap >= Nearest)
		{
			continue;
		}
		Nearest = Gap;
		bIsWhole = not Network.GetCutsOnStretch(Stretch).ContainsByPredicate([Distance](const FVector2D& Cut)
		{
			return Distance > Cut.X && Distance < Cut.Y;
		});
	}
	return bIsWhole;
}
