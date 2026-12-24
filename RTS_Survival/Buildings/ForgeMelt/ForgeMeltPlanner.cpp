// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ForgeMeltCrossings.h"
#include "ForgeMeltNetwork.h"

namespace ForgeMeltPlannerPrivate
{
	constexpr double SampleStep = 100.0;
	// A line drawn this nearly straight on from an open end goes on without a kink.
	constexpr double StraightOnDegrees = 20.0;
	// A line may leave a pool this far beside where it was drawn, to keep clear of the other arms.
	constexpr double LargestArmShiftDegrees = 50.0;
	constexpr double ArmDegreesTolerance = 0.5;
	// Two arms at the smallest angle that bend towards each other have the needed gap at this many times that gap.
	constexpr double SharedPoolReach = 1.4;
	// Two spots of one line further apart than this along it have to keep clear of each other.
	constexpr double SmallestLoopLength = 1500.0;

	/** @brief The node a line starts from, or why there is none. */
	struct FLineStart
	{
		int32 NodeId = INDEX_NONE;
		EForgeMeltRefusal Refusal = EForgeMeltRefusal::None;
	};

	/** @brief A spot of the drawn line with the room that has to be free around it. */
	struct FLineSample
	{
		double Distance = 0.0;
		FVector2D Point = FVector2D::ZeroVector;
		double HalfWidth = 0.0;
	};

	double GetDegreesBetween(const double FirstYaw, const double SecondYaw)
	{
		return FMath::Abs(FMath::RadiansToDegrees(ForgeMeltMath::WrapAngle(FirstYaw - SecondYaw)));
	}

	double GetHalfWidth(const EForgeMeltChannelKind Kind)
	{
		return Kind == EForgeMeltChannelKind::Stair ? ForgeMeltKit::StairHalfWidth : ForgeMeltKit::FoundationHalfWidth;
	}

	bool GetCanStartAt(const FForgeMeltNetwork& Network, const int32 NodeId)
	{
		const FForgeMeltNode* Node = Network.FindNode(NodeId);
		if (Node == nullptr || Node->Kind == EForgeMeltNodeKind::Mould)
		{
			return false;
		}
		return Node->Kind != EForgeMeltNodeKind::Tap || Network.GetChannelsFrom(NodeId).IsEmpty();
	}

	/** Puts a pool in a flow channel as near to a distance as it can: beside a lid when one lies there. */
	int32 InsertPoolNear(FForgeMeltNetwork& InOutNetwork, const FForgeMeltChannel& Channel, const double Distance)
	{
		constexpr double Shortest = ForgeMeltRules::ShortestFlowChannel;
		constexpr double LidReach =
			ForgeMeltKit::LidLength * 0.5 + ForgeMeltKit::LidEndLength + ForgeMeltKit::PoolRadius;
		if (Channel.Kind != EForgeMeltChannelKind::Flow || Channel.GetLength() < 2.0 * Shortest)
		{
			return INDEX_NONE;
		}
		const double Wanted = FMath::Clamp(Distance, Shortest, Channel.GetLength() - Shortest);
		TArray<double> Candidates = {Wanted};
		for (const double LidCentre : Channel.LidCentres)
		{
			if (FMath::Abs(LidCentre - Wanted) < LidReach)
			{
				Candidates.Add(LidCentre - LidReach);
				Candidates.Add(LidCentre + LidReach);
			}
		}
		Candidates.StableSort([Wanted](const double Left, const double Right)
		{
			return FMath::Abs(Left - Wanted) < FMath::Abs(Right - Wanted);
		});
		for (const double Candidate : Candidates)
		{
			const int32 PoolId = InOutNetwork.InsertPool(Channel.Id, Candidate);
			if (PoolId != INDEX_NONE)
			{
				return PoolId;
			}
		}
		return INDEX_NONE;
	}

