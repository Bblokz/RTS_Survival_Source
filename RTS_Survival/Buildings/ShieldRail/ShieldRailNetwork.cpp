// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailNetwork.h"

#include "Algo/AllOf.h"
#include "Algo/BinarySearch.h"
#include "ShieldRailJunctions.h"

namespace ShieldRailNetworkPrivate
{
	// Meetings this near a joined end are the join itself.
	constexpr double JoinedEndLength = 50.0;
	constexpr double SmallestGeneratedTrack = 25.0;
	// A split this near the end of a stretch uses the node there.
	constexpr double SplitEndTolerance = 1.0;
	// A cut that only touches a stretch does not close it.
	constexpr double SmallestClosingCut = 50.0;
	// Within this length of a join two tracks may still lie close together.
	constexpr double JoinSpacingLength = 2000.0;
	constexpr double LargestPinnedStep = 60.0;
	constexpr double PinFallOff = 1000.0;

	template <typename ElementType>
	int32 FindIndexById(const TArray<ElementType>& Elements, const int32 Id)
	{
		return Algo::BinarySearchBy(Elements, Id, &ElementType::Id);
	}

	template <typename ElementType>
	const ElementType* FindById(const TArray<ElementType>& Elements, const int32 Id)
	{
		const int32 Index = FindIndexById(Elements, Id);
		return Elements.IsValidIndex(Index) ? &Elements[Index] : nullptr;
	}

	// Open track between two nodes that routes are counted over; one route may use it, in either direction.
	struct FFlowEdge
	{
		int32 StartNodeId = INDEX_NONE;
		int32 EndNodeId = INDEX_NONE;
		// One from start to end, minus one the other way.
		int32 Flow = 0;
	};

	/** @return Where the edge leads from a node, or none when it is not there or already used that way. */
	int32 GetFreeEnd(const FFlowEdge& Edge, const int32 NodeId)
	{
		if (Edge.StartNodeId == NodeId && Edge.Flow < 1)
		{
			return Edge.EndNodeId;
		}
		return Edge.EndNodeId == NodeId && Edge.Flow > -1 ? Edge.StartNodeId : INDEX_NONE;
	}

	/** Marks the way back from a node to where the search started as used. */
	void UseRoute(const TMap<int32, int32>& EdgeInto, int32 NodeId, TArray<FFlowEdge>& InOutEdges)
	{
		for (int32 EdgeIndex = EdgeInto[NodeId]; EdgeIndex != INDEX_NONE; EdgeIndex = EdgeInto[NodeId])
		{
			FFlowEdge& Edge = InOutEdges[EdgeIndex];
			const bool bIsForward = Edge.EndNodeId == NodeId;
			Edge.Flow += bIsForward ? 1 : -1;
			NodeId = bIsForward ? Edge.StartNodeId : Edge.EndNodeId;
		}
	}

	/** @return Whether one more route fits beside those already marked on the edges; it is marked too. */
	bool AddFlow(const TArray<int32>& From, const TArray<int32>& To, TArray<FFlowEdge>& InOutEdges)
	{
		TMap<int32, int32> EdgeInto;
		for (const int32 NodeId : From)
		{
			EdgeInto.Add(NodeId, INDEX_NONE);
		}
		TArray<int32> Reached = From;
		for (int32 ReachedIndex = 0; ReachedIndex < Reached.Num(); ++ReachedIndex)
		{
			const int32 NodeId = Reached[ReachedIndex];
			if (To.Contains(NodeId))
			{
				UseRoute(EdgeInto, NodeId, InOutEdges);
				return true;
			}
			for (int32 EdgeIndex = 0; EdgeIndex < InOutEdges.Num(); ++EdgeIndex)
			{
				const int32 NextNodeId = GetFreeEnd(InOutEdges[EdgeIndex], NodeId);
				if (NextNodeId != INDEX_NONE && not EdgeInto.Contains(NextNodeId))
				{
					EdgeInto.Add(NextNodeId, EdgeIndex);
					Reached.Add(NextNodeId);
				}
			}
		}
		return false;
	}

	bool GetIsClosed(const FShieldRailCurve& Curve, const FShieldRailNewTrack& NewTrack)
	{
		return not NewTrack.StartJoin.GetIsJoined() && not NewTrack.EndJoin.GetIsJoined() &&
			FVector2D::Distance(Curve.GetPoint(0.0), Curve.GetPoint(Curve.GetLength())) < 1.0;
	}

	bool GetIsGentle(const FShieldRailCurve& Curve)
	{
		constexpr double SlopeTolerance = 1.05;
		const double SteepestSlope = FMath::Tan(FMath::DegreesToRadians(ShieldRailKit::SteepestDegrees)) * SlopeTolerance;
		for (int32 KnotIndex = 1; KnotIndex < Curve.Knots.Num(); ++KnotIndex)
		{
			const FShieldRailHeightKnot& From = Curve.Knots[KnotIndex - 1];
			const FShieldRailHeightKnot& To = Curve.Knots[KnotIndex];
			if (FMath::Abs(To.Height - From.Height) > (To.Distance - From.Distance) * SteepestSlope + 0.01)
			{
				return false;
			}
		}
		return true;
	}

