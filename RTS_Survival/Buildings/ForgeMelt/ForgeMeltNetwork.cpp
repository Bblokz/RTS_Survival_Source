// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ForgeMeltNetwork.h"

#include "Algo/BinarySearch.h"

namespace ForgeMeltNetworkPrivate
{
	constexpr double DistanceTolerance = 0.01;
	constexpr double ArmDegreesTolerance = 0.5;
	constexpr double TapDegreesTolerance = 1.0;
	// A pool this near the centre of a lid would cut into it.
	constexpr double LidReach = ForgeMeltKit::LidLength * 0.5 + ForgeMeltKit::LidEndLength + ForgeMeltKit::PoolRadius;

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

	double GetDegreesBetween(const double FirstYaw, const double SecondYaw)
	{
		return FMath::Abs(FMath::RadiansToDegrees(ForgeMeltMath::WrapAngle(FirstYaw - SecondYaw)));
	}

	bool GetIsArmFree(const TArray<double>& ArmYaws, const double Yaw)
	{
		return not ArmYaws.ContainsByPredicate([Yaw](const double ArmYaw)
		{
			return GetDegreesBetween(ArmYaw, Yaw) < ForgeMeltRules::SmallestArmDegrees - ArmDegreesTolerance;
		});
	}

	/** @return The knots between two distances, measured from the first. */
	TArray<FForgeMeltKnot> GetKnotsPart(const TArray<FForgeMeltKnot>& Knots, const double From, const double To)
	{
		TArray<FForgeMeltKnot> Part;
		Part.Add({0.0, ForgeMeltRoute::GetBed(Knots, From), ForgeMeltRoute::GetGround(Knots, From)});
		for (const FForgeMeltKnot& Knot : Knots)
		{
			if (Knot.Distance > From + DistanceTolerance && Knot.Distance < To - DistanceTolerance)
			{
				Part.Add({Knot.Distance - From, Knot.Bed, Knot.Ground});
			}
		}
		Part.Add({To - From, ForgeMeltRoute::GetBed(Knots, To), ForgeMeltRoute::GetGround(Knots, To)});
		return Part;
	}

	/** @brief A repairable part of one of the two halves of a split channel, in distances of the whole channel. */
	struct FSplitPart
	{
		bool bIsInSecond = false;
		int32 PartIndex = 0;
		double From = 0.0;
		double To = 0.0;

		double GetOverlap(const FVector2D& Range) const
		{
			return FMath::Max(0.0, FMath::Min(To, Range.Y) - FMath::Max(From, Range.X));
		}
	};

	void AddSplitParts(
		const FForgeMeltChannel& Half, const double Offset, const bool bIsSecond, TArray<FSplitPart>& OutParts)
	{
		for (int32 PartIndex = 0; PartIndex < Half.GetPartCount(); ++PartIndex)
		{
			const FVector2D Range = Half.GetPartRange(PartIndex);
			OutParts.Add({bIsSecond, PartIndex, Range.X + Offset, Range.Y + Offset});
		}
	}

	/**
	 * @brief The halves have sections of another length than the whole, so broken ones are found again by place: every section that
	 * is broken for more than half, and at least one for each that was broken, so that a split repairs nothing.
	 */
	void MoveBrokenParts(const FForgeMeltChannel& Whole, FForgeMeltChannel& InOutFirst, FForgeMeltChannel& InOutSecond)
	{
		InOutFirst.BrokenParts.Reset();
		InOutSecond.BrokenParts.Reset();
		TArray<FSplitPart> Parts;
		AddSplitParts(InOutFirst, 0.0, false, Parts);
		AddSplitParts(InOutSecond, InOutFirst.GetLength(), true, Parts);
		TArray<double> BrokenLengths;
		BrokenLengths.Init(0.0, Parts.Num());
		TSet<int32> BrokenIndices;
		for (const int32 BrokenPart : Whole.BrokenParts)
		{
			const FVector2D Range = Whole.GetPartRange(BrokenPart);
			int32 LargestIndex = 0;
			for (int32 Index = 0; Index < Parts.Num(); ++Index)
			{
				BrokenLengths[Index] += Parts[Index].GetOverlap(Range);
				LargestIndex = Parts[Index].GetOverlap(Range) > Parts[LargestIndex].GetOverlap(Range) ? Index : LargestIndex;
			}
			BrokenIndices.Add(LargestIndex);
		}
		for (int32 Index = 0; Index < Parts.Num(); ++Index)
		{
			const FSplitPart& Part = Parts[Index];
			if (BrokenIndices.Contains(Index) || BrokenLengths[Index] > (Part.To - Part.From) * 0.5)
			{
				(Part.bIsInSecond ? InOutSecond : InOutFirst).BrokenParts.Add(Part.PartIndex);
			}
		}
	}

