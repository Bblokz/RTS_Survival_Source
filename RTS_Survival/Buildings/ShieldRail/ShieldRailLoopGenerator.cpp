// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailLoopGenerator.h"

#include "Algo/AllOf.h"
#include "ShieldRailJunctions.h"
#include "ShieldRailLoopOutline.h"
#include "ShieldRailPaths.h"

namespace ShieldRailLoopGeneratorPrivate
{
	constexpr double SamePoint = ShieldRailRules::SamePointTolerance;
	constexpr double SmallestPart = 25.0;
	constexpr double CoverStep = 400.0;

	/** @brief How good a network is as far as the generator can improve it. */
	struct FHealth
	{
		// Junctions with a bend that is too tight or blocked.
		TArray<int32> BadNodes;
		int32 DeadEndCount = 0;
		int32 PartCount = 0;
	};

	bool GetHasBlockedBend(const FShieldRailJunction& Junction, const TArray<FShieldRailObstacle>& BlockedAreas)
	{
		return Junction.Routes.ContainsByPredicate([&BlockedAreas](const FShieldRailRoute& Route)
		{
			TArray<FShieldRailFailure> Failures;
			if (not Route.GetIsStraightOn())
			{
				ShieldRailPaths::FindBlockedParts(
					Route.Curve, BlockedAreas, ShieldRailKit::BedHalfWidthAtGround, Failures);
			}
			return not Failures.IsEmpty();
		});
	}

	FHealth GetHealth(const FShieldRailNetwork& Network, const TArray<FShieldRailObstacle>& BlockedAreas)
	{
		FHealth Health;
		const FShieldRailJunctionSolver Solver(Network);
		TSet<int32> Seen;
		for (const FShieldRailNode& Node : Network.GetNodes())
		{
			const FShieldRailJunction* Junction = Solver.FindJunction(Node.Id);
			if (Junction != nullptr && (Junction->bIsTooTight || not Junction->bIsConnected ||
				GetHasBlockedBend(*Junction, BlockedAreas)))
			{
				Health.BadNodes.Add(Node.Id);
			}
			Health.DeadEndCount += Solver.GetEnds(Node.Id).Num() == 1 ? 1 : 0;
			if (not Seen.Contains(Node.Id))
			{
				++Health.PartCount;
				Seen.Append(Network.GetNodesReachableFrom({Node.Id}, EShieldRailCutRule::Ignored));
			}
		}
		return Health;
	}

	FShieldRailJoin FindJoinAt(const FShieldRailNetwork& Network, const FVector2D& Location)
	{
		for (const FShieldRailNode& Node : Network.GetNodes())
		{
			if (FVector2D::Distance(FVector2D(Node.Location), Location) < SamePoint)
			{
				return FShieldRailJoin::MakeNode(Node.Id);
			}
		}
		for (const FShieldRailStretch& Stretch : Network.GetStretches())
		{
			double Gap = 0.0;
			const double Distance = Stretch.Curve.GetNearestDistance(Location, Gap);
			if (Gap < SamePoint)
			{
				return FShieldRailJoin::MakeTrack(Stretch.TrackId, Stretch.TrackStart + Distance);
			}
		}
		return FShieldRailJoin();
	}

	bool GetIsLoopTrack(const FShieldRailNetwork& Network, const int32 TrackId)
	{
		const FShieldRailTrack* Track = Network.FindTrack(TrackId);
		return Track != nullptr && Track->Source == EShieldRailTrackSource::Loop;
	}

	bool GetIsOnTrack(const FShieldRailNetwork& Network, const FVector2D& Location)
	{
		return Network.GetStretches().ContainsByPredicate([&Location](const FShieldRailStretch& Stretch)
		{
			return Stretch.Curve.GetGapTo(Location) < SamePoint;
		});
	}

	bool GetIsCovered(const FShieldRailNetwork& Network, const FShieldRailCurve& Curve)
	{
		const double Length = Curve.GetLength();
		const int32 StepCount = FMath::Max(2, FMath::CeilToInt32(Length / CoverStep));
		for (int32 StepIndex = 0; StepIndex <= StepCount; ++StepIndex)
		{
			if (not GetIsOnTrack(Network, Curve.GetPoint(Length * StepIndex / StepCount)))
			{
				return false;
			}
		}
		return true;
	}

