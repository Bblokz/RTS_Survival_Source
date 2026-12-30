// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailJunctions.h"

namespace ShieldRailJunctionsPrivate
{
	// Two arms that turn less than this run straight on.
	constexpr double StraightOnDegrees = 2.0;
	// Track further from a node than this does not matter to its junction.
	constexpr double LongestArm = 4000.0;
	constexpr double SmallestTrim = 300.0;
	constexpr double LargestTrim = 1800.0;
	constexpr double TrimStep = 100.0;
	constexpr double RadiusTolerance = 1.01;
	constexpr double LargestArcAngle = 2.7;
	// Arms this far apart have no sleepers in common.
	constexpr double SeparatedDistance = 500.0;
	constexpr double SeparationStep = 50.0;
	constexpr double LargestSeparation = 2400.0;
	constexpr double RoomTolerance = 1.0;
	// Track kept clear at a dead end for its buffer stop.
	constexpr double DeadEndRoom = 100.0;
	constexpr double OpenEndSnapDistance = 400.0;
	// A junction draws a crossing that is no further along its arm than this.
	constexpr double FarthestOwnCrossing = 2400.0;
	// How much of the track on both sides of a crossing belongs to it: over the passing track, where the bends of the
	// junction come over it beside the crossing, and along the track that is crossed.
	constexpr double PassingReach = 900.0;
	constexpr double CrossedReach = 500.0;

	/** @return Whether every arm can be reached from every other; track that only crosses counts apart. */
	bool GetIsConnected(
		const TArray<FShieldRailArm>& Arms, const TArray<FShieldRailRoute>& Routes, const int32 SkippedRoute = INDEX_NONE)
	{
		TArray<int32> Groups;
		for (int32 ArmIndex = 0; ArmIndex < Arms.Num(); ++ArmIndex)
		{
			Groups.Add(ArmIndex);
		}
		for (int32 RouteIndex = 0; RouteIndex < Routes.Num(); ++RouteIndex)
		{
			if (RouteIndex == SkippedRoute)
			{
				continue;
			}
			const int32 Kept = Groups[Routes[RouteIndex].FirstArm];
			const int32 Replaced = Groups[Routes[RouteIndex].SecondArm];
			for (int32& Group : Groups)
			{
				Group = Group == Replaced ? Kept : Group;
			}
		}
		for (int32 ArmIndex = 0; ArmIndex < Arms.Num(); ++ArmIndex)
		{
			const int32 FirstOfKind = Arms.IndexOfByPredicate([&Arms, ArmIndex](const FShieldRailArm& Arm)
			{
				return Arm.bOnlyCrosses == Arms[ArmIndex].bOnlyCrosses;
			});
			if (Groups[ArmIndex] != Groups[FirstOfKind])
			{
				return false;
			}
		}
		return true;
	}

	bool GetComesFirst(const FShieldRailRoute& Left, const FShieldRailRoute& Right)
	{
		if (Left.Trim != Right.Trim)
		{
			return Left.Trim > Right.Trim;
		}
		return Left.FirstArm != Right.FirstArm ? Left.FirstArm < Right.FirstArm : Left.SecondArm < Right.SecondArm;
	}

	/** Drops bends, longest first, that a test points out and that no arm needs to stay connected. */
	template <typename PredicateType>
	void DropSpareBends(const TArray<FShieldRailArm>& Arms, TArray<FShieldRailRoute>& InOutRoutes, PredicateType GetShouldDrop)
	{
		TArray<FShieldRailRoute> Bends = InOutRoutes.FilterByPredicate([](const FShieldRailRoute& Route)
		{
			return Route.Trim > 0.0;
		});
		Bends.StableSort(&GetComesFirst);
		for (const FShieldRailRoute& Bend : Bends)
		{
			if (not GetShouldDrop(Bend))
			{
				continue;
			}
			const int32 RouteIndex = InOutRoutes.IndexOfByPredicate([&Bend](const FShieldRailRoute& Route)
			{
				return Route.FirstArm == Bend.FirstArm && Route.SecondArm == Bend.SecondArm;
			});
			if (GetIsConnected(Arms, InOutRoutes, RouteIndex))
			{
				InOutRoutes.RemoveAt(RouteIndex);
			}
		}
	}

