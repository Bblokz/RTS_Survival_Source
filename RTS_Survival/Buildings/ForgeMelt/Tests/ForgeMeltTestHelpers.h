// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Buildings/ForgeMelt/ForgeMeltNetwork.h"
#include "RTS_Survival/Buildings/ForgeMelt/ForgeMeltRoute.h"
#include "RTS_Survival/Buildings/ForgeMelt/ForgeMeltTypes.h"

/** Channels made by hand, so that a test does not depend on the route planner, and a check of the whole tree. */
namespace ForgeMeltTestHelpers
{
	inline FForgeMeltRoutePart MakeFlowPart(
		const FVector2D& From, const FVector2D& To, const double StartBed = 0.0, const double EndBed = 0.0)
	{
		FForgeMeltRoutePart Part;
		Part.Kind = EForgeMeltChannelKind::Flow;
		Part.Curve = FForgeMeltCurve::MakeStraight(From, To);
		Part.LineEnd = Part.Curve.GetLength();
		Part.Knots.Add({0.0, StartBed, StartBed});
		Part.Knots.Add({Part.LineEnd, EndBed, EndBed});
		return Part;
	}

	inline FForgeMeltRoutePart MakeStairPart(
		const FVector2D& From, const double Yaw, const int32 StepCount, const double StepRise, const double StartBed = 0.0)
	{
		const double Length = ForgeMeltRoute::GetStairLength(StepCount);
		FForgeMeltRoutePart Part = MakeFlowPart(
			From, From + ForgeMeltMath::GetDirection(Yaw) * Length, StartBed, StartBed + StepRise * StepCount);
		Part.Kind = EForgeMeltChannelKind::Stair;
		Part.StepCount = StepCount;
		return Part;
	}

	/** @return A network with only a tap in the origin that lets metal out along +X. */
	inline FForgeMeltNetwork MakeTapNetwork()
	{
		FForgeMeltNetwork Network;
		Network.SetTap(FVector::ZeroVector, 0.0, 0.0);
		return Network;
	}

	/** Adds one built channel. @return Its id, or none when it was refused. */
	inline int32 AddPart(
		FForgeMeltNetwork& InOutNetwork, const int32 NodeId, const FForgeMeltRoutePart& Part,
		const EForgeMeltNodeKind EndKind = EForgeMeltNodeKind::OpenEnd)
	{
		FForgeMeltRoute Route;
		Route.Parts.Add(Part);
		TArray<int32> ChannelIds;
		if (InOutNetwork.AddRoute(NodeId, Route, EndKind, ChannelIds) != EForgeMeltRefusal::None)
		{
			return INDEX_NONE;
		}
		InOutNetwork.SetChannelBuilt(ChannelIds[0], true);
		return ChannelIds[0];
	}

	/** Adds a built straight flow channel that keeps the bed level of its node. */
	inline int32 AddFlow(
		FForgeMeltNetwork& InOutNetwork, const int32 NodeId, const FVector2D& To,
		const EForgeMeltNodeKind EndKind = EForgeMeltNodeKind::OpenEnd)
	{
		const FForgeMeltNode* Node = InOutNetwork.FindNode(NodeId);
		if (Node == nullptr)
		{
			return INDEX_NONE;
		}
		const double Bed = Node->Location.Z;
		return AddPart(InOutNetwork, NodeId, MakeFlowPart(FVector2D(Node->Location), To, Bed, Bed), EndKind);
	}

	inline int32 GetTapId(const FForgeMeltNetwork& Network)
	{
		const FForgeMeltNode* Tap = Network.GetNodes().FindByPredicate([](const FForgeMeltNode& Node)
		{
			return Node.Kind == EForgeMeltNodeKind::Tap;
		});
		return Tap == nullptr ? INDEX_NONE : Tap->Id;
	}

	inline int32 GetEndNodeId(const FForgeMeltNetwork& Network, const int32 ChannelId)
	{
		const FForgeMeltChannel* Channel = Network.FindChannel(ChannelId);
		return Channel == nullptr ? INDEX_NONE : Channel->EndNodeId;
	}

	/** @return A network with one built channel from the tap along +X. */
	inline FForgeMeltNetwork MakeStraightNetwork(const double Length, int32& OutChannelId)
	{
		FForgeMeltNetwork Network = MakeTapNetwork();
		OutChannelId = AddFlow(Network, GetTapId(Network), FVector2D(Length, 0.0));
		return Network;
	}