	/** Removes loop track that the plan does not have any more, split where the plan leaves it. */
	void RemoveOutdatedTrack(const TArray<FShieldRailPlannedSide>& Sides, FShieldRailNetwork& InOutNetwork)
	{
		for (const FShieldRailPlannedSide& Side : Sides)
		{
			for (const double Distance : {0.0, Side.Curve.GetLength()})
			{
				const FShieldRailJoin Join = FindJoinAt(InOutNetwork, Side.Curve.GetPoint(Distance));
				if (Side.bIsKept && Join.Kind == EShieldRailJoinKind::Track && GetIsLoopTrack(InOutNetwork, Join.TrackId))
				{
					InOutNetwork.SplitTrack(Join.TrackId, Join.TrackDistance);
				}
			}
		}
		constexpr double TestedAlphas[] = {0.1, 0.5, 0.9};
		TArray<int32> OutdatedIds;
		for (const FShieldRailStretch& Stretch : InOutNetwork.GetStretches())
		{
			const double Length = Stretch.Curve.GetLength();
			const bool bIsPlanned = Algo::AllOf(TestedAlphas, [&Sides, &Stretch, Length](const double Alpha)
			{
				const FVector2D Point = Stretch.Curve.GetPoint(Length * Alpha);
				return Sides.ContainsByPredicate([&Point](const FShieldRailPlannedSide& Side)
				{
					return Side.bIsKept && Side.Curve.GetGapTo(Point) < SamePoint;
				});
			});
			if (not bIsPlanned && GetIsLoopTrack(InOutNetwork, Stretch.TrackId))
			{
				OutdatedIds.Add(Stretch.Id);
			}
		}
		for (const int32 StretchId : OutdatedIds)
		{
			InOutNetwork.RemoveStretch(StretchId, false);
		}
	}

	/** Lays the parts of a side that are not there yet, from node to node. */
	void AddMissingParts(const FShieldRailCurve& SideCurve, FShieldRailLoopResult& InOutResult)
	{
		const double Length = SideCurve.GetLength();
		TArray<double> PartEnds = {0.0, Length};
		for (const FShieldRailNode& Node : InOutResult.Network.GetNodes())
		{
			double Gap = 0.0;
			const double Distance = SideCurve.GetNearestDistance(FVector2D(Node.Location), Gap);
			if (Gap < SamePoint && Distance > SmallestPart && Distance < Length - SmallestPart)
			{
				PartEnds.Add(Distance);
			}
		}
		PartEnds.Sort();
		for (int32 PartIndex = 0; PartIndex + 1 < PartEnds.Num(); ++PartIndex)
		{
			if (PartEnds[PartIndex + 1] - PartEnds[PartIndex] < SmallestPart)
			{
				continue;
			}
			const FShieldRailCurve Part = SideCurve.GetPart(PartEnds[PartIndex], PartEnds[PartIndex + 1]);
			if (GetIsCovered(InOutResult.Network, Part))
			{
				continue;
			}
			FShieldRailNewTrack NewTrack;
			NewTrack.Source = EShieldRailTrackSource::Loop;
			NewTrack.bAllowsTightBends = true;
			NewTrack.StartJoin = FindJoinAt(InOutResult.Network, Part.GetPoint(0.0));
			NewTrack.EndJoin = FindJoinAt(InOutResult.Network, Part.GetPoint(Part.GetLength()));
			int32 TrackId = INDEX_NONE;
			if (InOutResult.Network.AddTrack(Part, NewTrack, TrackId) == EShieldRailRefusal::None)
			{
				InOutResult.NewTrackIds.Add(TrackId);
			}
		}
	}

	/** @brief A side between two platforms, with the pieces that carry it on in both directions up to the next junction. */
	struct FShortCut
	{
		double Length = 0.0;
		TArray<int32> StretchIds;
		bool bIsAtBadNode = false;
	};

	/** @return The end of the stretch that goes straight on where another one ends; none at a corner or a junction. */
	FShieldRailStretchEnd GetEndStraightOn(
		const FShieldRailNetwork& Network, const FShieldRailStretchEnd& End, const int32 NodeId)
	{
		constexpr double SmallestTurn = 0.05;
		const TArray<FShieldRailStretchEnd> Ends = Network.GetEndsAtNode(NodeId);
		if (Ends.Num() != 2)
		{
			return FShieldRailStretchEnd();
		}
		const FShieldRailStretchEnd& Other = Ends[Ends[0].StretchId == End.StretchId ? 1 : 0];
		const double Turn = ShieldRailMath::WrapAngle(
			Network.GetOutwardYaw(Other) - Network.GetOutwardYaw(End) - UE_DOUBLE_PI);
		return FMath::Abs(Turn) < SmallestTurn ? Other : FShieldRailStretchEnd();
	}

	FShortCut MakeShortCut(const FShieldRailNetwork& Network, const FShieldRailStretch& Middle, const FHealth& Health)
	{
		FShortCut ShortCut;
		ShortCut.StretchIds.Add(Middle.Id);
		ShortCut.Length = Middle.Curve.GetLength();
		for (const int32 FirstNodeId : {Middle.StartNodeId, Middle.EndNodeId})
		{
			int32 NodeId = FirstNodeId;
			int32 StretchId = Middle.Id;
			while (true)
			{
				const TArray<FShieldRailStretchEnd> Ends = Network.GetEndsAtNode(NodeId);
				const FShieldRailStretchEnd* End = Ends.FindByPredicate([StretchId](const FShieldRailStretchEnd& Candidate)
				{
					return Candidate.StretchId == StretchId;
				});
				const FShieldRailStretchEnd Next =
					End == nullptr ? FShieldRailStretchEnd() : GetEndStraightOn(Network, *End, NodeId);
				const FShieldRailStretch* NextStretch = Network.FindStretch(Next.StretchId);
				if (NextStretch == nullptr || ShortCut.StretchIds.Contains(NextStretch->Id) ||
					not GetIsLoopTrack(Network, NextStretch->TrackId))
				{
					break;
				}
				ShortCut.StretchIds.Add(NextStretch->Id);
				ShortCut.Length += NextStretch->Curve.GetLength();
				NodeId = NextStretch->StartNodeId == NodeId ? NextStretch->EndNodeId : NextStretch->StartNodeId;
				StretchId = NextStretch->Id;
			}
			ShortCut.bIsAtBadNode |= Health.BadNodes.Contains(NodeId);
		}
		return ShortCut;
	}