	double GetLargestTrim(const TArray<FShieldRailRoute>& Routes, const int32 ArmIndex)
	{
		double Trim = 0.0;
		for (const FShieldRailRoute& Route : Routes)
		{
			Trim = Route.GetUsesArm(ArmIndex) ? FMath::Max(Trim, Route.Trim) : Trim;
		}
		return Trim;
	}

	double GetSmallestTrim(const TArray<FShieldRailRoute>& Routes, const int32 ArmIndex)
	{
		TOptional<double> Trim;
		for (const FShieldRailRoute& Route : Routes)
		{
			if (Route.GetUsesArm(ArmIndex))
			{
				Trim = FMath::Min(Trim.Get(Route.Trim), Route.Trim);
			}
		}
		return Trim.Get(0.0);
	}

	/** @return The room an arm cannot do without: what is left when every bend on it that can go is gone. */
	double GetEssentialRoom(const FShieldRailJunction& Junction, const int32 ArmIndex)
	{
		TArray<FShieldRailRoute> Routes = Junction.Routes;
		DropSpareBends(Junction.GetArms(), Routes, [ArmIndex](const FShieldRailRoute& Route)
		{
			return Route.GetUsesArm(ArmIndex);
		});
		return GetLargestTrim(Routes, ArmIndex);
	}

	bool MakeBend(const FShieldRailArm& First, const FShieldRailArm& Second, const double Trim, FShieldRailCurve& OutCurve)
	{
		return FShieldRailCurve::MakeBiarc(
			First.Curve.GetPoint(Trim), First.Curve.GetYawAt(Trim) + UE_DOUBLE_PI,
			Second.Curve.GetPoint(Trim), Second.Curve.GetYawAt(Trim), OutCurve);
	}

	bool GetIsBendAllowed(const FShieldRailCurve& Curve)
	{
		return not Curve.Segments.ContainsByPredicate([](const FShieldRailSegment& Segment)
		{
			const double Curvature = FMath::Abs(Segment.Curvature);
			return Curvature * ShieldRailKit::SmallestRadius > RadiusTolerance ||
				Curvature * Segment.Length >= LargestArcAngle;
		});
	}

	/** Adds the route between two arms with the smallest bend that is not too tight, if there is one. */
	void AddRoute(
		const TArray<FShieldRailArm>& Arms, const int32 FirstArm, const int32 SecondArm, TArray<FShieldRailRoute>& OutRoutes)
	{
		const FShieldRailArm& First = Arms[FirstArm];
		const FShieldRailArm& Second = Arms[SecondArm];
		FShieldRailRoute Route;
		Route.FirstArm = FirstArm;
		Route.SecondArm = SecondArm;
		Route.TurnDegrees = FMath::Abs(FMath::RadiansToDegrees(ShieldRailMath::WrapAngle(
			First.Curve.GetYawAt(0.0) + UE_DOUBLE_PI - Second.Curve.GetYawAt(0.0))));
		if (Route.TurnDegrees < StraightOnDegrees)
		{
			OutRoutes.Add(Route);
			return;
		}
		if (Route.TurnDegrees > ShieldRailRules::LargestTurnDegrees || First.bOnlyCrosses != Second.bOnlyCrosses)
		{
			return;
		}
		const double Longest = FMath::Min3(LargestTrim, First.Length + 0.5, Second.Length + 0.5);
		Route.Trim = FMath::Max(
			ShieldRailKit::SmallestRadius * FMath::Tan(FMath::DegreesToRadians(Route.TurnDegrees * 0.5)), SmallestTrim);
		for (; Route.Trim <= Longest; Route.Trim += TrimStep)
		{
			if (MakeBend(First, Second, Route.Trim, Route.Curve) && GetIsBendAllowed(Route.Curve))
			{
				OutRoutes.Add(Route);
				return;
			}
		}
	}

