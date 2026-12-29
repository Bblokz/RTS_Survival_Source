// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailTrainPilot.h"

#include "RTS_Survival/Buildings/ShieldRail/ShieldRailNetwork.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailSpur.h"
#include "ShieldRailRoundhouseKit.h"

DEFINE_LOG_CATEGORY_STATIC(LogShieldRailTrainPilot, Log, All);

namespace ShieldRailTrainPilotPrivate
{
	constexpr double TopSpeed = 300.0;
	// The line is made longer when less than this is left of it.
	constexpr double ShortestLine = 15000.0;
	// A new round starts before this part of the last one is left; more would make a short loop plan all the time.
	constexpr double ShortestShareOfLap = 0.6;
	constexpr double StopBeforeCut = 1000.0;
	constexpr double LineEnd = 2.0;
	// How long it stands at the end of cut track before it drives back.
	constexpr double SecondsAtEnd = 3.0;
	constexpr double SearchStep = 600.0;
	constexpr double LongestSearch = 60000.0;
	// A train that changes its leading end more often than this on its way home does not find one.
	constexpr int32 MostTurnsHome = 4;
	// Two places to turn that are nearer than this are the same.
	constexpr double PlaceSize = 300.0;
	// The train may cover this part of the loop.
	constexpr double LoopShare = 0.25;

	FShieldRailTrainAccess MakeAccess(const TArray<FShieldRailTrainHome>& Homes)
	{
		FShieldRailTrainAccess Access;
		for (const FShieldRailTrainHome& Home : Homes)
		{
			Access.OwnTrackIds.Add(Home.TrackId);
		}
		return Access;
	}

	FShieldRailHeading FindHeadingOnLine(
		const FShieldRailNetwork& Network, const FShieldRailTrainLine& Line, const double Distance,
		const FShieldRailTrainAccess& Access)
	{
		return ShieldRailTrainRoutes::FindHeading(
			Network, FVector2D(Line.GetLocation(Distance)), Line.GetDirection(Distance), Access);
	}

	bool GetIsOwnTrack(const FShieldRailNetwork& Network, const FShieldRailHeading& Heading, const FShieldRailTrainAccess& Access)
	{
		const FShieldRailStretch* Stretch = Network.FindStretch(Heading.Spot.StretchId);
		return Stretch != nullptr && Access.OwnTrackIds.Contains(Stretch->TrackId);
	}

	/** Goes on over the turntable, so that the first wagon stands in its middle. */
	void AddTable(const FShieldRailTrainHome& Home, FShieldRailTrainLine& InOutLine)
	{
		const FVector Way = Home.TableCentre - InOutLine.Points.Last();
		InOutLine.AddPoint(Home.TableCentre + Way.GetSafeNormal() * ShieldRailTrainKit::HalfWagon);
	}

	/** @return The shortest of the ways to the turntable from a place; an empty one without any. */
	FShieldRailTrainLine FindWayIn(
		const FShieldRailNetwork& Network, const FShieldRailHeading& From, const TArray<FShieldRailTrainHome>& Homes,
		int32& OutExit)
	{
		FShieldRailTrainLine Best;
		for (const FShieldRailTrainHome& Home : Homes)
		{
			FShieldRailTrainLine Way;
			if (not ShieldRailTrainRoutes::FindWay(Network, From, Home.InnerEnd, MakeAccess({Home}), Way) || Way.Points.IsEmpty())
			{
				continue;
			}
			AddTable(Home, Way);
			if (Best.Points.IsEmpty() || Way.GetLength() < Best.GetLength())
			{
				Best = Way;
				OutExit = Home.ExitIndex;
			}
		}
		return Best;
	}

	bool GetIsPassable(const FShieldRailNetwork& Network, const FShieldRailStretch& Stretch)
	{
		const FShieldRailTrack* Track = Network.FindTrack(Stretch.TrackId);
		return Track != nullptr && Track->bIsBuilt && Network.GetCutsOnStretch(Stretch).IsEmpty();
	}