	void MoveLids(const FForgeMeltChannel& Whole, FForgeMeltChannel& InOutFirst, FForgeMeltChannel& InOutSecond)
	{
		const double SplitDistance = InOutFirst.GetLength();
		InOutFirst.LidCentres.Reset();
		InOutSecond.LidCentres.Reset();
		for (const double Centre : Whole.LidCentres)
		{
			if (Centre < SplitDistance)
			{
				InOutFirst.LidCentres.Add(Centre);
				continue;
			}
			InOutSecond.LidCentres.Add(Centre - SplitDistance);
		}
	}

	bool GetHasRoomForPool(const TArray<FForgeMeltChannel>& Channels, const FForgeMeltChannel& Channel, const double Distance)
	{
		const double Shortest = ForgeMeltRules::ShortestFlowChannel - DistanceTolerance;
		if (Channel.Kind != EForgeMeltChannelKind::Flow || Distance < Shortest || Channel.GetLength() - Distance < Shortest)
		{
			return false;
		}
		const bool bIsUnderLid = Channel.LidCentres.ContainsByPredicate([Distance](const double Centre)
		{
			return FMath::Abs(Centre - Distance) < LidReach - DistanceTolerance;
		});
		if (bIsUnderLid)
		{
			return false;
		}
		const FVector2D Point = Channel.Curve.GetPoint(Distance);
		return not Channels.ContainsByPredicate([&Channel, &Point](const FForgeMeltChannel& Other)
		{
			const double HalfWidth = Other.Kind == EForgeMeltChannelKind::Stair
				                         ? ForgeMeltKit::StairHalfWidth
				                         : ForgeMeltKit::FoundationHalfWidth;
			return Other.Id != Channel.Id && Other.Curve.GetGapTo(Point) < ForgeMeltKit::PoolRadius + HalfWidth;
		});
	}

	/** @return Why a route cannot start at a node; none when it can. */
	EForgeMeltRefusal CheckStart(const FForgeMeltNode& Node, const TArray<double>& ArmYaws, const FForgeMeltRoute& Route)
	{
		if (not Route.Failures.IsEmpty())
		{
			return Route.GetRefusal();
		}
		if (Route.Parts.IsEmpty())
		{
			return EForgeMeltRefusal::TooShort;
		}
		const FForgeMeltRoutePart& First = Route.Parts[0];
		const FVector Start(First.Curve.GetPoint(0.0), ForgeMeltRoute::GetBed(First.Knots, 0.0));
		if (FVector::Distance(Start, Node.Location) > ForgeMeltRules::SamePointTolerance)
		{
			return EForgeMeltRefusal::NotConnected;
		}
		const double Yaw = First.Curve.GetYawAt(0.0);
		if (Node.Kind == EForgeMeltNodeKind::Mould || not GetIsArmFree(ArmYaws, Yaw))
		{
			return EForgeMeltRefusal::NoRoomForPool;
		}
		if (Node.Kind != EForgeMeltNodeKind::Tap)
		{
			return EForgeMeltRefusal::None;
		}
		// A stair needs a pool at its foot, and the tap is none.
		const bool bFitsTap = ArmYaws.IsEmpty() && First.Kind == EForgeMeltChannelKind::Flow &&
			GetDegreesBetween(Yaw, Node.Yaw) <= TapDegreesTolerance;
		return bFitsTap ? EForgeMeltRefusal::None : EForgeMeltRefusal::NoRoomForPool;
	}