	TArray<double> GetSeparations(const TArray<FShieldRailArm>& Arms)
	{
		TArray<double> Separations;
		Separations.Init(0.0, Arms.Num());
		for (int32 FirstArm = 0; FirstArm < Arms.Num(); ++FirstArm)
		{
			for (int32 SecondArm = FirstArm + 1; SecondArm < Arms.Num(); ++SecondArm)
			{
				const FShieldRailArm& First = Arms[FirstArm];
				const FShieldRailArm& Second = Arms[SecondArm];
				const double Longest = FMath::Min3(LargestSeparation, First.Length, Second.Length);
				double Distance = SeparationStep;
				while (Distance < Longest &&
					FVector2D::Distance(First.Curve.GetPoint(Distance), Second.Curve.GetPoint(Distance)) < SeparatedDistance)
				{
					Distance += SeparationStep;
				}
				Separations[FirstArm] = FMath::Max(Separations[FirstArm], Distance);
				Separations[SecondArm] = FMath::Max(Separations[SecondArm], Distance);
			}
		}
		return Separations;
	}
}

int32 FShieldRailJunction::FindArm(const FShieldRailStretchEnd& End) const
{
	return GetArms().IndexOfByPredicate([&End](const FShieldRailArm& Arm) { return Arm.End == End; });
}

FShieldRailJunctionSolver::FShieldRailJunctionSolver(const FShieldRailNetwork& Network)
	: M_Network(Network)
{
	for (const FShieldRailStretch& Stretch : Network.GetStretches())
	{
		M_EndsByNode.FindOrAdd(Stretch.StartNodeId).Add({Stretch.Id, true});
		M_EndsByNode.FindOrAdd(Stretch.EndNodeId).Add({Stretch.Id, false});
	}
}

const TArray<FShieldRailStretchEnd>& FShieldRailJunctionSolver::GetEnds(const int32 NodeId) const
{
	static const TArray<FShieldRailStretchEnd> NoEnds;
	const TArray<FShieldRailStretchEnd>* Ends = M_EndsByNode.Find(NodeId);
	return Ends == nullptr ? NoEnds : *Ends;
}

bool FShieldRailJunctionSolver::GetIsJoint(const int32 NodeId) const
{
	const TArray<FShieldRailStretchEnd>& Ends = GetEnds(NodeId);
	if (Ends.Num() != 2)
	{
		return false;
	}
	const double Turn = ShieldRailMath::WrapAngle(
		M_Network.GetOutwardYaw(Ends[0]) - M_Network.GetOutwardYaw(Ends[1]) - UE_DOUBLE_PI);
	return FMath::Abs(Turn) < FMath::DegreesToRadians(ShieldRailJunctionsPrivate::StraightOnDegrees);
}

bool FShieldRailJunctionSolver::GetIsPlainCrossing(const int32 NodeId) const
{
	if (const bool* bIsKnown = M_PlainCrossings.Find(NodeId))
	{
		return *bIsKnown;
	}
	return M_PlainCrossings.Add(NodeId, M_Network.GetIsPlainCrossing(GetEnds(NodeId)));
}

TOptional<FShieldRailStretchEnd> FShieldRailJunctionSolver::FindStraightOn(
	const int32 NodeId, const FShieldRailStretchEnd& Arrival) const
{
	const bool bIsPlainCrossing = GetIsPlainCrossing(NodeId);
	if (not bIsPlainCrossing && not GetIsJoint(NodeId))
	{
		return {};
	}
	const bool bIsPassing = M_Network.GetIsPassing(Arrival.StretchId);
	for (const FShieldRailStretchEnd& End : GetEnds(NodeId))
	{
		if (not (End == Arrival) && (not bIsPlainCrossing || M_Network.GetIsPassing(End.StretchId) == bIsPassing))
		{
			return End;
		}
	}
	return {};
}