	bool GetDoesCrossItself(const FShieldRailCurve& Curve)
	{
		const int32 SegmentCount = Curve.Segments.Num();
		const bool bIsClosed = FVector2D::Distance(Curve.GetPoint(0.0), Curve.GetPoint(Curve.GetLength())) < 1.0;
		for (int32 FirstIndex = 0; FirstIndex < SegmentCount; ++FirstIndex)
		{
			for (int32 SecondIndex = FirstIndex + 2; SecondIndex < SegmentCount; ++SecondIndex)
			{
				const bool bIsClosingPair = bIsClosed && FirstIndex == 0 && SecondIndex == SegmentCount - 1;
				if (not bIsClosingPair &&
					FShieldRailCurve::GetDoSegmentsMeet(Curve.Segments[FirstIndex], Curve.Segments[SecondIndex]))
				{
					return true;
				}
			}
		}
		return false;
	}
}

int32 FShieldRailTrack::GetSectionCount() const
{
	return FMath::Max(1, FMath::RoundToInt32(Length / ShieldRailKit::RepairSectionLength));
}

FShieldRailJoin FShieldRailJoin::MakeNode(const int32 InNodeId)
{
	FShieldRailJoin Join;
	Join.Kind = EShieldRailJoinKind::Node;
	Join.NodeId = InNodeId;
	return Join;
}

FShieldRailJoin FShieldRailJoin::MakeTrack(const int32 InTrackId, const double InTrackDistance)
{
	FShieldRailJoin Join;
	Join.Kind = EShieldRailJoinKind::Track;
	Join.TrackId = InTrackId;
	Join.TrackDistance = InTrackDistance;
	return Join;
}

const FShieldRailNode* FShieldRailNetwork::FindNode(const int32 NodeId) const
{
	return ShieldRailNetworkPrivate::FindById(M_Nodes, NodeId);
}

const FShieldRailStretch* FShieldRailNetwork::FindStretch(const int32 StretchId) const
{
	return ShieldRailNetworkPrivate::FindById(M_Stretches, StretchId);
}

const FShieldRailTrack* FShieldRailNetwork::FindTrack(const int32 TrackId) const
{
	return ShieldRailNetworkPrivate::FindById(M_Tracks, TrackId);
}

const FShieldRailStretch* FShieldRailNetwork::FindStretchOnTrack(const int32 TrackId, const double TrackDistance) const
{
	constexpr double Tolerance = 1.0e-3;
	return M_Stretches.FindByPredicate([TrackId, TrackDistance](const FShieldRailStretch& Stretch)
	{
		return Stretch.TrackId == TrackId && TrackDistance >= Stretch.TrackStart - Tolerance &&
			TrackDistance <= Stretch.TrackStart + Stretch.Curve.GetLength() + Tolerance;
	});
}

TArray<FShieldRailStretchEnd> FShieldRailNetwork::GetEndsAtNode(const int32 NodeId) const
{
	TArray<FShieldRailStretchEnd> Ends;
	for (const FShieldRailStretch& Stretch : M_Stretches)
	{
		if (Stretch.StartNodeId == NodeId)
		{
			Ends.Add({Stretch.Id, true});
		}
		if (Stretch.EndNodeId == NodeId)
		{
			Ends.Add({Stretch.Id, false});
		}
	}
	return Ends;
}

double FShieldRailNetwork::GetOutwardYaw(const FShieldRailStretchEnd& End) const
{
	const FShieldRailStretch* Stretch = FindStretch(End.StretchId);
	if (Stretch == nullptr)
	{
		return 0.0;
	}
	return End.bAtStart
		       ? Stretch->Curve.GetYawAt(0.0)
		       : Stretch->Curve.GetYawAt(Stretch->Curve.GetLength()) + UE_DOUBLE_PI;
}

bool FShieldRailNetwork::GetIsPassing(const int32 StretchId) const
{
	const FShieldRailStretch* Stretch = FindStretch(StretchId);
	const FShieldRailTrack* Track = Stretch == nullptr ? nullptr : FindTrack(Stretch->TrackId);
	return Track != nullptr && Track->Source == EShieldRailTrackSource::Passing;
}

bool FShieldRailNetwork::GetIsPlainCrossing(const TArray<FShieldRailStretchEnd>& Ends) const
{
	constexpr double StraightOnDegrees = 2.0;
	if (Ends.Num() != 4)
	{
		return false;
	}
	TArray<FShieldRailStretchEnd, TInlineAllocator<4>> Passing;
	TArray<FShieldRailStretchEnd, TInlineAllocator<4>> Others;
	for (const FShieldRailStretchEnd& End : Ends)
	{
		const FShieldRailTrack* Track = FindTrack(FindStretch(End.StretchId)->TrackId);
		if (Track == nullptr || Track->Source == EShieldRailTrackSource::Supply)
		{
			return false;
		}
		(Track->Source == EShieldRailTrackSource::Passing ? Passing : Others).Add(End);
	}
	const auto GetRunsOn = [this](const TArray<FShieldRailStretchEnd, TInlineAllocator<4>>& Pair)
	{
		return Pair.Num() == 2 && FMath::Abs(ShieldRailMath::WrapAngle(
			GetOutwardYaw(Pair[0]) - GetOutwardYaw(Pair[1]) - UE_DOUBLE_PI)) < FMath::DegreesToRadians(StraightOnDegrees);
	};
	return GetRunsOn(Passing) && GetRunsOn(Others);
}

double FShieldRailNetwork::GetJoinHeight(const FShieldRailJoin& Join, const double Fallback) const
{
	if (Join.Kind == EShieldRailJoinKind::Node)
	{
		const FShieldRailNode* Node = FindNode(Join.NodeId);
		return Node == nullptr ? Fallback : Node->Location.Z;
	}
	if (Join.Kind == EShieldRailJoinKind::Track)
	{
		const FShieldRailStretch* Stretch = FindStretchOnTrack(Join.TrackId, Join.TrackDistance);
		return Stretch == nullptr ? Fallback : Stretch->Curve.GetHeight(Join.TrackDistance - Stretch->TrackStart);
	}
	return Fallback;
}

