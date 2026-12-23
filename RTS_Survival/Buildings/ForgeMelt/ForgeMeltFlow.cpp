// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ForgeMeltFlow.h"

#include "Algo/BinarySearch.h"

namespace ForgeMeltFlowPrivate
{
	constexpr double FlowSpeed = 600.0;
	// Half a cycle of the stair.
	constexpr double SecondsPerStep = 3.0;
	constexpr double SecondsToCool = 25.0;
	constexpr double SecondsToMelt = 4.0;
	constexpr double LengthTolerance = 0.01;
	constexpr double HeatTolerance = 1.0e-6;

	/** @return The channels that hang on the tap, each after the one before it. After a split the ids do not tell that. */
	TArray<const FForgeMeltChannel*> GetChannelsDownstream(const FForgeMeltNetwork& Network)
	{
		TArray<const FForgeMeltChannel*> Ordered;
		const auto AddChannelsFrom = [&Network, &Ordered](const int32 NodeId)
		{
			for (const FForgeMeltChannel& Channel : Network.GetChannels())
			{
				if (Channel.StartNodeId == NodeId)
				{
					Ordered.Add(&Channel);
				}
			}
		};
		for (const FForgeMeltNode& Node : Network.GetNodes())
		{
			if (Node.Kind == EForgeMeltNodeKind::Tap)
			{
				AddChannelsFrom(Node.Id);
			}
		}
		for (int32 ChannelIndex = 0; ChannelIndex < Ordered.Num(); ++ChannelIndex)
		{
			AddChannelsFrom(Ordered[ChannelIndex]->EndNodeId);
		}
		return Ordered;
	}

	int32 FindTapId(const FForgeMeltNetwork& Network)
	{
		const FForgeMeltNode* Tap = Network.GetNodes().FindByPredicate([](const FForgeMeltNode& Node)
		{
			return Node.Kind == EForgeMeltNodeKind::Tap;
		});
		return Tap == nullptr ? INDEX_NONE : Tap->Id;
	}

	FForgeMeltChannelFlow* FindFlow(TArray<FForgeMeltChannelFlow>& Flows, const int32 ChannelId)
	{
		const int32 Index = Algo::BinarySearchBy(Flows, ChannelId, &FForgeMeltChannelFlow::ChannelId);
		return Flows.IsValidIndex(Index) ? &Flows[Index] : nullptr;
	}

	/** @return The entry of a channel; a new one is dry. Valid until the next call. */
	FForgeMeltChannelFlow& FindOrAddFlow(TArray<FForgeMeltChannelFlow>& Flows, const int32 ChannelId)
	{
		const int32 Index = Algo::LowerBoundBy(Flows, ChannelId, &FForgeMeltChannelFlow::ChannelId);
		if (not Flows.IsValidIndex(Index) || Flows[Index].ChannelId != ChannelId)
		{
			FForgeMeltChannelFlow NewFlow;
			NewFlow.ChannelId = ChannelId;
			Flows.Insert(NewFlow, Index);
		}
		return Flows[Index];
	}

	/** @return How far metal can lie in a channel. A closed gate or a broken pump lets none in, but what is there stays. */
	double GetLargestWetLength(const FForgeMeltChannel& Channel)
	{
		return Channel.BrokenParts.IsEmpty() ? Channel.GetLength() : Channel.GetPartRange(Channel.BrokenParts[0]).X;
	}

	bool GetIsOpenToEnd(const FForgeMeltChannel& Channel)
	{
		return Channel.GetOpenLength() >= Channel.GetLength() - LengthTolerance;
	}

	bool GetIsFullAndHot(const FForgeMeltChannel& Channel, const FForgeMeltChannelFlow& Flow)
	{
		return GetIsOpenToEnd(Channel) && Flow.WetLength >= Channel.GetLength() - LengthTolerance &&
			Flow.Heat >= 1.0 - HeatTolerance;
	}

	/**
	 * @brief Moves the front of the metal on through one stretch of even speed.
	 * @param StretchEnd Where the stretch ends along the channel.
	 * @param InOutFront The front; stays where it is when it is past the stretch.
	 * @param InOutSeconds The time there is; gets less by what was used.
	 */
	void RunStretch(const double StretchEnd, const double Speed, double& InOutFront, double& InOutSeconds)
	{
		if (InOutFront >= StretchEnd || InOutSeconds <= 0.0)
		{
			return;
		}
		const double SecondsNeeded = (StretchEnd - InOutFront) / Speed;
		if (SecondsNeeded <= InOutSeconds)
		{
			InOutFront = StretchEnd;
			InOutSeconds -= SecondsNeeded;
			return;
		}
		InOutFront += InOutSeconds * Speed;
		InOutSeconds = 0.0;
	}