	/** Quick, and does not look at the bends: where whole track does not even connect two places there is no need to search. */
	bool GetAreConnected(const FShieldRailNetwork& Network, const int32 FromStretchId, const TArray<FShieldRailTrainHome>& Homes)
	{
		const FShieldRailStretch* Start = Network.FindStretch(FromStretchId);
		if (Start == nullptr)
		{
			return true;
		}
		TSet<int32> Nodes = {Start->StartNodeId, Start->EndNodeId};
		for (int32 CountBefore = 0; CountBefore != Nodes.Num();)
		{
			CountBefore = Nodes.Num();
			for (const FShieldRailStretch& Stretch : Network.GetStretches())
			{
				const bool bIsReached = Nodes.Contains(Stretch.StartNodeId) || Nodes.Contains(Stretch.EndNodeId);
				if (bIsReached && GetIsPassable(Network, Stretch))
				{
					Nodes.Append({Stretch.StartNodeId, Stretch.EndNodeId});
				}
			}
		}
		return Homes.ContainsByPredicate([&](const FShieldRailTrainHome& Home)
		{
			const FShieldRailStretch* Last = Network.FindStretch(Home.InnerEnd.StretchId);
			return Last != nullptr && (Last == Start || (GetIsPassable(Network, *Last) &&
				(Nodes.Contains(Last->StartNodeId) || Nodes.Contains(Last->EndNodeId))));
		});
	}

	/** @brief Looks for the places where a train has to change its leading end to come home; the fewest changes win. */
	class FHomeSearch
	{
	public:
		FHomeSearch(const FShieldRailNetwork& InNetwork, const TArray<FShieldRailTrainHome>& InHomes)
			: Network(InNetwork), Homes(InHomes), Access(MakeAccess(InHomes))
		{
		}

		/** @return The way to the first change, from where a new way of the train starts; empty when it cannot come home. */
		FShieldRailTrainLine Run(const FShieldRailTrainMotion& Train)
		{
			const FShieldRailHeading Start = FindHeadingOnLine(Network, Train.GetLine(), Train.GetPlanStart(), Access);
			if (Start.GetIsValid() && not GetAreConnected(Network, Start.Spot.StretchId, Homes))
			{
				return FShieldRailTrainLine();
			}
			States.Add({Train});
			for (int32 Index = 0; Index < States.Num(); ++Index)
			{
				// A copy: the array grows.
				FState State = States[Index];
				GoOnAsFarAsPossible(State.Train);
				if (TryAllPlaces(State))
				{
					return FirstWay;
				}
			}
			return FShieldRailTrainLine();
		}

	private:
		struct FState
		{
			FShieldRailTrainMotion Train;
			int32 TurnCount = 0;
			// For the way there from the start.
			FShieldRailTrainLine FirstWay;
		};

		const FShieldRailNetwork& Network;
		const TArray<FShieldRailTrainHome>& Homes;
		const FShieldRailTrainAccess Access;
		TArray<FState> States;
		TSet<FIntVector4> PlacesSeen;
		FShieldRailTrainLine FirstWay;

		void GoOnAsFarAsPossible(FShieldRailTrainMotion& Train) const
		{
			const FShieldRailHeading From = FindHeadingOnLine(Network, Train.GetLine(), Train.GetPlanStart(), Access);
			if (From.GetIsValid())
			{
				Train.GoOnAlong(ShieldRailTrainRoutes::FindLap(
					Network, From, GetIsOwnTrack(Network, From, Access) ? Access : FShieldRailTrainAccess(), StopBeforeCut).Line);
			}
		}

		/** @return Whether one of the places on the line is the last change before the way in. */
		bool TryAllPlaces(const FState& State)
		{
			const FShieldRailTrainMotion& Train = State.Train;
			const double Nearest = Train.GetLine().GetPlanStart(Train.GetFront() + Train.GetBrakingLength());
			const double Farthest = FMath::Min(Train.GetLine().GetLength(), Train.GetFront() + LongestSearch);
			for (double Front = Nearest; Front < Farthest; Front += SearchStep)
			{
				// Not in a bend: the line of the train ends there, and half a bend leads nowhere.
				if (TryPlace(State, FMath::Min(Train.GetLine().GetPlanStart(Front), Farthest)))
				{
					return true;
				}
			}
			return TryPlace(State, Farthest);
		}