int32 FShieldRailNetwork::AddNode(const FVector& Location)
{
	M_Nodes.Add({M_NextId, Location});
	return M_NextId++;
}

int32 FShieldRailNetwork::SplitStretch(const int32 StretchId, const double Distance)
{
	const int32 StretchIndex = ShieldRailNetworkPrivate::FindIndexById(M_Stretches, StretchId);
	if (not M_Stretches.IsValidIndex(StretchIndex))
	{
		return INDEX_NONE;
	}
	const FShieldRailStretch Original = M_Stretches[StretchIndex];
	const int32 NodeId = AddNode(Original.Curve.GetLocation(Distance));
	FShieldRailStretch SecondHalf;
	SecondHalf.Id = M_NextId++;
	SecondHalf.TrackId = Original.TrackId;
	SecondHalf.TrackStart = Original.TrackStart + Distance;
	SecondHalf.StartNodeId = NodeId;
	SecondHalf.EndNodeId = Original.EndNodeId;
	SecondHalf.Curve = Original.Curve.GetPart(Distance, Original.Curve.GetLength());
	M_Stretches[StretchIndex].EndNodeId = NodeId;
	M_Stretches[StretchIndex].Curve = Original.Curve.GetPart(0.0, Distance);
	M_Stretches.Add(MoveTemp(SecondHalf));
	return NodeId;
}

int32 FShieldRailNetwork::SplitTrack(const int32 TrackId, const double TrackDistance)
{
	using namespace ShieldRailNetworkPrivate;
	const FShieldRailStretch* Stretch = FindStretchOnTrack(TrackId, TrackDistance);
	if (Stretch == nullptr)
	{
		return INDEX_NONE;
	}
	const double Distance = TrackDistance - Stretch->TrackStart;
	if (Distance < SplitEndTolerance)
	{
		return Stretch->StartNodeId;
	}
	if (Distance > Stretch->Curve.GetLength() - SplitEndTolerance)
	{
		return Stretch->EndNodeId;
	}
	return SplitStretch(Stretch->Id, Distance);
}

int32 FShieldRailNetwork::ResolveJoin(const FShieldRailJoin& Join, const FVector& Location)
{
	switch (Join.Kind)
	{
	case EShieldRailJoinKind::Node:
		return FindNode(Join.NodeId) == nullptr ? INDEX_NONE : Join.NodeId;
	case EShieldRailJoinKind::Track:
		return SplitTrack(Join.TrackId, Join.TrackDistance);
	default:
		return AddNode(Location);
	}
}

TOptional<double> FShieldRailNetwork::GetPieceDistanceAtDeadEnd(const int32 NodeId) const
{
	const TArray<FShieldRailStretchEnd> Ends = GetEndsAtNode(NodeId);
	if (Ends.Num() != 1)
	{
		return TOptional<double>();
	}
	const FShieldRailStretch* Stretch = FindStretch(Ends[0].StretchId);
	const FShieldRailTrack* Track = Stretch == nullptr ? nullptr : FindTrack(Stretch->TrackId);
	if (Track == nullptr)
	{
		return TOptional<double>();
	}
	const double StartDistance = Track->Phase + Stretch->TrackStart;
	return Ends[0].bAtStart ? -StartDistance : StartDistance + Stretch->Curve.GetLength();
}

double FShieldRailNetwork::GetPhaseForNewTrack(const FShieldRailNewTrack& NewTrack, const double Length) const
{
	if (NewTrack.StartJoin.Kind == EShieldRailJoinKind::Node)
	{
		const TOptional<double> StartDistance = GetPieceDistanceAtDeadEnd(NewTrack.StartJoin.NodeId);
		if (StartDistance.IsSet())
		{
			return StartDistance.GetValue();
		}
	}
	if (NewTrack.EndJoin.Kind == EShieldRailJoinKind::Node)
	{
		const TOptional<double> EndDistance = GetPieceDistanceAtDeadEnd(NewTrack.EndJoin.NodeId);
		if (EndDistance.IsSet())
		{
			return -EndDistance.GetValue() - Length;
		}
	}
	return 0.0;
}