	/** @return Short cuts next to a bend that is too tight or blocked, shortest first. */
	TArray<FShortCut> GetRemovableShortCuts(
		const FShieldRailNetwork& Network, const TArray<FShieldRailPlannedSide>& Sides, const FHealth& Health)
	{
		TArray<FShortCut> ShortCuts;
		for (const FShieldRailStretch& Stretch : Network.GetStretches())
		{
			const FVector2D Middle = Stretch.Curve.GetPoint(Stretch.Curve.GetLength() * 0.5);
			const bool bIsShared = Sides.ContainsByPredicate([&Middle](const FShieldRailPlannedSide& Side)
			{
				return Side.bIsKept && Side.RegionIds.Num() == 2 && Side.Curve.GetGapTo(Middle) < SamePoint;
			});
			if (not bIsShared || not GetIsLoopTrack(Network, Stretch.TrackId))
			{
				continue;
			}
			const FShortCut ShortCut = MakeShortCut(Network, Stretch, Health);
			if (ShortCut.bIsAtBadNode)
			{
				ShortCuts.Add(ShortCut);
			}
		}
		ShortCuts.StableSort([](const FShortCut& Left, const FShortCut& Right) { return Left.Length < Right.Length; });
		return ShortCuts;
	}

	/** Leaves out shared sides whose bends have no room or something in them, while everything stays connected. */
	void LoosenTightBends(
		const TArray<FShieldRailPlannedSide>& Sides, const TArray<FShieldRailObstacle>& BlockedAreas,
		FShieldRailNetwork& InOutNetwork)
	{
		constexpr int32 LargestRoundCount = 12;
		FHealth Health = GetHealth(InOutNetwork, BlockedAreas);
		for (int32 Round = 0; Round < LargestRoundCount && not Health.BadNodes.IsEmpty(); ++Round)
		{
			bool bIsImproved = false;
			for (const FShortCut& ShortCut : GetRemovableShortCuts(InOutNetwork, Sides, Health))
			{
				FShieldRailNetwork Looser = InOutNetwork;
				for (const int32 StretchId : ShortCut.StretchIds)
				{
					Looser.RemoveStretch(StretchId);
				}
				const FHealth LooserHealth = GetHealth(Looser, BlockedAreas);
				if (LooserHealth.BadNodes.Num() < Health.BadNodes.Num() &&
					LooserHealth.DeadEndCount <= Health.DeadEndCount && LooserHealth.PartCount <= Health.PartCount)
				{
					InOutNetwork = MoveTemp(Looser);
					Health = LooserHealth;
					bIsImproved = true;
					break;
				}
			}
			if (not bIsImproved)
			{
				return;
			}
		}
	}
}

FShieldRailLoopResult ShieldRailLoopGenerator::MakeLoops(
	const TArray<FShieldRailRegion>& Regions, const FShieldRailTerrain& Terrain, const FShieldRailNetwork& Network)
{
	using namespace ShieldRailLoopGeneratorPrivate;
	FShieldRailLoopResult Result;
	Result.Network = Network;
	for (const TArray<FShieldRailRegion>& Group : ShieldRailLoopOutline::GetTouchingGroups(Regions))
	{
		TArray<FShieldRailObstacle> BlockedAreas = Terrain.BlockedAreas;
		for (const FShieldRailRegion& Region : Regions)
		{
			const bool bIsInGroup = Group.ContainsByPredicate([&Region](const FShieldRailRegion& Member)
			{
				return Member.Id == Region.Id;
			});
			if (not bIsInGroup)
			{
				BlockedAreas.Add(Region.GetOutline());
			}
		}
		Result.Sides.Append(FShieldRailLoopPlanner(Group, Terrain, BlockedAreas, Network).MakePlan());
	}
	RemoveOutdatedTrack(Result.Sides, Result.Network);
	for (const FShieldRailPlannedSide& Side : Result.Sides)
	{
		if (Side.bIsKept)
		{
			AddMissingParts(Side.Curve, Result);
		}
	}
	Result.Network.MergeSplitTracks();
	LoosenTightBends(Result.Sides, Terrain.BlockedAreas, Result.Network);
	const FShieldRailNetwork& FinalNetwork = Result.Network;
	Result.NewTrackIds.RemoveAll([&FinalNetwork](const int32 TrackId) { return FinalNetwork.FindTrack(TrackId) == nullptr; });
	return Result;
}