int32 FShieldRailJunctionSolver::FindCrossingOwner(const int32 NodeId) const
{
	if (const int32* Known = M_CrossingOwners.Find(NodeId))
	{
		return *Known;
	}
	int32 Owner = INDEX_NONE;
	if (GetIsPlainCrossing(NodeId))
	{
		double Nearest = ShieldRailJunctionsPrivate::FarthestOwnCrossing;
		for (const FShieldRailArm& Arm : FindWithAllBends(NodeId)->GetArms())
		{
			const bool bIsNearer = not Arm.bOnlyCrosses && Arm.FarNodeId != INDEX_NONE && Arm.FarNodeId != NodeId &&
				Arm.Length < Nearest && GetEnds(Arm.FarNodeId).Num() > 2;
			if (bIsNearer)
			{
				Nearest = Arm.Length;
				Owner = Arm.FarNodeId;
			}
		}
	}
	return M_CrossingOwners.Add(NodeId, Owner);
}

bool FShieldRailJunctionSolver::GetIsDrawnByOther(const int32 NodeId) const
{
	return FindCrossingOwner(NodeId) != INDEX_NONE;
}

TArray<FShieldRailCrossingOver> FShieldRailJunctionSolver::GetCrossingsOver(const FShieldRailJunction& Junction) const
{
	TArray<FShieldRailCrossingOver> Crossings;
	const TArray<FShieldRailArm>& Arms = Junction.GetArms();
	for (int32 ArmIndex = 0; ArmIndex < Arms.Num(); ++ArmIndex)
	{
		for (const FShieldRailArmSpan& Span : Arms[ArmIndex].Spans)
		{
			const FShieldRailStretch* Stretch = M_Network.FindStretch(Span.StretchId);
			const int32 NodeId = Span.bRunsOutward ? Stretch->EndNodeId : Stretch->StartNodeId;
			const bool bIsKnown = Crossings.ContainsByPredicate(
				[NodeId](const FShieldRailCrossingOver& Known) { return Known.NodeId == NodeId; });
			if (bIsKnown || FindCrossingOwner(NodeId) != Junction.NodeId)
			{
				continue;
			}
			FShieldRailCrossingOver Crossing;
			Crossing.NodeId = NodeId;
			Crossing.ArmIndex = ArmIndex;
			Crossing.ArmDistance = Span.ArmStart + Span.Length;
			for (const FShieldRailArm& Arm : FindWithAllBends(NodeId)->GetArms())
			{
				if (not Arm.bOnlyCrosses)
				{
					continue;
				}
				// The switch at the end of the passing track draws its own part.
				const FShieldRailJunction* Far = Arm.FarNodeId == INDEX_NONE ? nullptr : FindJunction(Arm.FarNodeId);
				const int32 FarArm = Far == nullptr ? INDEX_NONE : Far->FindArm(Arm.FarEnd);
				const double FarZone =
					FarArm == INDEX_NONE ? 0.0 : FMath::Max(Far->LargestTrims[FarArm], Far->Separations[FarArm]);
				Crossing.PassingArms.Add(Arm);
				Crossing.Reaches.Add(
					FMath::Clamp(Arm.Length - FarZone, 0.0, ShieldRailJunctionsPrivate::PassingReach));
			}
			Crossings.Add(MoveTemp(Crossing));
		}
	}
	return Crossings;
}

bool FShieldRailJunctionSolver::GetIsSupply(const int32 StretchId) const
{
	const FShieldRailStretch* Stretch = M_Network.FindStretch(StretchId);
	const FShieldRailTrack* Track = Stretch == nullptr ? nullptr : M_Network.FindTrack(Stretch->TrackId);
	return Track != nullptr && Track->Source == EShieldRailTrackSource::Supply;
}