	/** @return What is wrong with one node; empty when it is fine. */
	inline FString GetNodeProblem(const FForgeMeltNetwork& Network, const FForgeMeltNode& Node)
	{
		int32 InCount = 0;
		for (const FForgeMeltChannel& Channel : Network.GetChannels())
		{
			InCount += Channel.EndNodeId == Node.Id ? 1 : 0;
		}
		const bool bIsTap = Node.Kind == EForgeMeltNodeKind::Tap;
		const int32 OutCount = Network.GetChannelsFrom(Node.Id).Num();
		if (InCount != (bIsTap ? 0 : 1))
		{
			return FString::Printf(TEXT("node %d has %d channels into it"), Node.Id, InCount);
		}
		const bool bIsEnd = Node.Kind == EForgeMeltNodeKind::Mould || Node.Kind == EForgeMeltNodeKind::OpenEnd;
		if ((bIsEnd && OutCount > 0) || (bIsTap && OutCount > 1))
		{
			return FString::Printf(TEXT("node %d has too many channels out of it"), Node.Id);
		}
		const TArray<double> Yaws = Network.GetArmYaws(Node.Id);
		for (int32 FirstIndex = 0; FirstIndex < Yaws.Num(); ++FirstIndex)
		{
			for (int32 SecondIndex = FirstIndex + 1; SecondIndex < Yaws.Num(); ++SecondIndex)
			{
				const double Degrees = FMath::Abs(FMath::RadiansToDegrees(
					ForgeMeltMath::WrapAngle(Yaws[FirstIndex] - Yaws[SecondIndex])));
				if (Degrees < ForgeMeltRules::SmallestArmDegrees - 1.0)
				{
					return FString::Printf(TEXT("node %d has arms %.1f degrees apart"), Node.Id, Degrees);
				}
			}
		}
		return FString();
	}

	inline bool GetAreIndicesValid(const TArray<int32>& Indices, const int32 Count)
	{
		for (int32 Position = 0; Position < Indices.Num(); ++Position)
		{
			const bool bIsInOrder = Position == 0 || Indices[Position - 1] < Indices[Position];
			if (Indices[Position] < 0 || Indices[Position] >= Count || not bIsInOrder)
			{
				return false;
			}
		}
		return true;
	}

	/** @return What is wrong with one channel; empty when it is fine. */
	inline FString GetChannelProblem(const FForgeMeltNetwork& Network, const FForgeMeltChannel& Channel)
	{
		constexpr double Tolerance = 1.0;
		const FForgeMeltNode* Start = Network.FindNode(Channel.StartNodeId);
		const FForgeMeltNode* End = Network.FindNode(Channel.EndNodeId);
		if (Start == nullptr || End == nullptr)
		{
			return FString::Printf(TEXT("channel %d has no node at an end"), Channel.Id);
		}
		const double Length = Channel.GetLength();
		if (FVector::Distance(Start->Location, Channel.GetLocation(0.0)) > Tolerance ||
			FVector::Distance(End->Location, Channel.GetLocation(Length)) > Tolerance)
		{
			return FString::Printf(TEXT("channel %d does not meet its nodes"), Channel.Id);
		}
		if (not GetAreIndicesValid(Channel.BrokenParts, Channel.GetPartCount()))
		{
			return FString::Printf(TEXT("channel %d has wrong broken parts"), Channel.Id);
		}
		for (const double LidCentre : Channel.LidCentres)
		{
			if (LidCentre < 0.0 || LidCentre > Length)
			{
				return FString::Printf(TEXT("channel %d has a lid outside it"), Channel.Id);
			}
		}
		if (Channel.Kind == EForgeMeltChannelKind::Stair)
		{
			const bool bIsRightLength =
				FMath::Abs(Length - ForgeMeltRoute::GetStairLength(Channel.StepCount)) <= Tolerance;
			return bIsRightLength ? FString() : FString::Printf(TEXT("stair %d has a wrong length"), Channel.Id);
		}
		if (Length < ForgeMeltRules::ShortestFlowChannel - Tolerance)
		{
			return FString::Printf(TEXT("channel %d is only %.0f long"), Channel.Id, Length);
		}
		for (int32 KnotIndex = 1; KnotIndex < Channel.Knots.Num(); ++KnotIndex)
		{
			if (Channel.Knots[KnotIndex].Bed > Channel.Knots[KnotIndex - 1].Bed + 0.1)
			{
				return FString::Printf(TEXT("channel %d runs uphill"), Channel.Id);
			}
		}
		return FString();
	}