	/** @return Why the pools inside and at the end of a route do not work out. */
	EForgeMeltRefusal CheckPools(const FForgeMeltRoute& Route, const EForgeMeltNodeKind EndKind)
	{
		for (int32 PartIndex = 1; PartIndex < Route.Parts.Num(); ++PartIndex)
		{
			const FForgeMeltCurve& Before = Route.Parts[PartIndex - 1].Curve;
			const double BackYaw = Before.GetYawAt(Before.GetLength()) + UE_DOUBLE_PI;
			if (not GetIsArmFree({BackYaw}, Route.Parts[PartIndex].Curve.GetYawAt(0.0)))
			{
				return EForgeMeltRefusal::NoRoomForPool;
			}
		}
		// A stair ends in a pool, so the line has to go on after it to reach a mould.
		const bool bStairIntoMould =
			EndKind == EForgeMeltNodeKind::Mould && Route.Parts.Last().Kind == EForgeMeltChannelKind::Stair;
		return bStairIntoMould ? EForgeMeltRefusal::TooShort : EForgeMeltRefusal::None;
	}

	/** @return A planned node without an id at a distance along a channel. */
	FForgeMeltNode MakeNode(
		const EForgeMeltNodeKind Kind, const FForgeMeltCurve& Curve, const TArray<FForgeMeltKnot>& Knots, const double Distance)
	{
		FForgeMeltNode Node;
		Node.Kind = Kind;
		Node.Location = FVector(Curve.GetPoint(Distance), ForgeMeltRoute::GetBed(Knots, Distance));
		Node.Ground = ForgeMeltRoute::GetGround(Knots, Distance);
		return Node;
	}
}

int32 FForgeMeltChannel::GetPartCount() const
{
	if (Kind == EForgeMeltChannelKind::Stair)
	{
		return StepCount;
	}
	return FMath::Max(1, FMath::RoundToInt32(GetLength() / ForgeMeltKit::SectionLength));
}

FVector2D FForgeMeltChannel::GetPartRange(const int32 PartIndex) const
{
	if (Kind == EForgeMeltChannelKind::Stair)
	{
		const double Start = ForgeMeltKit::PoolRadius + ForgeMeltKit::StairFootLength + PartIndex * ForgeMeltKit::StepSpacing;
		return FVector2D(Start, Start + ForgeMeltKit::StepSpacing);
	}
	const double PartLength = GetLength() / GetPartCount();
	return FVector2D(PartIndex * PartLength, (PartIndex + 1) * PartLength);
}

int32 FForgeMeltChannel::GetPartAt(const double Distance) const
{
	const FVector2D FirstRange = GetPartRange(0);
	const double PartLength = FMath::Max(FirstRange.Y - FirstRange.X, 1.0);
	return FMath::Clamp(FMath::FloorToInt32((Distance - FirstRange.X) / PartLength), 0, FMath::Max(0, GetPartCount() - 1));
}

FVector FForgeMeltChannel::GetLocation(const double Distance) const
{
	return FVector(Curve.GetPoint(Distance), ForgeMeltRoute::GetBed(Knots, Distance));
}

double FForgeMeltChannel::GetOpenLength() const
{
	if (not bIsGateOpen || bIsPumpBroken)
	{
		return 0.0;
	}
	return BrokenParts.IsEmpty() ? GetLength() : GetPartRange(BrokenParts[0]).X;
}

int32 FForgeMeltNetwork::SetTap(const FVector& BedLocation, const double Yaw, const double Ground)
{
	M_Nodes.Reset();
	M_Channels.Reset();
	FForgeMeltNode Tap;
	Tap.Id = M_NextId++;
	Tap.Kind = EForgeMeltNodeKind::Tap;
	Tap.Location = BedLocation;
	Tap.Ground = Ground;
	Tap.Yaw = Yaw;
	Tap.bIsBuilt = true;
	M_Nodes.Add(Tap);
	return Tap.Id;
}

const FForgeMeltNode* FForgeMeltNetwork::FindNode(const int32 NodeId) const
{
	return ForgeMeltNetworkPrivate::FindById(M_Nodes, NodeId);
}

const FForgeMeltChannel* FForgeMeltNetwork::FindChannel(const int32 ChannelId) const
{
	return ForgeMeltNetworkPrivate::FindById(M_Channels, ChannelId);
}