		bool TryPlace(const FState& State, const double Front)
		{
			FState Next{State.Train.GetTurnedAt(Front), State.TurnCount + 1, State.FirstWay};
			if (not GetIsNewPlace(Next.Train))
			{
				return false;
			}
			if (State.TurnCount == 0)
			{
				Next.FirstWay = State.Train.GetLine();
				Next.FirstWay.CutAfter(Front);
				Next.FirstWay.CutBefore(State.Train.GetPlanStart());
			}
			if (not Next.Train.GetIsMotorLeading() && GetLeadsIn(Next.Train))
			{
				FirstWay = Next.FirstWay;
				return true;
			}
			if (Next.TurnCount < MostTurnsHome)
			{
				States.Add(MoveTemp(Next));
			}
			return false;
		}

		bool GetLeadsIn(const FShieldRailTrainMotion& Train) const
		{
			int32 Exit = INDEX_NONE;
			const FShieldRailHeading From = FindHeadingOnLine(Network, Train.GetLine(), Train.GetPlanStart(), Access);
			return From.GetIsValid() && not FindWayIn(Network, From, Homes, Exit).Points.IsEmpty();
		}

		bool GetIsNewPlace(const FShieldRailTrainMotion& Train)
		{
			const FVector Place = Train.GetLine().GetLocation(Train.GetPlanStart()) / PlaceSize;
			const FVector2D Direction = Train.GetLine().GetDirection(Train.GetPlanStart());
			const int32 Octant = FMath::RoundToInt32(FMath::Atan2(Direction.Y, Direction.X) / UE_DOUBLE_HALF_PI * 2.0);
			bool bIsSeen = false;
			PlacesSeen.Add(FIntVector4(FMath::RoundToInt32(Place.X), FMath::RoundToInt32(Place.Y), Octant,
			                           Train.GetIsMotorLeading() ? 1 : 0), &bIsSeen);
			return not bIsSeen;
		}
	};

	bool GetStandsOnCut(const FShieldRailNetwork& Network, const FShieldRailTrainMotion& Motion)
	{
		for (int32 Wagon = 0; Wagon < Motion.GetWagonCount(); ++Wagon)
		{
			for (const FTransform& Bogie : Motion.GetSeat(Wagon).Bogies)
			{
				if (not ShieldRailTrainRoutes::GetIsWhole(Network, FVector2D(Bogie.GetLocation())))
				{
					return true;
				}
			}
		}
		return false;
	}
}

void FShieldRailTrainPilot::Order(const EShieldRailTrainOrder Order, const FVector2D& Goal)
{
	M_Order = Order;
	M_Goal = Goal;
	M_Fault = EShieldRailTrainFault::None;
	M_TurnSeconds = 0.0;
	bM_HasToPlan = Order != EShieldRailTrainOrder::Stand;
	bM_HasToReverse = false;
	bM_IsDone = Order == EShieldRailTrainOrder::Stand;
	bM_IsLastRun = false;
}

void FShieldRailTrainPilot::TurnBack()
{
	if (M_Order != EShieldRailTrainOrder::Stand && not bM_IsDone && not bM_IsStuck)
	{
		M_TurnSeconds = 0.0;
		bM_HasToReverse = true;
	}
}

void FShieldRailTrainPilot::Drive(
	const FShieldRailNetwork& Network, const int32 Revision, const TArray<FShieldRailTrainHome>& Homes, const double Seconds,
	const double RoomAhead, FShieldRailTrainMotion& InOutMotion)
{
	using namespace ShieldRailTrainPilotPrivate;
	if (Revision != M_Revision)
	{
		M_Revision = Revision;
		bM_HasToPlan |= not bM_IsDone;
		bM_IsStuck = GetStandsOnCut(Network, InOutMotion);
	}
	if (M_Order == EShieldRailTrainOrder::Stand || bM_IsStuck || bM_HasToReverse)
	{
		InOutMotion.Advance(Seconds, 0.0, RoomAhead);
		if (not bM_HasToReverse || bM_IsStuck || not InOutMotion.GetIsStanding())
		{
			return;
		}
		InOutMotion.Reverse();
		bM_HasToReverse = false;
		bM_HasToPlan = true;
	}
	const bool bIsLineShort = M_Order == EShieldRailTrainOrder::Patrol && bM_IsLapClosed &&
		InOutMotion.GetTrackAhead() < FMath::Min(ShortestLine, M_LapLength * ShortestShareOfLap);
	if (bM_HasToPlan || bIsLineShort)
	{
		bM_HasToPlan = false;
		Plan(Network, Homes, InOutMotion);
	}
	InOutMotion.Advance(Seconds, bM_IsDone || bM_HasToReverse ? 0.0 : TopSpeed, RoomAhead);
	if (InOutMotion.GetTrackAhead() <= LineEnd && InOutMotion.GetIsStanding() && not bM_HasToReverse)
	{
		OnLineEnds(Seconds, InOutMotion);
	}
}