EShieldRailRefusal FShieldRailNetwork::FindCrossings(
	const FShieldRailCurve& Curve, const FShieldRailNewTrack& NewTrack, TArray<FPlannedCrossing>& OutCrossings) const
{
	using namespace ShieldRailNetworkPrivate;
	constexpr double AngleTolerance = 0.5;
	const double Length = Curve.GetLength();
	for (const FShieldRailStretch& Stretch : M_Stretches)
	{
		for (const FShieldRailCurveCrossing& Crossing : FShieldRailCurve::GetCrossings(Curve, Stretch.Curve))
		{
			const bool bIsJoin =
				(NewTrack.StartJoin.GetIsJoined() && Crossing.FirstDistance < JoinedEndLength) ||
				(NewTrack.EndJoin.GetIsJoined() && Crossing.FirstDistance > Length - JoinedEndLength);
			if (bIsJoin)
			{
				continue;
			}
			const double Angle = FMath::Abs(FMath::RadiansToDegrees(ShieldRailMath::WrapAngle(
				Curve.GetYawAt(Crossing.FirstDistance) - Stretch.Curve.GetYawAt(Crossing.SecondDistance))));
			if (FMath::Min(Angle, 180.0 - Angle) < ShieldRailRules::SmallestJoinDegrees - AngleTolerance)
			{
				return EShieldRailRefusal::CrossingTooShallow;
			}
			OutCrossings.Add({
				Crossing.FirstDistance, Stretch.TrackId, Stretch.TrackStart + Crossing.SecondDistance,
				Stretch.Curve.GetHeight(Crossing.SecondDistance)
			});
		}
	}
	OutCrossings.StableSort([](const FPlannedCrossing& Left, const FPlannedCrossing& Right)
	{
		return Left.CurveDistance < Right.CurveDistance;
	});
	// Both halves of a track that was split at the crossing report it.
	for (int32 CrossingIndex = OutCrossings.Num() - 1; CrossingIndex >= 1; --CrossingIndex)
	{
		if (OutCrossings[CrossingIndex].CurveDistance - OutCrossings[CrossingIndex - 1].CurveDistance <= JoinedEndLength)
		{
			OutCrossings.RemoveAt(CrossingIndex);
		}
	}
	return EShieldRailRefusal::None;
}

EShieldRailRefusal FShieldRailNetwork::CheckSpacing(
	const FShieldRailCurve& Curve, const FShieldRailNewTrack& NewTrack, const TArray<FPlannedCrossing>& Crossings) const
{
	using namespace ShieldRailNetworkPrivate;
	constexpr double SampleStep = 200.0;
	const double Length = Curve.GetLength();
	const int32 SampleCount = FMath::Max(1, FMath::CeilToInt32(Length / SampleStep));
	for (int32 SampleIndex = 0; SampleIndex <= SampleCount; ++SampleIndex)
	{
		const double Distance = Length * SampleIndex / SampleCount;
		const bool bIsNearJoin =
			(NewTrack.StartJoin.GetIsJoined() && Distance < JoinSpacingLength) ||
			(NewTrack.EndJoin.GetIsJoined() && Distance > Length - JoinSpacingLength) ||
			Crossings.ContainsByPredicate([Distance](const FPlannedCrossing& Crossing)
			{
				return FMath::Abs(Crossing.CurveDistance - Distance) < JoinSpacingLength;
			});
		if (bIsNearJoin)
		{
			continue;
		}
		const FVector2D Point = Curve.GetPoint(Distance);
		const bool bIsTooClose = M_Stretches.ContainsByPredicate([&Point](const FShieldRailStretch& Stretch)
		{
			return Stretch.Curve.GetGapTo(Point) < ShieldRailRules::SmallestTrackSpacing;
		});
		if (bIsTooClose)
		{
			return EShieldRailRefusal::TooCloseToTrack;
		}
	}
	return EShieldRailRefusal::None;
}

EShieldRailRefusal FShieldRailNetwork::PinCurveHeights(
	const FShieldRailNewTrack& NewTrack, const TArray<FPlannedCrossing>& Crossings, FShieldRailCurve& InOutCurve) const
{
	using namespace ShieldRailNetworkPrivate;
	const double Length = InOutCurve.GetLength();
	// A pin may not reach another pinned spot, or it would move that.
	const auto TryPin = [&InOutCurve, &NewTrack](const double Distance, const double Height, const double FallOff)
	{
		if (not NewTrack.bAllowsTightBends && FMath::Abs(InOutCurve.GetHeight(Distance) - Height) > LargestPinnedStep)
		{
			return false;
		}
		InOutCurve.PinHeight(Distance, Height, FMath::Min(PinFallOff, FallOff));
		return true;
	};
	bool bAllFit = true;
	double PreviousDistance = 0.0;
	for (int32 CrossingIndex = 0; CrossingIndex < Crossings.Num(); ++CrossingIndex)
	{
		const FPlannedCrossing& Crossing = Crossings[CrossingIndex];
		const double NextDistance =
			Crossings.IsValidIndex(CrossingIndex + 1) ? Crossings[CrossingIndex + 1].CurveDistance : Length;
		const double FallOff = FMath::Max(
			JoinedEndLength, FMath::Min(Crossing.CurveDistance - PreviousDistance, NextDistance - Crossing.CurveDistance));
		bAllFit &= TryPin(Crossing.CurveDistance, Crossing.Height, FallOff);
		PreviousDistance = Crossing.CurveDistance;
	}
	const double StartFallOff = Crossings.IsEmpty() ? Length : Crossings[0].CurveDistance;
	bAllFit &= TryPin(0.0, GetJoinHeight(NewTrack.StartJoin, InOutCurve.GetHeight(0.0)), StartFallOff);
	bAllFit &= TryPin(Length, GetJoinHeight(NewTrack.EndJoin, InOutCurve.GetHeight(Length)), Length - PreviousDistance);
	const bool bIsGentle = NewTrack.bAllowsTightBends || GetIsGentle(InOutCurve);
	return bAllFit && bIsGentle ? EShieldRailRefusal::None : EShieldRailRefusal::TooSteep;
}

EShieldRailRefusal FShieldRailNetwork::CheckNodeAngles(const int32 NodeId) const
{
	constexpr double AngleTolerance = 0.5;
	const TArray<FShieldRailStretchEnd> Ends = GetEndsAtNode(NodeId);
	for (int32 FirstIndex = 0; FirstIndex < Ends.Num(); ++FirstIndex)
	{
		for (int32 SecondIndex = FirstIndex + 1; SecondIndex < Ends.Num(); ++SecondIndex)
		{
			const double Angle = FMath::Abs(FMath::RadiansToDegrees(ShieldRailMath::WrapAngle(
				GetOutwardYaw(Ends[FirstIndex]) - GetOutwardYaw(Ends[SecondIndex]))));
			if (Angle < ShieldRailRules::SmallestJoinDegrees - AngleTolerance)
			{
				return EShieldRailRefusal::CrossingTooShallow;
			}
		}
	}
	return EShieldRailRefusal::None;
}