FForgeMeltNode* FForgeMeltNetwork::FindNodeMutable(const int32 NodeId)
{
	const int32 Index = ForgeMeltNetworkPrivate::FindIndexById(M_Nodes, NodeId);
	return M_Nodes.IsValidIndex(Index) ? &M_Nodes[Index] : nullptr;
}

FForgeMeltChannel* FForgeMeltNetwork::FindChannelMutable(const int32 ChannelId)
{
	const int32 Index = ForgeMeltNetworkPrivate::FindIndexById(M_Channels, ChannelId);
	return M_Channels.IsValidIndex(Index) ? &M_Channels[Index] : nullptr;
}

const FForgeMeltChannel* FForgeMeltNetwork::FindChannelInto(const int32 NodeId) const
{
	return M_Channels.FindByPredicate([NodeId](const FForgeMeltChannel& Channel)
	{
		return Channel.EndNodeId == NodeId;
	});
}

TArray<int32> FForgeMeltNetwork::GetChannelsFrom(const int32 NodeId) const
{
	TArray<int32> ChannelIds;
	for (const FForgeMeltChannel& Channel : M_Channels)
	{
		if (Channel.StartNodeId == NodeId)
		{
			ChannelIds.Add(Channel.Id);
		}
	}
	return ChannelIds;
}

TArray<double> FForgeMeltNetwork::GetArmYaws(const int32 NodeId) const
{
	TArray<double> Yaws;
	for (const FForgeMeltChannel& Channel : M_Channels)
	{
		if (Channel.StartNodeId == NodeId)
		{
			Yaws.Add(ForgeMeltMath::WrapAngle(Channel.Curve.GetYawAt(0.0)));
		}
		if (Channel.EndNodeId == NodeId)
		{
			Yaws.Add(ForgeMeltMath::WrapAngle(Channel.Curve.GetYawAt(Channel.GetLength()) + UE_DOUBLE_PI));
		}
	}
	return Yaws;
}

int32 FForgeMeltNetwork::InsertPool(const int32 ChannelId, const double Distance)
{
	using namespace ForgeMeltNetworkPrivate;
	const int32 ChannelIndex = FindIndexById(M_Channels, ChannelId);
	if (not M_Channels.IsValidIndex(ChannelIndex) ||
		not GetHasRoomForPool(M_Channels, M_Channels[ChannelIndex], Distance))
	{
		return INDEX_NONE;
	}
	const FForgeMeltChannel Whole = M_Channels[ChannelIndex];
	// It stays planned until a channel at it is built, so that a preview shows it as new.
	FForgeMeltNode Pool = MakeNode(EForgeMeltNodeKind::Pool, Whole.Curve, Whole.Knots, Distance);
	Pool.Id = M_NextId++;
	M_Nodes.Add(Pool);

	FForgeMeltChannel First = Whole;
	First.EndNodeId = Pool.Id;
	First.Curve = Whole.Curve.GetPart(0.0, Distance);
	First.Knots = GetKnotsPart(Whole.Knots, 0.0, Distance);
	FForgeMeltChannel Second = Whole;
	Second.Id = M_NextId++;
	Second.StartNodeId = Pool.Id;
	Second.bIsGateOpen = true;
	Second.Curve = Whole.Curve.GetPart(Distance, Whole.GetLength());
	Second.Knots = GetKnotsPart(Whole.Knots, Distance, Whole.GetLength());
	MoveLids(Whole, First, Second);
	MoveBrokenParts(Whole, First, Second);
	M_Channels[ChannelIndex] = MoveTemp(First);
	M_Channels.Add(MoveTemp(Second));
	return Pool.Id;
}