	/**
	 * @brief Finds where on a channel a line can start: a pool near the spot, or else a new one. By value, as the network that
	 * holds the channel changes.
	 */
	FLineStart StartOnChannel(FForgeMeltNetwork& InOutNetwork, const FForgeMeltChannel Channel, const double Distance)
	{
		const double Length = Channel.GetLength();
		const bool bIsNearerStart = Distance * 2.0 <= Length;
		const int32 NearNodeId = bIsNearerStart ? Channel.StartNodeId : Channel.EndNodeId;
		const int32 FarNodeId = bIsNearerStart ? Channel.EndNodeId : Channel.StartNodeId;
		const bool bUsesNearNode = Channel.Kind == EForgeMeltChannelKind::Stair ||
			FMath::Min(Distance, Length - Distance) < ForgeMeltRules::ShortestFlowChannel;
		if (bUsesNearNode && GetCanStartAt(InOutNetwork, NearNodeId))
		{
			return {NearNodeId, EForgeMeltRefusal::None};
		}
		// Also from the tap, which has one arm, and from a mould: then the pool is as near to it as it can be.
		const int32 PoolId = InsertPoolNear(InOutNetwork, Channel, Distance);
		if (PoolId != INDEX_NONE)
		{
			return {PoolId, EForgeMeltRefusal::None};
		}
		if (bUsesNearNode && GetCanStartAt(InOutNetwork, FarNodeId))
		{
			return {FarNodeId, EForgeMeltRefusal::None};
		}
		return {INDEX_NONE, EForgeMeltRefusal::NoRoomForPool};
	}

	FLineStart FindStart(FForgeMeltNetwork& InOutNetwork, const FVector2D& Point, const double SnapDistance)
	{
		const FForgeMeltChannel* NearestChannel = nullptr;
		double NearestDistance = 0.0;
		double NearestGap = SnapDistance;
		// Planned channels count too, so that a line can go on from one that is still being built.
		for (const FForgeMeltChannel& Channel : InOutNetwork.GetChannels())
		{
			double Gap = 0.0;
			const double Distance = Channel.Curve.GetNearestDistance(Point, Gap);
			if (Gap < NearestGap || (NearestChannel == nullptr && Gap <= SnapDistance))
			{
				NearestChannel = &Channel;
				NearestDistance = Distance;
				NearestGap = Gap;
			}
		}
		if (NearestChannel != nullptr)
		{
			return StartOnChannel(InOutNetwork, *NearestChannel, NearestDistance);
		}
		for (const FForgeMeltNode& Node : InOutNetwork.GetNodes())
		{
			const bool bIsNear = FVector2D::Distance(FVector2D(Node.Location), Point) <= SnapDistance;
			if (bIsNear && GetCanStartAt(InOutNetwork, Node.Id))
			{
				return {Node.Id, EForgeMeltRefusal::None};
			}
		}
		return {INDEX_NONE, EForgeMeltRefusal::NotConnected};
	}

	/**
	 * @brief Lets a drawn line begin at a node: leaves out what was drawn before it passes the node, and what lies within the
	 * pool, because a few centimetres there would decide the direction.
	 */
	TArray<FVector2D> GetLineFrom(const FVector2D& Start, const TArray<FVector2D>& Points)
	{
		const double Reach = FVector2D::Distance(Points[0], Start) * 2.0;
		double NearestGap = TNumericLimits<double>::Max();
		double Along = 0.0;
		int32 FirstKept = 1;
		for (int32 PointIndex = 1; PointIndex < Points.Num() && Along <= Reach; ++PointIndex)
		{
			const double Gap = ForgeMeltMath::GetDistanceToStretch(Start, Points[PointIndex - 1], Points[PointIndex]);
			if (Gap < NearestGap - UE_DOUBLE_KINDA_SMALL_NUMBER)
			{
				NearestGap = Gap;
				FirstKept = PointIndex;
			}
			Along += FVector2D::Distance(Points[PointIndex - 1], Points[PointIndex]);
		}
		TArray<FVector2D> Line = {Start};
		for (int32 PointIndex = FirstKept; PointIndex < Points.Num(); ++PointIndex)
		{
			const bool bHasLeftPool = Line.Num() > 1 ||
				FVector2D::Distance(Points[PointIndex], Start) > ForgeMeltKit::PoolRadius;
			if (bHasLeftPool || PointIndex == Points.Num() - 1)
			{
				Line.Add(Points[PointIndex]);
			}
		}
		return Line;
	}