FShieldRailArm FShieldRailJunctionSolver::MakeArm(const int32 NodeId, const FShieldRailStretchEnd& End) const
{
	FShieldRailArm Arm;
	Arm.End = End;
	Arm.bOnlyCrosses = GetIsSupply(End.StretchId) || (GetIsPlainCrossing(NodeId) && M_Network.GetIsPassing(End.StretchId));
	FShieldRailStretchEnd NextEnd = End;
	while (Arm.Length <= ShieldRailJunctionsPrivate::LongestArm)
	{
		const FShieldRailStretch* Stretch = M_Network.FindStretch(NextEnd.StretchId);
		if (Stretch == nullptr)
		{
			return Arm;
		}
		const double StretchLength = Stretch->Curve.GetLength();
		Arm.Curve.Append(NextEnd.bAtStart ? Stretch->Curve : Stretch->Curve.GetReversed());
		Arm.Spans.Add({Stretch->Id, NextEnd.bAtStart, Arm.Length, StretchLength});
		Arm.Length += StretchLength;
		const int32 NextNodeId = NextEnd.bAtStart ? Stretch->EndNodeId : Stretch->StartNodeId;
		const FShieldRailStretchEnd ArrivalEnd = {Stretch->Id, not NextEnd.bAtStart};
		const TOptional<FShieldRailStretchEnd> StraightOn =
			NextNodeId == NodeId ? TOptional<FShieldRailStretchEnd>() : FindStraightOn(NextNodeId, ArrivalEnd);
		if (not StraightOn.IsSet())
		{
			Arm.FarNodeId = NextNodeId;
			Arm.FarEnd = ArrivalEnd;
			return Arm;
		}
		NextEnd = StraightOn.GetValue();
	}
	return Arm;
}

const FShieldRailJunction* FShieldRailJunctionSolver::FindWithAllBends(const int32 NodeId) const
{
	if (const TUniquePtr<FShieldRailJunction>* Known = M_WithAllBends.Find(NodeId))
	{
		return Known->Get();
	}
	const TArray<FShieldRailStretchEnd>& Ends = GetEnds(NodeId);
	if (Ends.Num() < 2 || GetIsJoint(NodeId))
	{
		M_WithAllBends.Add(NodeId, nullptr);
		return nullptr;
	}
	TArray<FShieldRailArm> Arms;
	for (const FShieldRailStretchEnd& End : Ends)
	{
		Arms.Add(MakeArm(NodeId, End));
	}
	TUniquePtr<FShieldRailJunction> Junction = MakeUnique<FShieldRailJunction>();
	Junction->NodeId = NodeId;
	for (int32 FirstArm = 0; FirstArm < Arms.Num(); ++FirstArm)
	{
		for (int32 SecondArm = FirstArm + 1; SecondArm < Arms.Num(); ++SecondArm)
		{
			ShieldRailJunctionsPrivate::AddRoute(Arms, FirstArm, SecondArm, Junction->Routes);
		}
	}
	Junction->SharedArms = MakeShared<TArray<FShieldRailArm>>(MoveTemp(Arms));
	return M_WithAllBends.Add(NodeId, MoveTemp(Junction)).Get();
}

const FShieldRailJunction* FShieldRailJunctionSolver::FindWithLikelyBends(const int32 NodeId) const
{
	using namespace ShieldRailJunctionsPrivate;
	if (const TUniquePtr<FShieldRailJunction>* Known = M_WithLikelyBends.Find(NodeId))
	{
		return Known->Get();
	}
	const FShieldRailJunction* AllBends = FindWithAllBends(NodeId);
	if (AllBends == nullptr)
	{
		M_WithLikelyBends.Add(NodeId, nullptr);
		return nullptr;
	}
	TUniquePtr<FShieldRailJunction> Junction = MakeUnique<FShieldRailJunction>(*AllBends);
	TArray<double> Rooms;
	for (const FShieldRailArm& Arm : Junction->GetArms())
	{
		const FShieldRailJunction* Far = Arm.FarNodeId == INDEX_NONE ? nullptr : FindWithAllBends(Arm.FarNodeId);
		const int32 FarArm = Far == nullptr ? INDEX_NONE : Far->FindArm(Arm.FarEnd);
		Rooms.Add(FarArm == INDEX_NONE ? TNumericLimits<double>::Max() : Arm.Length - GetEssentialRoom(*Far, FarArm));
	}
	DropSpareBends(Junction->GetArms(), Junction->Routes, [&Rooms](const FShieldRailRoute& Route)
	{
		return Route.Trim > FMath::Min(Rooms[Route.FirstArm], Rooms[Route.SecondArm]) + RoomTolerance;
	});
	return M_WithLikelyBends.Add(NodeId, MoveTemp(Junction)).Get();
}