EForgeMeltRefusal FForgeMeltNetwork::AddRoute(
	const int32 StartNodeId, const FForgeMeltRoute& Route, const EForgeMeltNodeKind EndKind, TArray<int32>& OutChannelIds)
{
	using namespace ForgeMeltNetworkPrivate;
	OutChannelIds.Reset();
	FForgeMeltNode* StartNode = FindNodeMutable(StartNodeId);
	if (StartNode == nullptr)
	{
		return EForgeMeltRefusal::NotConnected;
	}
	EForgeMeltRefusal Refusal = CheckStart(*StartNode, GetArmYaws(StartNodeId), Route);
	if (Refusal == EForgeMeltRefusal::None)
	{
		Refusal = CheckPools(Route, EndKind);
	}
	if (Refusal != EForgeMeltRefusal::None)
	{
		return Refusal;
	}
	if (StartNode->Kind == EForgeMeltNodeKind::OpenEnd)
	{
		StartNode->Kind = EForgeMeltNodeKind::Pool;
		StartNode->bIsBuilt = false;
	}
	int32 PreviousNodeId = StartNodeId;
	for (int32 PartIndex = 0; PartIndex < Route.Parts.Num(); ++PartIndex)
	{
		const FForgeMeltRoutePart& Part = Route.Parts[PartIndex];
		const bool bIsLast = PartIndex == Route.Parts.Num() - 1;
		// The head of a stair is always a pool.
		const bool bIsEnd = bIsLast && Part.Kind == EForgeMeltChannelKind::Flow;
		FForgeMeltNode EndNode = MakeNode(
			bIsEnd ? EndKind : EForgeMeltNodeKind::Pool, Part.Curve, Part.Knots, Part.Curve.GetLength());
		EndNode.Id = M_NextId++;
		M_Nodes.Add(EndNode);

		FForgeMeltChannel Channel;
		Channel.Id = M_NextId++;
		Channel.Kind = Part.Kind;
		Channel.StartNodeId = PreviousNodeId;
		Channel.EndNodeId = EndNode.Id;
		Channel.Curve = Part.Curve;
		Channel.Knots = Part.Knots;
		Channel.StepCount = Part.StepCount;
		OutChannelIds.Add(Channel.Id);
		M_Channels.Add(MoveTemp(Channel));
		PreviousNodeId = EndNode.Id;
	}
	return EForgeMeltRefusal::None;
}

void FForgeMeltNetwork::RemoveChannel(const int32 ChannelId)
{
	const FForgeMeltChannel* Channel = FindChannel(ChannelId);
	if (Channel == nullptr)
	{
		return;
	}
	const int32 StartNodeId = Channel->StartNodeId;
	TArray<int32> RemovedChannelIds = {ChannelId};
	TArray<int32> RemovedNodeIds;
	for (int32 RemovedIndex = 0; RemovedIndex < RemovedChannelIds.Num(); ++RemovedIndex)
	{
		const int32 EndNodeId = FindChannel(RemovedChannelIds[RemovedIndex])->EndNodeId;
		RemovedNodeIds.Add(EndNodeId);
		RemovedChannelIds.Append(GetChannelsFrom(EndNodeId));
	}
	M_Channels.RemoveAll([&RemovedChannelIds](const FForgeMeltChannel& Candidate)
	{
		return RemovedChannelIds.Contains(Candidate.Id);
	});
	M_Nodes.RemoveAll([&RemovedNodeIds](const FForgeMeltNode& Candidate)
	{
		return RemovedNodeIds.Contains(Candidate.Id);
	});

	// A pool that nothing leaves any more is an open end again, except at the head of a stair.
	FForgeMeltNode* StartNode = FindNodeMutable(StartNodeId);
	const FForgeMeltChannel* ChannelInto = FindChannelInto(StartNodeId);
	if (StartNode == nullptr || StartNode->Kind != EForgeMeltNodeKind::Pool || ChannelInto == nullptr ||
		ChannelInto->Kind != EForgeMeltChannelKind::Flow || not GetChannelsFrom(StartNodeId).IsEmpty())
	{
		return;
	}
	StartNode->Kind = EForgeMeltNodeKind::OpenEnd;
	StartNode->bIsBuilt = ChannelInto->bIsBuilt;
}

void FForgeMeltNetwork::SetAllBuilt()
{
	for (FForgeMeltNode& Node : M_Nodes)
	{
		Node.bIsBuilt = true;
	}
	for (FForgeMeltChannel& Channel : M_Channels)
	{
		Channel.bIsBuilt = true;
	}
}