	/**
	 * @brief The direction in which a line has to leave a node.
	 * @param DrawnYaw The direction in which it was drawn.
	 * @param OutStartYaw Unset when the line can leave as it was drawn.
	 * @return Whether there is room for it at all.
	 */
	bool FindStartYaw(
		const FForgeMeltNetwork& Network, const FForgeMeltNode& Node, const double DrawnYaw, TOptional<double>& OutStartYaw)
	{
		OutStartYaw.Reset();
		if (Node.Kind == EForgeMeltNodeKind::Tap)
		{
			OutStartYaw = Node.Yaw;
			return true;
		}
		const TArray<double> ArmYaws = Network.GetArmYaws(Node.Id);
		if (Node.Kind == EForgeMeltNodeKind::OpenEnd && ArmYaws.Num() == 1 &&
			GetDegreesBetween(ArmYaws[0] + UE_DOUBLE_PI, DrawnYaw) <= StraightOnDegrees)
		{
			OutStartYaw = ForgeMeltMath::WrapAngle(ArmYaws[0] + UE_DOUBLE_PI);
			return true;
		}
		const auto GetIsFree = [&ArmYaws](const double Yaw)
		{
			return not ArmYaws.ContainsByPredicate([Yaw](const double ArmYaw)
			{
				return GetDegreesBetween(Yaw, ArmYaw) < ForgeMeltRules::SmallestArmDegrees - ArmDegreesTolerance;
			});
		};
		if (GetIsFree(DrawnYaw))
		{
			return true;
		}
		double SmallestShift = LargestArmShiftDegrees;
		for (const double ArmYaw : ArmYaws)
		{
			for (const double Side : {-1.0, 1.0})
			{
				const double Yaw = ForgeMeltMath::WrapAngle(
					ArmYaw + Side * FMath::DegreesToRadians(ForgeMeltRules::SmallestArmDegrees));
				const double Shift = GetDegreesBetween(Yaw, DrawnYaw);
				if (Shift < SmallestShift && GetIsFree(Yaw))
				{
					SmallestShift = Shift;
					OutStartYaw = Yaw;
				}
			}
		}
		return OutStartYaw.IsSet();
	}

	/** Makes the curve of the plan, from a node when there is one. @return Whether there is a curve. */
	bool MakePlanCurve(
		const FForgeMeltNetwork& Network, const FForgeMeltNode* StartNode, const TArray<FVector2D>& Points,
		FForgeMeltCurve& OutCurve, TArray<FForgeMeltFailure>& OutFailures)
	{
		if (Points.Num() < 2)
		{
			return false;
		}
		const TArray<FVector2D> Line =
			StartNode == nullptr ? Points : GetLineFrom(FVector2D(StartNode->Location), Points);
		TArray<FVector2D> TightParts;
		if (not ForgeMeltCurve::MakeSmooth(Line, TOptional<double>(), OutCurve, TightParts))
		{
			return false;
		}
		TOptional<double> StartYaw;
		if (StartNode != nullptr && not FindStartYaw(Network, *StartNode, OutCurve.GetYawAt(0.0), StartYaw))
		{
			OutFailures.Add({EForgeMeltRefusal::NoRoomForPool, 0.0, ForgeMeltKit::PoolRadius});
		}
		if (StartYaw.IsSet())
		{
			OutCurve = FForgeMeltCurve();
			if (not ForgeMeltCurve::MakeSmooth(Line, StartYaw, OutCurve, TightParts))
			{
				return false;
			}
		}
		for (const FVector2D& TightPart : TightParts)
		{
			OutFailures.Add({EForgeMeltRefusal::TooTight, TightPart.X, TightPart.Y});
		}
		return true;
	}

	/** @return Room needed on each side; the pools between the parts and at the end are wider than the channel. */
	double GetHalfWidthAt(const FForgeMeltRoute& Route, const double LineLength, const double Distance)
	{
		double HalfWidth = ForgeMeltKit::FoundationHalfWidth;
		// An open end can become a pool later.
		bool bIsAtPool = LineLength - Distance <= ForgeMeltKit::PoolRadius;
		for (const FForgeMeltRoutePart& Part : Route.Parts)
		{
			bIsAtPool |= FMath::Abs(Part.LineEnd - Distance) <= ForgeMeltKit::PoolRadius;
			if (Distance >= Part.LineStart && Distance <= Part.LineEnd)
			{
				HalfWidth = FMath::Max(HalfWidth, GetHalfWidth(Part.Kind));
			}
		}
		return bIsAtPool ? ForgeMeltKit::PoolRadius : HalfWidth;
	}