	/** @return Whether two channels that share no pool come too near to each other. */
	inline bool GetAreTooNear(const FForgeMeltChannel& First, const FForgeMeltChannel& Second)
	{
		constexpr double SampleStep = 200.0;
		// Two foundations, less what the planner can miss between two of its samples.
		constexpr double SmallestGap = 480.0;
		const bool bShareNode = First.StartNodeId == Second.StartNodeId || First.StartNodeId == Second.EndNodeId ||
			First.EndNodeId == Second.StartNodeId;
		if (bShareNode)
		{
			return false;
		}
		for (double Distance = 0.0; Distance <= First.GetLength(); Distance += SampleStep)
		{
			if (Second.Curve.GetGapTo(First.Curve.GetPoint(Distance)) < SmallestGap)
			{
				return true;
			}
		}
		return false;
	}

	/** @return What is wrong with the tree; empty when all its rules hold. */
	inline FString GetTreeProblem(const FForgeMeltNetwork& Network)
	{
		const TArray<FForgeMeltNode>& Nodes = Network.GetNodes();
		const TArray<FForgeMeltChannel>& Channels = Network.GetChannels();
		// With one channel into each node but the tap, this count leaves no room for a loop or a loose part.
		if (Nodes.Num() != Channels.Num() + 1 || GetTapId(Network) == INDEX_NONE)
		{
			return FString::Printf(TEXT("%d nodes and %d channels are no tree"), Nodes.Num(), Channels.Num());
		}
		TArray<int32> Reached = {GetTapId(Network)};
		for (int32 ReachedIndex = 0; ReachedIndex < Reached.Num() && Reached.Num() <= Nodes.Num(); ++ReachedIndex)
		{
			for (const int32 ChannelId : Network.GetChannelsFrom(Reached[ReachedIndex]))
			{
				Reached.Add(Network.FindChannel(ChannelId)->EndNodeId);
			}
		}
		if (Reached.Num() != Nodes.Num())
		{
			return TEXT("not every node hangs on the tap");
		}
		for (int32 NodeIndex = 0; NodeIndex < Nodes.Num(); ++NodeIndex)
		{
			const FString Problem = GetNodeProblem(Network, Nodes[NodeIndex]);
			if (not Problem.IsEmpty() || (NodeIndex > 0 && Nodes[NodeIndex - 1].Id >= Nodes[NodeIndex].Id))
			{
				return Problem.IsEmpty() ? FString(TEXT("the nodes are not sorted")) : Problem;
			}
		}
		for (int32 ChannelIndex = 0; ChannelIndex < Channels.Num(); ++ChannelIndex)
		{
			const FString Problem = GetChannelProblem(Network, Channels[ChannelIndex]);
			if (not Problem.IsEmpty() || (ChannelIndex > 0 && Channels[ChannelIndex - 1].Id >= Channels[ChannelIndex].Id))
			{
				return Problem.IsEmpty() ? FString(TEXT("the channels are not sorted")) : Problem;
			}
			for (int32 OtherIndex = 0; OtherIndex < ChannelIndex; ++OtherIndex)
			{
				if (GetAreTooNear(Channels[ChannelIndex], Channels[OtherIndex]))
				{
					return FString::Printf(
						TEXT("channels %d and %d are too near"), Channels[ChannelIndex].Id, Channels[OtherIndex].Id);
				}
			}
		}
		return FString();
	}

	/** @return Text that is the same only for the same network, to a tenth of a centimetre. */
	inline FString Describe(const FForgeMeltNetwork& Network)
	{
		FString Text;
		for (const FForgeMeltNode& Node : Network.GetNodes())
		{
			Text += FString::Printf(TEXT("N%d:%d:%.1f,%.1f,%.1f;"), Node.Id, static_cast<int32>(Node.Kind),
			                        Node.Location.X, Node.Location.Y, Node.Location.Z);
		}
		for (const FForgeMeltChannel& Channel : Network.GetChannels())
		{
			Text += FString::Printf(TEXT("C%d:%d-%d:%.1f:%d:%d;"), Channel.Id, Channel.StartNodeId, Channel.EndNodeId,
			                        Channel.GetLength(), Channel.LidCentres.Num(), Channel.BrokenParts.Num());
		}
		return Text;
	}
}