EShieldRailRefusal FShieldRailNetwork::CheckJunctions(const TArray<int32>& NodeIds) const
{
	const FShieldRailJunctionSolver Solver(*this);
	const auto GetFits = [&Solver](const int32 NodeId)
	{
		const FShieldRailJunction* Junction = Solver.FindJunction(NodeId);
		return Junction == nullptr || (Junction->bIsConnected && not Junction->bIsTooTight);
	};
	for (const int32 NodeId : NodeIds)
	{
		if (not GetFits(NodeId))
		{
			return EShieldRailRefusal::NoRoomForJunction;
		}
		const FShieldRailJunction* Junction = Solver.FindJunction(NodeId);
		if (Junction == nullptr)
		{
			continue;
		}
		const bool bAreNeighboursFine = Algo::AllOf(Junction->GetArms(), [&GetFits](const FShieldRailArm& Arm)
		{
			return Arm.FarNodeId == INDEX_NONE || GetFits(Arm.FarNodeId);
		});
		if (not bAreNeighboursFine)
		{
			return EShieldRailRefusal::NoRoomForJunction;
		}
	}
	return EShieldRailRefusal::None;
}

EShieldRailRefusal FShieldRailNetwork::InsertTrack(
	const FShieldRailCurve& Curve, const FShieldRailNewTrack& NewTrack, const TArray<FPlannedCrossing>& Crossings,
	int32& OutTrackId)
{
	const double Length = Curve.GetLength();
	FShieldRailTrack Track;
	Track.Length = Length;
	Track.Phase = GetPhaseForNewTrack(NewTrack, Length);
	Track.Source = NewTrack.Source;
	Track.bIsBuilt = NewTrack.bIsBuilt;

	TArray<int32> NodeIds;
	TArray<double> Distances;
	NodeIds.Add(ResolveJoin(NewTrack.StartJoin, Curve.GetLocation(0.0)));
	Distances.Add(0.0);
	for (const FPlannedCrossing& Crossing : Crossings)
	{
		NodeIds.Add(SplitTrack(Crossing.TrackId, Crossing.TrackDistance));
		Distances.Add(Crossing.CurveDistance);
	}
	NodeIds.Add(ShieldRailNetworkPrivate::GetIsClosed(Curve, NewTrack)
		            ? NodeIds[0]
		            : ResolveJoin(NewTrack.EndJoin, Curve.GetLocation(Length)));
	Distances.Add(Length);
	if (NodeIds.Contains(INDEX_NONE))
	{
		return EShieldRailRefusal::InvalidJoin;
	}

	Track.Id = M_NextId++;
	OutTrackId = Track.Id;
	M_Tracks.Add(MoveTemp(Track));
	for (int32 PartIndex = 0; PartIndex + 1 < NodeIds.Num(); ++PartIndex)
	{
		FShieldRailStretch Stretch;
		Stretch.Id = M_NextId++;
		Stretch.TrackId = OutTrackId;
		Stretch.TrackStart = Distances[PartIndex];
		Stretch.StartNodeId = NodeIds[PartIndex];
		Stretch.EndNodeId = NodeIds[PartIndex + 1];
		Stretch.Curve = Curve.GetPart(Distances[PartIndex], Distances[PartIndex + 1]);
		M_Stretches.Add(MoveTemp(Stretch));
	}
	if (NewTrack.bAllowsTightBends)
	{
		return EShieldRailRefusal::None;
	}
	for (const int32 NodeId : {NodeIds[0], NodeIds.Last()})
	{
		const EShieldRailRefusal Refusal = CheckNodeAngles(NodeId);
		if (Refusal != EShieldRailRefusal::None)
		{
			return Refusal;
		}
	}
	return CheckJunctions(NodeIds);
}

EShieldRailRefusal FShieldRailNetwork::AddTrack(
	const FShieldRailCurve& Curve, const FShieldRailNewTrack& NewTrack, int32& OutTrackId)
{
	using namespace ShieldRailNetworkPrivate;
	OutTrackId = INDEX_NONE;
	const double ShortestLength = NewTrack.bAllowsTightBends ? SmallestGeneratedTrack : ShieldRailRules::ShortestTrack;
	if (Curve.GetLength() < ShortestLength)
	{
		return EShieldRailRefusal::TooShort;
	}
	if (GetDoesCrossItself(Curve))
	{
		return EShieldRailRefusal::CrossesItself;
	}
	TArray<FPlannedCrossing> Crossings;
	EShieldRailRefusal Refusal = FindCrossings(Curve, NewTrack, Crossings);
	FShieldRailCurve PinnedCurve = Curve;
	if (Refusal == EShieldRailRefusal::None)
	{
		Refusal = PinCurveHeights(NewTrack, Crossings, PinnedCurve);
	}
	if (Refusal != EShieldRailRefusal::None)
	{
		return Refusal;
	}
	FShieldRailNetwork Changed = *this;
	int32 NewTrackId = INDEX_NONE;
	Refusal = Changed.InsertTrack(PinnedCurve, NewTrack, Crossings, NewTrackId);
	if (Refusal == EShieldRailRefusal::None && not NewTrack.bAllowsTightBends)
	{
		Refusal = CheckSpacing(Curve, NewTrack, Crossings);
	}
	if (Refusal != EShieldRailRefusal::None)
	{
		return Refusal;
	}
	*this = MoveTemp(Changed);
	OutTrackId = NewTrackId;
	return EShieldRailRefusal::None;
}