	TArray<FLineSample> MakeSamples(const FForgeMeltCurve& Curve, const FForgeMeltRoute& Route)
	{
		const double Length = Curve.GetLength();
		const int32 StepCount = FMath::Max(1, FMath::CeilToInt32(Length / SampleStep));
		TArray<FLineSample> Samples;
		Samples.Reserve(StepCount + 1);
		for (int32 StepIndex = 0; StepIndex <= StepCount; ++StepIndex)
		{
			const double Distance = Length * StepIndex / StepCount;
			Samples.Add({Distance, Curve.GetPoint(Distance), GetHalfWidthAt(Route, Length, Distance)});
		}
		Samples[0].HalfWidth = ForgeMeltKit::PoolRadius;
		return Samples;
	}

	/** Adds one failure for each row of samples that are bad. */
	void AddBadRanges(
		const TArray<FLineSample>& Samples, const EForgeMeltRefusal Reason,
		TFunctionRef<bool(const FLineSample&)> GetIsBad, TArray<FForgeMeltFailure>& OutFailures)
	{
		bool bWasBad = false;
		for (const FLineSample& Sample : Samples)
		{
			const bool bIsBad = GetIsBad(Sample);
			if (bIsBad && not bWasBad)
			{
				OutFailures.Add({Reason, FMath::Max(0.0, Sample.Distance - SampleStep), Sample.Distance});
			}
			if (bIsBad)
			{
				OutFailures.Last().EndDistance = Sample.Distance;
			}
			bWasBad = bIsBad;
		}
	}

	bool GetIsNearChannel(const FForgeMeltNetwork& Network, const int32 StartNodeId, const FLineSample& Sample)
	{
		return Network.GetChannels().ContainsByPredicate([StartNodeId, &Sample](const FForgeMeltChannel& Channel)
		{
			const double SmallestGap = Sample.HalfWidth + GetHalfWidth(Channel.Kind);
			const bool bSharesPool = StartNodeId != INDEX_NONE &&
				(Channel.StartNodeId == StartNodeId || Channel.EndNodeId == StartNodeId);
			if (bSharesPool && Sample.Distance < SmallestGap * SharedPoolReach)
			{
				return false;
			}
			return Channel.Curve.GetGapTo(Sample.Point) < SmallestGap;
		});
	}

	bool GetIsNearPool(const FForgeMeltNetwork& Network, const int32 StartNodeId, const FLineSample& Sample)
	{
		return Network.GetNodes().ContainsByPredicate([StartNodeId, &Sample](const FForgeMeltNode& Node)
		{
			return Node.Id != StartNodeId &&
				FVector2D::Distance(FVector2D(Node.Location), Sample.Point) < ForgeMeltKit::PoolRadius + Sample.HalfWidth;
		});
	}

	bool GetIsNearItself(const TArray<FLineSample>& Samples, const FLineSample& Sample)
	{
		for (const FLineSample& Earlier : Samples)
		{
			if (Sample.Distance - Earlier.Distance <= SmallestLoopLength)
			{
				return false;
			}
			if (FVector2D::Distance(Earlier.Point, Sample.Point) < Earlier.HalfWidth + Sample.HalfWidth)
			{
				return true;
			}
		}
		return false;
	}

	/** Adds the parts of a line that come too near to other channels or to itself. Blocked ground is found by the route. */
	void FindCollisions(
		const FForgeMeltNetwork& Network, const int32 StartNodeId, const FForgeMeltCurve& Curve, FForgeMeltRoute& InOutRoute)
	{
		const TArray<FLineSample> Samples = MakeSamples(Curve, InOutRoute);
		AddBadRanges(Samples, EForgeMeltRefusal::CrossesChannel, [&](const FLineSample& Sample)
		{
			return GetIsNearChannel(Network, StartNodeId, Sample) || GetIsNearPool(Network, StartNodeId, Sample) ||
				GetIsNearItself(Samples, Sample);
		}, InOutRoute.Failures);
	}