const FShieldRailJunction* FShieldRailJunctionSolver::FindJunction(const int32 NodeId) const
{
	if (const TUniquePtr<FShieldRailJunction>* Known = M_Solved.Find(NodeId))
	{
		return Known->Get();
	}
	const FShieldRailJunction* Likely = FindWithLikelyBends(NodeId);
	if (Likely == nullptr)
	{
		M_Solved.Add(NodeId, nullptr);
		return nullptr;
	}
	TUniquePtr<FShieldRailJunction> Solved = Solve(NodeId, *Likely);
	return M_Solved.Add(NodeId, MoveTemp(Solved)).Get();
}

double FShieldRailJunctionSolver::GetRoomForArm(
	const int32 NodeId, const int32 ArmIndex, const FShieldRailJunction& Likely) const
{
	using namespace ShieldRailJunctionsPrivate;
	const FShieldRailArm& Arm = Likely.GetArms()[ArmIndex];
	if (Arm.FarNodeId == INDEX_NONE)
	{
		return TNumericLimits<double>::Max();
	}
	const FShieldRailJunction* Far = FindWithLikelyBends(Arm.FarNodeId);
	const int32 FarArm = Far == nullptr ? INDEX_NONE : Far->FindArm(Arm.FarEnd);
	if (FarArm == INDEX_NONE)
	{
		return Arm.Length;
	}
	const double Available = Arm.Length + RoomTolerance;
	const double Wanted = GetLargestTrim(Likely.Routes, ArmIndex);
	const double FarWanted = GetLargestTrim(Far->Routes, FarArm);
	if (Wanted + FarWanted <= Available)
	{
		return Arm.Length;
	}
	// Both junctions come to the same answer about who gives way, whichever of them is worked out first.
	const bool bGoesFirst = NodeId != Arm.FarNodeId ? NodeId < Arm.FarNodeId : ArmIndex < FarArm;
	const double Essential = GetEssentialRoom(Likely, ArmIndex);
	const double FarEssential = GetEssentialRoom(*Far, FarArm);
	const bool bCanHaveAll = Wanted + FarEssential <= Available;
	const bool bFarCanHaveAll = Essential + FarWanted <= Available;
	if (bCanHaveAll && (bGoesFirst || not bFarCanHaveAll))
	{
		return Arm.Length;
	}
	if (bFarCanHaveAll)
	{
		return Arm.Length - FarWanted;
	}
	if (Essential + FarEssential <= Available)
	{
		return bGoesFirst ? Essential : Arm.Length - FarEssential;
	}
	return Arm.Length * 0.5;
}

TUniquePtr<FShieldRailJunction> FShieldRailJunctionSolver::Solve(
	const int32 NodeId, const FShieldRailJunction& Likely) const
{
	using namespace ShieldRailJunctionsPrivate;
	TUniquePtr<FShieldRailJunction> Junction = MakeUnique<FShieldRailJunction>(Likely);
	const TArray<FShieldRailArm>& Arms = Junction->GetArms();
	Junction->bIsConnected = GetIsConnected(Arms, Junction->Routes);
	TArray<double> Rooms;
	for (int32 ArmIndex = 0; ArmIndex < Arms.Num(); ++ArmIndex)
	{
		Rooms.Add(GetRoomForArm(NodeId, ArmIndex, Likely));
	}
	const auto GetRoom = [&Rooms](const FShieldRailRoute& Route)
	{
		return FMath::Min(Rooms[Route.FirstArm], Rooms[Route.SecondArm]);
	};
	if (Junction->bIsConnected)
	{
		DropSpareBends(Arms, Junction->Routes, [&GetRoom](const FShieldRailRoute& Route)
		{
			return Route.Trim > GetRoom(Route) + RoomTolerance;
		});
	}
	for (FShieldRailRoute& Route : Junction->Routes)
	{
		if (Route.Trim <= GetRoom(Route) + RoomTolerance)
		{
			continue;
		}
		// Too tight, but still drawn, so that a preview shows where the trouble is.
		Route.Trim = GetRoom(Route);
		if (not MakeBend(Arms[Route.FirstArm], Arms[Route.SecondArm], Route.Trim, Route.Curve))
		{
			Route.Curve = FShieldRailCurve();
		}
		Route.bIsTooTight = true;
		Junction->bIsTooTight = true;
	}
	for (int32 ArmIndex = 0; ArmIndex < Arms.Num(); ++ArmIndex)
	{
		Junction->SmallestTrims.Add(GetSmallestTrim(Junction->Routes, ArmIndex));
		Junction->LargestTrims.Add(GetLargestTrim(Junction->Routes, ArmIndex));
	}
	Junction->Separations = GetSeparations(Arms);
	return Junction;
}