void FShieldRailTrainPilot::OnLineEnds(const double Seconds, FShieldRailTrainMotion& Motion)
{
	if (M_Fault != EShieldRailTrainFault::None || bM_IsDone)
	{
		return;
	}
	const bool bHasArrived = M_Order == EShieldRailTrainOrder::GoTo || bM_IsLastRun;
	if (bHasArrived)
	{
		bM_IsDone = true;
		return;
	}
	M_TurnSeconds += Seconds;
	if (M_Order == EShieldRailTrainOrder::Home || M_TurnSeconds > ShieldRailTrainPilotPrivate::SecondsAtEnd)
	{
		M_TurnSeconds = 0.0;
		bM_HasToReverse = true;
	}
}

void FShieldRailTrainPilot::Refuse(const EShieldRailTrainFault Fault, FShieldRailTrainMotion& Motion)
{
	M_Fault = Fault;
	Motion.StopHere();
}

void FShieldRailTrainPilot::Plan(
	const FShieldRailNetwork& Network, const TArray<FShieldRailTrainHome>& Homes, FShieldRailTrainMotion& Motion)
{
	M_Fault = EShieldRailTrainFault::None;
	if (M_Order == EShieldRailTrainOrder::Patrol)
	{
		PlanPatrol(Network, Homes, Motion);
		return;
	}
	if (M_Order == EShieldRailTrainOrder::GoTo)
	{
		PlanGoTo(Network, Homes, Motion);
		return;
	}
	PlanHome(Network, Homes, Motion);
}

void FShieldRailTrainPilot::PlanPatrol(
	const FShieldRailNetwork& Network, const TArray<FShieldRailTrainHome>& Homes, FShieldRailTrainMotion& Motion)
{
	using namespace ShieldRailTrainPilotPrivate;
	const FShieldRailTrainAccess Access = MakeAccess(Homes);
	const FShieldRailHeading From = FindHeadingOnLine(Network, Motion.GetLine(), Motion.GetPlanStart(), Access);
	bM_IsLapClosed = false;
	if (not From.GetIsValid())
	{
		// Behind the cut that came just now, or beside track that is gone: the other way may still be open.
		Motion.StopHere();
		return;
	}
	const FShieldRailLap Lap = ShieldRailTrainRoutes::FindLap(
		Network, From, GetIsOwnTrack(Network, From, Access) ? Access : FShieldRailTrainAccess(), StopBeforeCut);
	bM_IsLapClosed = Lap.GetIsClosed();
	M_LapLength = Lap.LapLength;
	UE_LOG(LogShieldRailTrainPilot, Log, TEXT("SHIELD_TRAIN_LAP closed=%d lap=%.0f way=%.0f cut=%d from=%s to=%s own_track=%d"),
	       bM_IsLapClosed ? 1 : 0, Lap.LapLength, Lap.Line.GetLength(), Lap.bIsStoppedByCut ? 1 : 0,
	       Lap.Line.Points.IsEmpty() ? TEXT("-") : *Lap.Line.Points[0].ToCompactString(),
	       Lap.Line.Points.IsEmpty() ? TEXT("-") : *Lap.Line.Points.Last().ToCompactString(),
	       GetIsOwnTrack(Network, From, Access) ? 1 : 0);
	Motion.GoOnAlong(Lap.Line);
}