	void RunFront(const FForgeMeltChannel& Channel, const double Limit, double& InOutFront, double& InOutSeconds)
	{
		if (Channel.Kind == EForgeMeltChannelKind::Stair && Channel.StepCount > 0)
		{
			const double StepsStart = Channel.GetPartRange(0).X;
			const double StepsEnd = Channel.GetPartRange(Channel.StepCount - 1).Y;
			RunStretch(FMath::Min(StepsStart, Limit), FlowSpeed, InOutFront, InOutSeconds);
			RunStretch(FMath::Min(StepsEnd, Limit), ForgeMeltKit::StepSpacing / SecondsPerStep, InOutFront, InOutSeconds);
		}
		RunStretch(Limit, FlowSpeed, InOutFront, InOutSeconds);
	}

	/**
	 * @brief Cools or melts the metal of one channel and lets it run.
	 * @param Seconds The whole time that passes.
	 * @param FedSeconds The last part of it in which metal is let in at the start.
	 * @return For how long of it metal came out at the end.
	 */
	double AdvanceChannel(
		const FForgeMeltChannel& Channel, const double Seconds, const double FedSeconds, FForgeMeltChannelFlow& InOutFlow)
	{
		InOutFlow.Heat = FMath::Max(0.0, InOutFlow.Heat - (Seconds - FedSeconds) / SecondsToCool);
		if (FedSeconds <= 0.0)
		{
			return 0.0;
		}
		// In a dry channel there is nothing to melt first.
		if (InOutFlow.WetLength <= 0.0)
		{
			InOutFlow.Heat = 1.0;
		}
		const double SecondsToHeat = (1.0 - InOutFlow.Heat) * SecondsToMelt;
		if (SecondsToHeat > FedSeconds)
		{
			InOutFlow.Heat += FedSeconds / SecondsToMelt;
			return 0.0;
		}
		InOutFlow.Heat = 1.0;
		double SecondsLeft = FedSeconds - SecondsToHeat;
		RunFront(Channel, Channel.GetOpenLength(), InOutFlow.WetLength, SecondsLeft);
		return GetIsFullAndHot(Channel, InOutFlow) ? SecondsLeft : 0.0;
	}

	/**
	 * @brief When a pool was put into a channel, the metal beyond it goes to the new channel that carries straight on; the split
	 * would show as a dry stretch otherwise.
	 */
	void PassOnMetalAfterSplit(
		const FForgeMeltNetwork& Network, const FForgeMeltChannel& Channel, TArray<FForgeMeltChannelFlow>& InOutFlows)
	{
		constexpr double StraightOnRadians = 0.01;
		const FForgeMeltChannelFlow* Found = FindFlow(InOutFlows, Channel.Id);
		if (Found == nullptr || Found->WetLength <= Channel.GetLength() + LengthTolerance)
		{
			return;
		}
		const FForgeMeltChannelFlow Flow = *Found;
		const double EndYaw = Channel.Curve.GetYawAt(Channel.GetLength());
		for (const int32 NextId : Network.GetChannelsFrom(Channel.EndNodeId))
		{
			const FForgeMeltChannel* Next = Network.FindChannel(NextId);
			const double Turn = ForgeMeltMath::WrapAngle(Next->Curve.GetYawAt(0.0) - EndYaw);
			if (Next->bIsBuilt && FMath::Abs(Turn) < StraightOnRadians && FindFlow(InOutFlows, NextId) == nullptr)
			{
				FForgeMeltChannelFlow& NextFlow = FindOrAddFlow(InOutFlows, NextId);
				NextFlow.WetLength = Flow.WetLength - Channel.GetLength();
				NextFlow.Heat = Flow.Heat;
				return;
			}
		}
	}

	/** Brings the entries in line with a network that may have changed since the last time. */
	void MatchNetwork(
		const FForgeMeltNetwork& Network, const TArray<const FForgeMeltChannel*>& Channels,
		TArray<FForgeMeltChannelFlow>& InOutFlows)
	{
		for (const FForgeMeltChannel* Channel : Channels)
		{
			PassOnMetalAfterSplit(Network, *Channel, InOutFlows);
		}
		for (FForgeMeltChannelFlow& Flow : InOutFlows)
		{
			const FForgeMeltChannel* Channel = Network.FindChannel(Flow.ChannelId);
			const bool bCanBeWet = Channel != nullptr && Channel->bIsBuilt;
			// The metal behind a break is lost with the broken part.
			Flow.WetLength = bCanBeWet ? FMath::Min(Flow.WetLength, GetLargestWetLength(*Channel)) : 0.0;
		}
	}

	void RemoveDryFlows(TArray<FForgeMeltChannelFlow>& InOutFlows)
	{
		InOutFlows.RemoveAll([](const FForgeMeltChannelFlow& Flow) { return Flow.WetLength <= 0.0; });
	}