void FForgeMeltNetwork::SetChannelBuilt(const int32 ChannelId, const bool bIsBuilt)
{
	FForgeMeltChannel* Channel = FindChannelMutable(ChannelId);
	if (Channel == nullptr)
	{
		return;
	}
	Channel->bIsBuilt = bIsBuilt;
	for (const int32 NodeId : {Channel->StartNodeId, Channel->EndNodeId})
	{
		FForgeMeltNode* Node = FindNodeMutable(NodeId);
		if (Node == nullptr || Node->Kind == EForgeMeltNodeKind::Tap)
		{
			continue;
		}
		Node->bIsBuilt = bIsBuilt || M_Channels.ContainsByPredicate([NodeId](const FForgeMeltChannel& Other)
		{
			return Other.bIsBuilt && (Other.StartNodeId == NodeId || Other.EndNodeId == NodeId);
		});
	}
}

void FForgeMeltNetwork::SetGateOpen(const int32 ChannelId, const bool bIsOpen)
{
	if (FForgeMeltChannel* Channel = FindChannelMutable(ChannelId))
	{
		Channel->bIsGateOpen = bIsOpen;
	}
}

void FForgeMeltNetwork::SetLids(const int32 ChannelId, const TArray<double>& Centres)
{
	FForgeMeltChannel* Channel = FindChannelMutable(ChannelId);
	if (Channel == nullptr || Channel->Kind != EForgeMeltChannelKind::Flow)
	{
		return;
	}
	Channel->LidCentres = Centres;
	Channel->LidCentres.Sort();
}

void FForgeMeltNetwork::SetPartBroken(const int32 ChannelId, const int32 PartIndex, const bool bIsBroken)
{
	FForgeMeltChannel* Channel = FindChannelMutable(ChannelId);
	if (Channel == nullptr || PartIndex < 0 || PartIndex >= Channel->GetPartCount())
	{
		return;
	}
	if (not bIsBroken)
	{
		Channel->BrokenParts.Remove(PartIndex);
		return;
	}
	Channel->BrokenParts.AddUnique(PartIndex);
	Channel->BrokenParts.Sort();
}

void FForgeMeltNetwork::SetPumpBroken(const int32 ChannelId, const bool bIsBroken)
{
	FForgeMeltChannel* Channel = FindChannelMutable(ChannelId);
	if (Channel != nullptr && Channel->Kind == EForgeMeltChannelKind::Stair)
	{
		Channel->bIsPumpBroken = bIsBroken;
	}
}

TArray<int32> FForgeMeltNetwork::GetFedNodes() const
{
	TArray<int32> Reached;
	for (const FForgeMeltNode& Node : M_Nodes)
	{
		if (Node.Kind == EForgeMeltNodeKind::Tap)
		{
			Reached.Add(Node.Id);
		}
	}
	for (int32 ReachedIndex = 0; ReachedIndex < Reached.Num(); ++ReachedIndex)
	{
		// By value: the array grows below.
		const int32 NodeId = Reached[ReachedIndex];
		for (const FForgeMeltChannel& Channel : M_Channels)
		{
			const bool bRunsThrough = Channel.StartNodeId == NodeId && Channel.bIsBuilt &&
				Channel.GetOpenLength() >= Channel.GetLength() - ForgeMeltNetworkPrivate::DistanceTolerance;
			if (bRunsThrough)
			{
				Reached.AddUnique(Channel.EndNodeId);
			}
		}
	}
	Reached.Sort();
	return Reached;
}

int32 FForgeMeltNetwork::FindNearestChannel(const FVector2D& Point, double& OutDistance, double& OutGap) const
{
	OutDistance = 0.0;
	OutGap = TNumericLimits<double>::Max();
	int32 NearestId = INDEX_NONE;
	for (const FForgeMeltChannel& Channel : M_Channels)
	{
		if (not Channel.bIsBuilt)
		{
			continue;
		}
		double Gap = 0.0;
		const double Distance = Channel.Curve.GetNearestDistance(Point, Gap);
		if (Gap < OutGap)
		{
			OutGap = Gap;
			OutDistance = Distance;
			NearestId = Channel.Id;
		}
	}
	return NearestId;
}