void FShieldRailNetwork::RemoveNode(const int32 NodeId)
{
	const int32 NodeIndex = ShieldRailNetworkPrivate::FindIndexById(M_Nodes, NodeId);
	if (M_Nodes.IsValidIndex(NodeIndex))
	{
		M_Nodes.RemoveAt(NodeIndex);
	}
	for (FShieldRailAnchor& Anchor : M_Anchors)
	{
		Anchor.NodeIds.Remove(NodeId);
	}
}

void FShieldRailNetwork::CleanNode(const int32 NodeId)
{
	using namespace ShieldRailNetworkPrivate;
	const TArray<FShieldRailStretchEnd> Ends = GetEndsAtNode(NodeId);
	if (Ends.IsEmpty())
	{
		RemoveNode(NodeId);
		return;
	}
	if (Ends.Num() != 2 || Ends[0].StretchId == Ends[1].StretchId || Ends[0].bAtStart == Ends[1].bAtStart)
	{
		return;
	}
	const int32 FirstIndex = FindIndexById(M_Stretches, Ends[0].bAtStart ? Ends[1].StretchId : Ends[0].StretchId);
	const int32 SecondIndex = FindIndexById(M_Stretches, Ends[0].bAtStart ? Ends[0].StretchId : Ends[1].StretchId);
	FShieldRailStretch& First = M_Stretches[FirstIndex];
	const FShieldRailStretch& Second = M_Stretches[SecondIndex];
	const bool bRunsOn = First.TrackId == Second.TrackId &&
		FMath::Abs(First.TrackStart + First.Curve.GetLength() - Second.TrackStart) <= SplitEndTolerance;
	if (not bRunsOn)
	{
		return;
	}
	First.Curve.Append(Second.Curve);
	First.Curve.MergeSplitSegments();
	First.EndNodeId = Second.EndNodeId;
	M_Stretches.RemoveAt(SecondIndex);
	RemoveNode(NodeId);
}

void FShieldRailNetwork::RemoveStretch(const int32 StretchId, const bool bMergeLeftovers)
{
	using namespace ShieldRailNetworkPrivate;
	const int32 StretchIndex = FindIndexById(M_Stretches, StretchId);
	if (not M_Stretches.IsValidIndex(StretchIndex))
	{
		return;
	}
	const int32 TrackId = M_Stretches[StretchIndex].TrackId;
	const int32 NodeIds[] = {M_Stretches[StretchIndex].StartNodeId, M_Stretches[StretchIndex].EndNodeId};
	M_Stretches.RemoveAt(StretchIndex);
	for (const int32 NodeId : NodeIds)
	{
		if (bMergeLeftovers || GetEndsAtNode(NodeId).IsEmpty())
		{
			CleanNode(NodeId);
		}
	}
	const bool bIsTrackLeft = M_Stretches.ContainsByPredicate([TrackId](const FShieldRailStretch& Stretch)
	{
		return Stretch.TrackId == TrackId;
	});
	if (not bIsTrackLeft)
	{
		M_Tracks.RemoveAt(FindIndexById(M_Tracks, TrackId));
	}
}

void FShieldRailNetwork::RemoveTrack(const int32 TrackId)
{
	TArray<int32> StretchIds;
	for (const FShieldRailStretch& Stretch : M_Stretches)
	{
		if (Stretch.TrackId == TrackId)
		{
			StretchIds.Add(Stretch.Id);
		}
	}
	for (const int32 StretchId : StretchIds)
	{
		RemoveStretch(StretchId);
	}
}

void FShieldRailNetwork::RemoveSection(const int32 TrackId, const int32 SectionIndex)
{
	const FShieldRailTrack* Track = FindTrack(TrackId);
	if (Track == nullptr || SectionIndex < 0 || SectionIndex >= Track->GetSectionCount())
	{
		return;
	}
	const double From = SectionIndex * Track->GetSectionLength();
	const double To = From + Track->GetSectionLength();
	SplitTrack(TrackId, From);
	SplitTrack(TrackId, To);
	SetSectionCut(TrackId, SectionIndex, false);
	TArray<int32> StretchIds;
	for (const FShieldRailStretch& Stretch : M_Stretches)
	{
		const double Middle = Stretch.TrackStart + Stretch.Curve.GetLength() * 0.5;
		if (Stretch.TrackId == TrackId && Middle > From && Middle < To)
		{
			StretchIds.Add(Stretch.Id);
		}
	}
	for (const int32 StretchId : StretchIds)
	{
		RemoveStretch(StretchId);
	}
}

void FShieldRailNetwork::MergeSplitTracks()
{
	TArray<int32> NodeIds;
	for (const FShieldRailNode& Node : M_Nodes)
	{
		NodeIds.Add(Node.Id);
	}
	for (const int32 NodeId : NodeIds)
	{
		CleanNode(NodeId);
	}
}

void FShieldRailNetwork::SetTrackBuilt(const int32 TrackId, const bool bIsBuilt)
{
	const int32 TrackIndex = ShieldRailNetworkPrivate::FindIndexById(M_Tracks, TrackId);
	if (M_Tracks.IsValidIndex(TrackIndex))
	{
		M_Tracks[TrackIndex].bIsBuilt = bIsBuilt;
	}
}