	/** Sets which channels get metal at this moment. @return Whether anything will still change. */
	bool UpdateFed(
		const FForgeMeltNetwork& Network, const TArray<const FForgeMeltChannel*>& Channels,
		TArray<FForgeMeltChannelFlow>& InOutFlows)
	{
		TSet<int32> FedNodeIds = {FindTapId(Network)};
		bool bIsMoving = false;
		for (const FForgeMeltChannel* Channel : Channels)
		{
			const double OpenLength = Channel->GetOpenLength();
			const bool bIsFed = Channel->bIsBuilt && OpenLength > 0.0 && FedNodeIds.Contains(Channel->StartNodeId);
			FForgeMeltChannelFlow* Flow = FindFlow(InOutFlows, Channel->Id);
			if (Flow == nullptr)
			{
				bIsMoving |= bIsFed;
				continue;
			}
			Flow->bIsFed = bIsFed;
			if (not bIsFed)
			{
				bIsMoving |= Flow->Heat > 0.0;
				continue;
			}
			bIsMoving |= Flow->Heat < 1.0 || Flow->WetLength < OpenLength;
			if (GetIsFullAndHot(*Channel, *Flow))
			{
				FedNodeIds.Add(Channel->EndNodeId);
			}
		}
		return bIsMoving;
	}
}

void FForgeMeltFlow::Advance(const FForgeMeltNetwork& Network, const double Seconds)
{
	using namespace ForgeMeltFlowPrivate;
	const double SecondsPassed = FMath::Max(0.0, Seconds);
	const TArray<const FForgeMeltChannel*> Channels = GetChannelsDownstream(Network);
	MatchNetwork(Network, Channels, M_Channels);
	// For how long metal arrives at each node; always the last part of the time, as it never stops within one step.
	TMap<int32, double> FedSecondsByNode;
	FedSecondsByNode.Add(FindTapId(Network), SecondsPassed);
	for (const FForgeMeltChannel* Channel : Channels)
	{
		if (not Channel->bIsBuilt)
		{
			continue;
		}
		const bool bLetsMetalIn = Channel->GetOpenLength() > 0.0;
		const double FedSeconds = bLetsMetalIn ? FedSecondsByNode.FindRef(Channel->StartNodeId) : 0.0;
		if (FedSeconds <= 0.0 && FindFlow(M_Channels, Channel->Id) == nullptr)
		{
			continue;
		}
		FForgeMeltChannelFlow& Flow = FindOrAddFlow(M_Channels, Channel->Id);
		FedSecondsByNode.Add(Channel->EndNodeId, AdvanceChannel(*Channel, SecondsPassed, FedSeconds, Flow));
	}
	RemoveDryFlows(M_Channels);
	bM_IsMoving = UpdateFed(Network, Channels, M_Channels);
}

void FForgeMeltFlow::FillAll(const FForgeMeltNetwork& Network)
{
	using namespace ForgeMeltFlowPrivate;
	const TArray<const FForgeMeltChannel*> Channels = GetChannelsDownstream(Network);
	MatchNetwork(Network, Channels, M_Channels);
	TSet<int32> FedNodeIds = {FindTapId(Network)};
	for (const FForgeMeltChannel* Channel : Channels)
	{
		const double OpenLength = Channel->GetOpenLength();
		if (not Channel->bIsBuilt || OpenLength <= 0.0 || not FedNodeIds.Contains(Channel->StartNodeId))
		{
			continue;
		}
		FForgeMeltChannelFlow& Flow = FindOrAddFlow(M_Channels, Channel->Id);
		Flow.WetLength = OpenLength;
		Flow.Heat = 1.0;
		if (GetIsOpenToEnd(*Channel))
		{
			FedNodeIds.Add(Channel->EndNodeId);
		}
	}
	RemoveDryFlows(M_Channels);
	bM_IsMoving = UpdateFed(Network, Channels, M_Channels);
}

const FForgeMeltChannelFlow* FForgeMeltFlow::Find(const int32 ChannelId) const
{
	const int32 Index = Algo::BinarySearchBy(M_Channels, ChannelId, &FForgeMeltChannelFlow::ChannelId);
	return M_Channels.IsValidIndex(Index) ? &M_Channels[Index] : nullptr;
}

bool FForgeMeltFlow::GetIsNodeFed(const FForgeMeltNetwork& Network, const int32 NodeId) const
{
	const FForgeMeltNode* Node = Network.FindNode(NodeId);
	if (Node == nullptr)
	{
		return false;
	}
	if (Node->Kind == EForgeMeltNodeKind::Tap)
	{
		return true;
	}
	const FForgeMeltChannel* ChannelInto = Network.FindChannelInto(NodeId);
	const FForgeMeltChannelFlow* Flow = ChannelInto == nullptr ? nullptr : Find(ChannelInto->Id);
	return Flow != nullptr && Flow->bIsFed && ForgeMeltFlowPrivate::GetIsFullAndHot(*ChannelInto, *Flow);
}