TArray<double> FShieldRailJunctionSolver::GetSleeperZones(const FShieldRailJunction& Junction) const
{
	TArray<double> Zones;
	const TArray<FShieldRailArm>& Arms = Junction.GetArms();
	const TArray<FShieldRailCrossingOver> Crossings = GetCrossingsOver(Junction);
	for (int32 ArmIndex = 0; ArmIndex < Arms.Num(); ++ArmIndex)
	{
		const FShieldRailArm& Arm = Arms[ArmIndex];
		const double LargestTrim = Junction.LargestTrims[ArmIndex];
		double Zone = FMath::Max(LargestTrim, Junction.Separations[ArmIndex]);
		for (const FShieldRailCrossingOver& Crossing : Crossings)
		{
			Zone = Crossing.ArmIndex == ArmIndex
				       ? FMath::Max(Zone, Crossing.ArmDistance + ShieldRailJunctionsPrivate::CrossedReach)
				       : Zone;
		}
		Zone = FMath::Min(Zone, Arm.Length);
		const FShieldRailJunction* Far = Arm.FarNodeId == INDEX_NONE ? nullptr : FindJunction(Arm.FarNodeId);
		const int32 FarArm = Far == nullptr ? INDEX_NONE : Far->FindArm(Arm.FarEnd);
		if (FarArm != INDEX_NONE)
		{
			const double FarZone = FMath::Max(Far->LargestTrims[FarArm], Far->Separations[FarArm]);
			Zone = Zone + FarZone > Arm.Length ? FMath::Max(LargestTrim, Arm.Length * Zone / (Zone + FarZone)) : Zone;
		}
		Zones.Add(Zone);
	}
	return Zones;
}

double FShieldRailJunctionSolver::GetRoomTakenAtEnd(const FShieldRailStretchEnd& End, const int32 NodeId) const
{
	const TOptional<FShieldRailStretchEnd> StraightOn = FindStraightOn(NodeId, End);
	const FShieldRailJunction* Junction = StraightOn.IsSet() ? nullptr : FindJunction(NodeId);
	if (Junction != nullptr)
	{
		const int32 ArmIndex = Junction->FindArm(End);
		return ArmIndex == INDEX_NONE ? 0.0 : Junction->LargestTrims[ArmIndex];
	}
	const TArray<FShieldRailStretchEnd>& Ends = GetEnds(NodeId);
	if (Ends.Num() == 1)
	{
		return ShieldRailJunctionsPrivate::DeadEndRoom;
	}
	if (not StraightOn.IsSet() || StraightOn->StretchId == End.StretchId)
	{
		return 0.0;
	}
	// The track runs on, so the next stretch gives room as well.
	const FShieldRailArm Beyond = MakeArm(NodeId, StraightOn.GetValue());
	const FShieldRailJunction* Far = Beyond.FarNodeId == INDEX_NONE ? nullptr : FindJunction(Beyond.FarNodeId);
	const int32 FarArm = Far == nullptr ? INDEX_NONE : Far->FindArm(Beyond.FarEnd);
	return (FarArm == INDEX_NONE ? 0.0 : Far->LargestTrims[FarArm]) - Beyond.Length;
}