void FShieldRailNetwork::SetTrackRanges(const int32 TrackId, const TArray<FShieldRailTrackRange>& Ranges)
{
	const int32 TrackIndex = ShieldRailNetworkPrivate::FindIndexById(M_Tracks, TrackId);
	if (M_Tracks.IsValidIndex(TrackIndex))
	{
		M_Tracks[TrackIndex].Ranges = Ranges;
	}
}

void FShieldRailNetwork::SetSectionCut(const int32 TrackId, const int32 SectionIndex, const bool bIsCut)
{
	const int32 TrackIndex = ShieldRailNetworkPrivate::FindIndexById(M_Tracks, TrackId);
	if (not M_Tracks.IsValidIndex(TrackIndex) || SectionIndex < 0 ||
		SectionIndex >= M_Tracks[TrackIndex].GetSectionCount())
	{
		return;
	}
	TArray<int32>& CutSections = M_Tracks[TrackIndex].CutSections;
	if (not bIsCut)
	{
		CutSections.Remove(SectionIndex);
		return;
	}
	CutSections.AddUnique(SectionIndex);
	CutSections.Sort();
}

int32 FShieldRailNetwork::GetSectionAt(const int32 TrackId, const double TrackDistance) const
{
	const FShieldRailTrack* Track = FindTrack(TrackId);
	if (Track == nullptr)
	{
		return INDEX_NONE;
	}
	return FMath::Clamp(FMath::FloorToInt32(TrackDistance / Track->GetSectionLength()), 0, Track->GetSectionCount() - 1);
}

TArray<FVector2D> FShieldRailNetwork::GetCutsOnStretch(const FShieldRailStretch& Stretch) const
{
	constexpr double Tolerance = 1.0e-3;
	TArray<FVector2D> Cuts;
	const FShieldRailTrack* Track = FindTrack(Stretch.TrackId);
	if (Track == nullptr || Track->CutSections.IsEmpty())
	{
		return Cuts;
	}
	const double SectionLength = Track->GetSectionLength();
	const double StretchLength = Stretch.Curve.GetLength();
	for (const int32 SectionIndex : Track->CutSections)
	{
		const double From = FMath::Max(SectionIndex * SectionLength - Stretch.TrackStart, 0.0);
		const double To = FMath::Min((SectionIndex + 1) * SectionLength - Stretch.TrackStart, StretchLength);
		if (To - From <= Tolerance)
		{
			continue;
		}
		if (not Cuts.IsEmpty() && From - Cuts.Last().Y < Tolerance)
		{
			Cuts.Last().Y = To;
			continue;
		}
		Cuts.Add(FVector2D(From, To));
	}
	return Cuts;
}

bool FShieldRailNetwork::GetIsStretchClosed(const FShieldRailStretch& Stretch) const
{
	const double ClosingCut = FMath::Min(
		ShieldRailNetworkPrivate::SmallestClosingCut, Stretch.Curve.GetLength() * 0.5);
	return GetCutsOnStretch(Stretch).ContainsByPredicate([ClosingCut](const FVector2D& Cut)
	{
		return Cut.Y - Cut.X > ClosingCut;
	});
}

TArray<FShieldRailNetwork::FRouteEnds> FShieldRailNetwork::GetRouteEnds(const EShieldRailCutRule CutRule) const
{
	TMap<int32, TArray<FShieldRailStretchEnd>> EndsByNode;
	for (const FShieldRailStretch& Stretch : M_Stretches)
	{
		EndsByNode.FindOrAdd(Stretch.StartNodeId).Add({Stretch.Id, true});
		EndsByNode.FindOrAdd(Stretch.EndNodeId).Add({Stretch.Id, false});
	}
	TSet<int32> PlainCrossings;
	for (const TPair<int32, TArray<FShieldRailStretchEnd>>& Node : EndsByNode)
	{
		if (GetIsPlainCrossing(Node.Value))
		{
			PlainCrossings.Add(Node.Key);
		}
	}
	TArray<FRouteEnds> Routes;
	for (int32 StretchIndex = 0; StretchIndex < M_Stretches.Num(); ++StretchIndex)
	{
		const FShieldRailStretch& Stretch = M_Stretches[StretchIndex];
		const FShieldRailTrack* Track = FindTrack(Stretch.TrackId);
		const EShieldRailTrackSource Source = Track == nullptr ? EShieldRailTrackSource::Loop : Track->Source;
		if (Source == EShieldRailTrackSource::Supply ||
			(CutRule == EShieldRailCutRule::ClosesRoute && GetIsStretchClosed(Stretch)))
		{
			continue;
		}
		const auto GetRouteNode = [&PlainCrossings, Source](const int32 NodeId)
		{
			const bool bIsApart = Source == EShieldRailTrackSource::Passing && PlainCrossings.Contains(NodeId);
			// Never the same as INDEX_NONE, because ids start at one.
			return bIsApart ? -NodeId - 1 : NodeId;
		};
		Routes.Add({StretchIndex, GetRouteNode(Stretch.StartNodeId), GetRouteNode(Stretch.EndNodeId)});
	}
	return Routes;
}