	/** The tap sits against the foundry and a pool already has its place, so nothing is blocked within the start's own radius. */
	void ForgiveBlockedStart(FForgeMeltRoute& InOutRoute)
	{
		constexpr double FreeLength = ForgeMeltKit::PoolRadius;
		InOutRoute.Failures.RemoveAll([](const FForgeMeltFailure& Failure)
		{
			return Failure.Reason == EForgeMeltRefusal::Blocked && Failure.EndDistance <= FreeLength;
		});
		for (FForgeMeltFailure& Failure : InOutRoute.Failures)
		{
			if (Failure.Reason == EForgeMeltRefusal::Blocked)
			{
				Failure.StartDistance = FMath::Max(Failure.StartDistance, FreeLength);
			}
		}
	}

	/**
	 * @brief Lays the shortest flow channel first and plans the rest from its end, for a tap: a stair needs a pool at its foot.
	 * @return The whole route; with failures, or empty, when that does not work either.
	 */
	FForgeMeltRoute PlanWithFlowFirst(const FForgeMeltCurve& Curve, const FForgeMeltTerrain& Terrain, const double StartBed)
	{
		constexpr double FirstLength = ForgeMeltRules::ShortestFlowChannel;
		FForgeMeltRoute Route = ForgeMeltRoute::PlanRoute(Curve.GetPart(0.0, FirstLength), Terrain, StartBed);
		ForgiveBlockedStart(Route);
		if (not Route.Failures.IsEmpty() || Route.Parts.Num() != 1 || Route.Parts[0].Kind != EForgeMeltChannelKind::Flow)
		{
			return FForgeMeltRoute();
		}
		const double PoolBed = Route.Parts[0].Knots.Last().Bed;
		FForgeMeltRoute Rest = ForgeMeltRoute::PlanRoute(
			Curve.GetPart(FirstLength, Curve.GetLength()), Terrain, PoolBed);
		for (FForgeMeltRoutePart& Part : Rest.Parts)
		{
			Part.LineStart += FirstLength;
			Part.LineEnd += FirstLength;
		}
		Route.Parts.Append(MoveTemp(Rest.Parts));
		Route.Failures = MoveTemp(Rest.Failures);
		return Route;
	}

	FForgeMeltRoute PlanRouteFrom(
		const FForgeMeltNode* StartNode, const FForgeMeltCurve& Curve, const FForgeMeltTerrain& Terrain)
	{
		if (StartNode == nullptr)
		{
			return ForgeMeltRoute::PlanRoute(Curve, Terrain, TOptional<double>());
		}
		const double StartBed = StartNode->Location.Z;
		FForgeMeltRoute Route = ForgeMeltRoute::PlanRoute(Curve, Terrain, StartBed);
		ForgiveBlockedStart(Route);
		const bool bHasStairAtTap = StartNode->Kind == EForgeMeltNodeKind::Tap && not Route.Parts.IsEmpty() &&
			Route.Parts[0].Kind == EForgeMeltChannelKind::Stair;
		if (not bHasStairAtTap || Curve.GetLength() < 2.0 * ForgeMeltRules::ShortestFlowChannel)
		{
			return Route;
		}
		const FForgeMeltRoute OtherRoute = PlanWithFlowFirst(Curve, Terrain, StartBed);
		const bool bIsOtherFine = OtherRoute.Failures.IsEmpty() && not OtherRoute.Parts.IsEmpty();
		return bIsOtherFine ? OtherRoute : Route;
	}

	void AddFlowLengths(const TArray<FForgeMeltKnot>& Knots, FForgeMeltAmounts& InOutAmounts)
	{
		for (int32 KnotIndex = 1; KnotIndex < Knots.Num(); ++KnotIndex)
		{
			const FForgeMeltKnot& From = Knots[KnotIndex - 1];
			const FForgeMeltKnot& To = Knots[KnotIndex];
			const double FromGap = From.Bed - From.Ground - ForgeMeltRules::LargestGroundGap;
			const double ToGap = To.Bed - To.Ground - ForgeMeltRules::LargestGroundGap;
			const double Above = FMath::Max(0.0, FromGap) + FMath::Max(0.0, ToGap);
			const double Below = FMath::Max(0.0, -FromGap) + FMath::Max(0.0, -ToGap);
			const double RaisedShare = Above > 0.0 ? Above / (Above + Below) : 0.0;
			const double Length = To.Distance - From.Distance;
			InOutAmounts.RaisedLength += Length * RaisedShare;
			InOutAmounts.GroundLength += Length * (1.0 - RaisedShare);
		}
	}