bool FShieldRailJunctionSolver::GetJoinRange(
	const int32 StretchId, const double RoomTowardsStart, const double RoomTowardsEnd, FVector2D& OutRange) const
{
	const FShieldRailStretch* Stretch = M_Network.FindStretch(StretchId);
	if (Stretch == nullptr || GetIsSupply(StretchId))
	{
		return false;
	}
	const double Length = Stretch->Curve.GetLength();
	const double StartRoom = GetRoomTakenAtEnd({StretchId, true}, Stretch->StartNodeId);
	const double EndRoom = GetRoomTakenAtEnd({StretchId, false}, Stretch->EndNodeId);
	OutRange.X = FMath::Max(StartRoom + RoomTowardsStart, ShieldRailJunctionsPrivate::RoomTolerance);
	OutRange.Y = Length - FMath::Max(EndRoom + RoomTowardsEnd, ShieldRailJunctionsPrivate::RoomTolerance);
	return OutRange.X <= OutRange.Y;
}

bool FShieldRailJunctionSolver::FindOpenEnd(
	const FVector2D& Point, const double SnapDistance, FShieldRailJoinSpot& OutSpot) const
{
	double Nearest = FMath::Min(SnapDistance, ShieldRailJunctionsPrivate::OpenEndSnapDistance);
	bool bIsFound = false;
	for (const FShieldRailNode& Node : M_Network.GetNodes())
	{
		const TArray<FShieldRailStretchEnd>& Ends = GetEnds(Node.Id);
		const double Distance = FVector2D::Distance(FVector2D(Node.Location), Point);
		if (Ends.Num() != 1 || Distance > Nearest || (bIsFound && Distance == Nearest) || GetIsSupply(Ends[0].StretchId))
		{
			continue;
		}
		bIsFound = true;
		Nearest = Distance;
		OutSpot.Join = FShieldRailJoin::MakeNode(Node.Id);
		OutSpot.Location = FVector2D(Node.Location);
		OutSpot.Yaw = M_Network.GetOutwardYaw(Ends[0]) + UE_DOUBLE_PI;
	}
	return bIsFound;
}

EShieldRailRefusal FShieldRailJunctionSolver::FindJoinSpot(
	const FVector2D& Point, const double SnapDistance, const double JoinDegrees, FShieldRailJoinSpot& OutSpot) const
{
	constexpr double SameDistance = 1.0e-6;
	if (FindOpenEnd(Point, SnapDistance, OutSpot))
	{
		return EShieldRailRefusal::None;
	}
	const double Room = FMath::Max(
		ShieldRailJunctionsPrivate::SmallestTrim,
		ShieldRailKit::SmallestRadius * FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(JoinDegrees, 0.0, 90.0) * 0.5)));
	bool bIsTrackNear = false;
	double Nearest = TNumericLimits<double>::Max();
	for (const FShieldRailStretch& Stretch : M_Network.GetStretches())
	{
		double Gap = 0.0;
		const double Wanted = Stretch.Curve.GetNearestDistance(Point, Gap);
		if (Gap > SnapDistance || GetIsSupply(Stretch.Id))
		{
			continue;
		}
		bIsTrackNear = true;
		FVector2D Range;
		if (not GetJoinRange(Stretch.Id, Room, Room, Range))
		{
			continue;
		}
		const double Distance = FMath::Clamp(Wanted, Range.X, Range.Y);
		const FVector2D Location = Stretch.Curve.GetPoint(Distance);
		const double SlidGap = FVector2D::Distance(Location, Point);
		if (SlidGap > SnapDistance || SlidGap >= Nearest - SameDistance)
		{
			continue;
		}
		Nearest = SlidGap;
		OutSpot.Join = FShieldRailJoin::MakeTrack(Stretch.TrackId, Stretch.TrackStart + Distance);
		OutSpot.Location = Location;
		OutSpot.Yaw = Stretch.Curve.GetYawAt(Distance);
	}
	if (Nearest < TNumericLimits<double>::Max())
	{
		return EShieldRailRefusal::None;
	}
	return bIsTrackNear ? EShieldRailRefusal::NoRoomForJunction : EShieldRailRefusal::InvalidJoin;
}