void FShieldRailTrainPilot::PlanGoTo(
	const FShieldRailNetwork& Network, const TArray<FShieldRailTrainHome>& Homes, FShieldRailTrainMotion& Motion)
{
	using namespace ShieldRailTrainPilotPrivate;
	const FShieldRailSpot Goal = ShieldRailTravel::FindNearestSpot(Network, M_Goal, false);
	const FShieldRailTrainAccess Access = MakeAccess(Homes);
	if (not Goal.GetIsValid())
	{
		Refuse(EShieldRailTrainFault::NoWay, Motion);
		return;
	}
	const FVector2D Place(ShieldRailTravel::GetLocation(Network, Goal));
	if (Motion.GetLine().GetPassesNear(Place, ShieldRailKit::HalfGauge, Motion.GetBack(), Motion.GetFront()))
	{
		Motion.StopHere();
		return;
	}
	FShieldRailTrainLine Ahead;
	FShieldRailTrainLine Back;
	const bool bCanGoOn = ShieldRailTrainRoutes::FindWay(
		Network, FindHeadingOnLine(Network, Motion.GetLine(), Motion.GetPlanStart(), Access), Goal, Access, Ahead);
	const FShieldRailTrainLine Reversed = Motion.GetLine().GetReversed();
	const double BackStart = Reversed.GetPlanStart(Reversed.GetLength() - Motion.GetBack());
	const bool bCanGoBack = ShieldRailTrainRoutes::FindWay(
		Network, FindHeadingOnLine(Network, Reversed, BackStart, Access), Goal, Access, Back);
	if (bCanGoOn && (not bCanGoBack || Ahead.GetLength() <= Back.GetLength()))
	{
		Motion.GoOnAlong(Ahead);
		return;
	}
	if (not bCanGoBack)
	{
		Refuse(EShieldRailTrainFault::NoWay, Motion);
		return;
	}
	bM_HasToReverse = true;
}

void FShieldRailTrainPilot::PlanHome(
	const FShieldRailNetwork& Network, const TArray<FShieldRailTrainHome>& Homes, FShieldRailTrainMotion& Motion)
{
	using namespace ShieldRailTrainPilotPrivate;
	bM_IsLastRun = false;
	if (Homes.IsEmpty())
	{
		Refuse(EShieldRailTrainFault::NoRoundhouse, Motion);
		return;
	}
	if (Motion.GetIsMotorLeading())
	{
		PlanHomePastSwitch(Network, Homes, Motion);
		return;
	}
	const FShieldRailTrainLine Way = FindWayIn(
		Network, FindHeadingOnLine(Network, Motion.GetLine(), Motion.GetPlanStart(), MakeAccess(Homes)), Homes, M_HomeExit);
	if (Way.Points.IsEmpty())
	{
		// From here only the motor wagon can go on: it has to pass the switch and come back.
		PlanHomePastSwitch(Network, Homes, Motion);
		return;
	}
	UE_LOG(LogShieldRailTrainPilot, Log, TEXT("SHIELD_TRAIN_HOME way in over exit %d, %.0f long"), M_HomeExit, Way.GetLength());
	Motion.GoOnAlong(Way);
	bM_IsLastRun = true;
}

void FShieldRailTrainPilot::PlanHomePastSwitch(
	const FShieldRailNetwork& Network, const TArray<FShieldRailTrainHome>& Homes, FShieldRailTrainMotion& Motion)
{
	using namespace ShieldRailTrainPilotPrivate;
	const FShieldRailTrainLine Way = FHomeSearch(Network, Homes).Run(Motion);
	if (Way.Points.IsEmpty())
	{
		UE_LOG(LogShieldRailTrainPilot, Log, TEXT("SHIELD_TRAIN_HOME no way from %s, motor_leads=%d"),
		       *Motion.GetSeat(0).Body.GetLocation().ToCompactString(), Motion.GetIsMotorLeading() ? 1 : 0);
		Refuse(EShieldRailTrainFault::NoWay, Motion);
		return;
	}
	UE_LOG(LogShieldRailTrainPilot, Log, TEXT("SHIELD_TRAIN_HOME turns after %.0f, motor_leads=%d"), Way.GetLength(),
	       Motion.GetIsMotorLeading() ? 1 : 0);
	// Changes its leading end where that line ends, see OnLineEnds.
	Motion.GoOnAlong(Way);
}