	FForgeMeltAmounts CountAmounts(const FForgeMeltNetwork& Before, const FForgeMeltPlan& Plan, const int32 LidCount)
	{
		FForgeMeltAmounts Amounts;
		Amounts.LidCount = LidCount;
		for (const int32 ChannelId : Plan.NewChannelIds)
		{
			const FForgeMeltChannel* Channel = Plan.Network.FindChannel(ChannelId);
			if (Channel == nullptr)
			{
				continue;
			}
			if (Channel->Kind == EForgeMeltChannelKind::Stair)
			{
				++Amounts.StairCount;
				Amounts.StepCount += Channel->StepCount;
				continue;
			}
			AddFlowLengths(Channel->Knots, Amounts);
		}
		for (const FForgeMeltNode& Node : Plan.Network.GetNodes())
		{
			const FForgeMeltNode* NodeBefore = Before.FindNode(Node.Id);
			const bool bWasPool = NodeBefore != nullptr && NodeBefore->Kind == EForgeMeltNodeKind::Pool;
			Amounts.NewPoolCount += Node.Kind == EForgeMeltNodeKind::Pool && not bWasPool ? 1 : 0;
		}
		return Amounts;
	}

	/** Marks the part of the line that the network itself refused. */
	void AddNetworkFailure(const EForgeMeltRefusal Refusal, FForgeMeltPlan& InOutPlan)
	{
		const double Length = InOutPlan.Curve.GetLength();
		const bool bIsAtEnd = Refusal == EForgeMeltRefusal::TooShort && not InOutPlan.Route.Parts.IsEmpty();
		const double From = bIsAtEnd ? InOutPlan.Route.Parts.Last().LineStart : 0.0;
		InOutPlan.Route.Failures.Add({Refusal, From, bIsAtEnd ? Length : FMath::Min(Length, ForgeMeltKit::PoolRadius)});
		InOutPlan.Refusal = Refusal;
	}
}

FForgeMeltPlan ForgeMeltPlanner::PlanLine(
	const FForgeMeltNetwork& Network, const TArray<FVector2D>& Points, const FForgeMeltTerrain& Terrain,
	const EForgeMeltNodeKind EndKind, const double SnapDistance)
{
	using namespace ForgeMeltPlannerPrivate;
	FForgeMeltPlan Plan;
	if (Points.IsEmpty())
	{
		Plan.Refusal = EForgeMeltRefusal::TooShort;
		return Plan;
	}
	FForgeMeltNetwork Changed = Network;
	const FLineStart Start = FindStart(Changed, Points[0], SnapDistance);
	const FForgeMeltNode* StartNode = Changed.FindNode(Start.NodeId);
	TArray<FForgeMeltFailure> Failures;
	if (Start.Refusal != EForgeMeltRefusal::None)
	{
		Failures.Add({Start.Refusal, 0.0, ForgeMeltKit::PoolRadius});
	}
	const bool bHasCurve = MakePlanCurve(Changed, StartNode, Points, Plan.Curve, Failures);
	if (bHasCurve)
	{
		Plan.Route = PlanRouteFrom(StartNode, Plan.Curve, Terrain);
		FindCollisions(Changed, Start.NodeId, Plan.Curve, Plan.Route);
	}
	else
	{
		Failures.Add({EForgeMeltRefusal::TooShort, 0.0, 0.0});
	}
	// What is wrong with the start or the line itself is the reason to show.
	Plan.Route.Failures.Insert(Failures, 0);
	Plan.Refusal = Plan.Route.GetRefusal();
	if (not Plan.GetIsAllowed())
	{
		return Plan;
	}
	const EForgeMeltRefusal NetworkRefusal = Changed.AddRoute(Start.NodeId, Plan.Route, EndKind, Plan.NewChannelIds);
	if (NetworkRefusal != EForgeMeltRefusal::None)
	{
		AddNetworkFailure(NetworkRefusal, Plan);
		return Plan;
	}
	const FForgeMeltCrossingResult Crossings =
		ForgeMeltCrossings::AddLids(Network, Plan.NewChannelIds, Terrain, Changed);
	Plan.bClosesLastWay = Crossings.bClosesLastWay;
	Plan.ClosedWayLocation = Crossings.ClosedWayLocation;
	Plan.Network = MoveTemp(Changed);
	Plan.Amounts = CountAmounts(Network, Plan, Crossings.LidCount);
	return Plan;
}