TArray<int32> FShieldRailNetwork::GetNodesReachableFrom(
	const TArray<int32>& NodeIds, const EShieldRailCutRule CutRule) const
{
	TMap<int32, TArray<int32>> Neighbours;
	for (const FRouteEnds& Route : GetRouteEnds(CutRule))
	{
		Neighbours.FindOrAdd(Route.StartNodeId).Add(Route.EndNodeId);
		Neighbours.FindOrAdd(Route.EndNodeId).Add(Route.StartNodeId);
	}
	TSet<int32> Seen(NodeIds);
	TArray<int32> Reached = NodeIds;
	for (int32 ReachedIndex = 0; ReachedIndex < Reached.Num(); ++ReachedIndex)
	{
		const TArray<int32>* NextNodes = Neighbours.Find(Reached[ReachedIndex]);
		if (NextNodes == nullptr)
		{
			continue;
		}
		for (const int32 NextNode : *NextNodes)
		{
			if (not Seen.Contains(NextNode))
			{
				Seen.Add(NextNode);
				Reached.Add(NextNode);
			}
		}
	}
	Reached.RemoveAll([](const int32 NodeId) { return NodeId < 0; });
	Reached.Sort();
	return Reached;
}

TArray<int32> FShieldRailNetwork::GetNodesLinkedToHQ() const
{
	TArray<int32> HQNodeIds;
	for (const FShieldRailAnchor& Anchor : M_Anchors)
	{
		if (not Anchor.bIsHQ)
		{
			continue;
		}
		for (const int32 NodeId : Anchor.NodeIds)
		{
			HQNodeIds.AddUnique(NodeId);
		}
	}
	return GetNodesReachableFrom(HQNodeIds);
}

bool FShieldRailNetwork::GetIsAnyNodeInRegion(const TArray<int32>& SortedNodeIds, const int32 RegionId) const
{
	const FShieldRailAnchor* Anchor = M_Anchors.FindByPredicate([RegionId](const FShieldRailAnchor& Candidate)
	{
		return Candidate.RegionId == RegionId;
	});
	return Anchor != nullptr && Anchor->NodeIds.ContainsByPredicate([&SortedNodeIds](const int32 NodeId)
	{
		return Algo::BinarySearch(SortedNodeIds, NodeId) != INDEX_NONE;
	});
}

bool FShieldRailNetwork::GetIsRegionLinkedToHQ(const int32 RegionId) const
{
	return GetIsAnyNodeInRegion(GetNodesLinkedToHQ(), RegionId);
}

int32 FShieldRailNetwork::GetRouteCountToHQ(const int32 RegionId, const int32 LargestCount) const
{
	const FShieldRailAnchor* Region = M_Anchors.FindByPredicate([RegionId](const FShieldRailAnchor& Anchor)
	{
		return Anchor.RegionId == RegionId;
	});
	const FShieldRailAnchor* HQ = M_Anchors.FindByPredicate([](const FShieldRailAnchor& Anchor) { return Anchor.bIsHQ; });
	if (Region == nullptr || HQ == nullptr)
	{
		return 0;
	}
	TArray<ShieldRailNetworkPrivate::FFlowEdge> Edges;
	for (const FRouteEnds& Route : GetRouteEnds(EShieldRailCutRule::ClosesRoute))
	{
		Edges.Add({Route.StartNodeId, Route.EndNodeId, 0});
	}
	int32 Count = 0;
	while (Count < LargestCount && ShieldRailNetworkPrivate::AddFlow(Region->NodeIds, HQ->NodeIds, Edges))
	{
		++Count;
	}
	return Count;
}

TArray<int32> FShieldRailNetwork::GetNodesThatLoseHQ(const int32 TrackId, const int32 SectionIndex) const
{
	FShieldRailNetwork CutNetwork = *this;
	CutNetwork.SetSectionCut(TrackId, SectionIndex, true);
	const TArray<int32> LinkedAfter = CutNetwork.GetNodesLinkedToHQ();
	TArray<int32> LostNodes = GetNodesLinkedToHQ();
	LostNodes.RemoveAll([&LinkedAfter](const int32 NodeId)
	{
		return Algo::BinarySearch(LinkedAfter, NodeId) != INDEX_NONE;
	});
	return LostNodes;
}

TArray<int32> FShieldRailNetwork::GetRegionsThatLoseHQ(const int32 TrackId, const int32 SectionIndex) const
{
	FShieldRailNetwork CutNetwork = *this;
	CutNetwork.SetSectionCut(TrackId, SectionIndex, true);
	const TArray<int32> LinkedBefore = GetNodesLinkedToHQ();
	const TArray<int32> LinkedAfter = CutNetwork.GetNodesLinkedToHQ();
	TArray<int32> LostRegions;
	for (const FShieldRailAnchor& Anchor : M_Anchors)
	{
		if (GetIsAnyNodeInRegion(LinkedBefore, Anchor.RegionId) && not GetIsAnyNodeInRegion(LinkedAfter, Anchor.RegionId))
		{
			LostRegions.Add(Anchor.RegionId);
		}
	}
	return LostRegions;
}

void FShieldRailNetwork::Restore(
	TArray<FShieldRailNode> Nodes, TArray<FShieldRailStretch> Stretches, TArray<FShieldRailTrack> Tracks)
{
	const auto SortById = [](auto& Items)
	{
		Items.Sort([](const auto& Left, const auto& Right) { return Left.Id < Right.Id; });
	};
	SortById(Nodes);
	SortById(Stretches);
	SortById(Tracks);
	M_Nodes = MoveTemp(Nodes);
	M_Stretches = MoveTemp(Stretches);
	M_Tracks = MoveTemp(Tracks);
	M_Anchors.Reset();
	M_LoopObstacles.Reset();
}