EShieldRailTrainFault FShieldRailTrainPilot::CheckLoop(
	const FShieldRailNetwork& Network, const FVector2D& Near, const int32 WagonCount)
{
	using namespace ShieldRailTrainPilotPrivate;
	const FShieldRailSpot Spot = ShieldRailTravel::FindNearestSpot(Network, Near, false);
	if (not Spot.GetIsValid())
	{
		return EShieldRailTrainFault::LoopNotBuilt;
	}
	bool bIsCut = false;
	for (const bool bForward : {true, false})
	{
		const FShieldRailLap Lap = ShieldRailTrainRoutes::FindLap(
			Network, {Spot, bForward}, FShieldRailTrainAccess(), StopBeforeCut);
		if (Lap.GetIsClosed())
		{
			const double Longest = Lap.LapLength * LoopShare;
			return ShieldRailTrainKit::GetTrainLength(WagonCount) > Longest ? EShieldRailTrainFault::LoopTooShort
			                                                               : EShieldRailTrainFault::None;
		}
		bIsCut |= Lap.bIsStoppedByCut;
	}
	return bIsCut ? EShieldRailTrainFault::LoopIsCut : EShieldRailTrainFault::LoopNotBuilt;
}

FShieldRailTrainLine FShieldRailTrainPilot::MakeWayOut(
	const FShieldRailNetwork& Network, const FShieldRailTrainHome& Home)
{
	using namespace ShieldRailTrainPilotPrivate;
	const FShieldRailTrainAccess Access = MakeAccess({Home});
	const FVector InnerEnd = ShieldRailTravel::GetLocation(Network, Home.InnerEnd);
	const FShieldRailHeading From = ShieldRailTrainRoutes::FindHeading(
		Network, FVector2D(InnerEnd), FVector2D(InnerEnd - Home.TableCentre).GetSafeNormal(), Access);
	FShieldRailTrainLine Line;
	if (not From.GetIsValid())
	{
		return Line;
	}
	const FShieldRailLap Lap = ShieldRailTrainRoutes::FindLap(Network, From, Access, StopBeforeCut);
	if (Lap.Line.Points.Num() < 2)
	{
		return Line;
	}
	Line.AddPoint(FVector(FVector2D(Home.TableCentre), InnerEnd.Z));
	Line.Append(Lap.Line);
	return Line;
}

double FShieldRailTrainPilot::GetRoomOutside(const FShieldRailNetwork& Network, const FShieldRailRegion& Region)
{
	double Longest = 0.0;
	for (const FShieldRailTrack* Track : {ShieldRailSpur::Find(Network, Region), ShieldRailSpur::FindSecond(Network, Region)})
	{
		const FShieldRailStretch* First = Track == nullptr ? nullptr : Network.FindStretchOnTrack(Track->Id, 0.0);
		if (First == nullptr)
		{
			continue;
		}
		const FShieldRailLap Lap = ShieldRailTrainRoutes::FindLap(
			Network, {{First->Id, 0.0}, true}, ShieldRailTrainPilotPrivate::MakeAccess({{Track->Id}}),
			ShieldRailTrainPilotPrivate::StopBeforeCut);
		UE_LOG(LogShieldRailTrainPilot, Verbose, TEXT("SHIELD_TRAIN_ROOM plate=%s yaw=%.0f track=%d closed=%d outside=%.0f ends=%s"),
		       *Region.Centre.ToString(), Region.YawDegrees, Track->Id, Lap.GetIsClosed() ? 1 : 0,
		       Lap.Line.GetLength() - Track->Length,
		       Lap.Line.Points.IsEmpty() ? TEXT("-") : *Lap.Line.Points.Last().ToCompactString());
		Longest = FMath::Max(Longest, Lap.GetIsClosed() ? UE_DOUBLE_BIG_NUMBER : Lap.Line.GetLength() - Track->Length);
	}
	return Longest;
}

bool FShieldRailTrainPilot::GetHasWayOut(const FShieldRailNetwork& Network, const FShieldRailRegion& Region)
{
	// The bend that joins the exit to the loop, with something to spare.
	constexpr double ClearOfPoints = 1200.0;
	return GetRoomOutside(Network, Region) >=
		ClearOfPoints + ShieldRailTrainKit::GetTrainLength(ShieldRailRoundhouseKit::StallCount);
}
