// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailBaseBuilder.h"

#include "Algo/BinarySearch.h"
#include "ShieldRailExit.h"
#include "ShieldRailLinkGenerator.h"
#include "ShieldRailLoopGenerator.h"
#include "ShieldRailLoopOutline.h"
#include "ShieldRailSpur.h"
#include "SupplyLine/ShieldRailSupplyRoute.h"

namespace ShieldRailBaseBuilderPrivate
{
	using FGroup = TArray<FShieldRailRegion>;

	/** @brief One update of a base, step by step. */
	struct FBaseUpdate
	{
		// Sorted by id, so that the order in which they are given does not matter.
		TArray<FShieldRailRegion> Regions;
		const FShieldRailTerrain& Terrain;
		FShieldRailRouteChoice Choice;
		TArray<FGroup> Groups;
		static constexpr int32 HQGroup = 0;
		TArray<FShieldRailPlannedSide> Sides;
		FShieldRailBaseResult Result;

		FBaseUpdate(const TArray<FShieldRailRegion>& InRegions, const FShieldRailTerrain& InTerrain);
		void MakeLoops(const FShieldRailNetwork& Network);
		void MakeExit();
		void MakeSpurs();
		void MakeLinks();
		void MakeSupplyLines();
		void MakeReports();

	private:
		TMap<int32, EShieldRailRefusal> LinkRefusals;

		TArray<int32> GetRegionNodes(const FShieldRailRegion& Region) const;
		TArray<int32> GetGroupNodes(int32 GroupIndex) const;
		TArray<int32> GetHomeNodes() const;
		TArray<int32> GetIslandsByDistance() const;
		void LinkIsland(int32 GroupIndex);
		/** Links the plate among these with the shortest way; all of them get the refusal when there is none. */
		void LinkPlates(const TArray<FShieldRailRegion>& Plates);
		void UpdateAnchors();
	};

	FBaseUpdate::FBaseUpdate(const TArray<FShieldRailRegion>& InRegions, const FShieldRailTerrain& InTerrain)
		: Regions(InRegions)
		, Terrain(InTerrain)
	{
		Regions.Sort([](const FShieldRailRegion& Left, const FShieldRailRegion& Right) { return Left.Id < Right.Id; });
		const TArray<FGroup> TouchingGroups = ShieldRailLoopOutline::GetTouchingGroups(Regions);
		const int32 FoundGroup = TouchingGroups.IndexOfByPredicate([](const FGroup& Group)
		{
			return Group.ContainsByPredicate([](const FShieldRailRegion& Region) { return Region.bIsHQ; });
		});
		// Only the HQ's group leaves lanes between its platforms; everywhere else plates touch or are islands of their own.
		Groups.Add(TouchingGroups[FMath::Max(0, FoundGroup)]);
		TArray<FShieldRailRegion> IslandRegions = Regions;
		IslandRegions.RemoveAll([this](const FShieldRailRegion& Region)
		{
			return Groups[HQGroup].ContainsByPredicate([&Region](const FShieldRailRegion& Member)
			{
				return Member.Id == Region.Id;
			});
		});
		Groups.Append(ShieldRailLoopOutline::GetPlateGroups(IslandRegions));
	}

	/** @return Whether something stands on loop track that is there already, so it came later. */
	bool GetIsOnLoopTrack(const FShieldRailNetwork& Network, const FShieldRailObstacle& Area)
	{
		constexpr double Step = 100.0;
		constexpr double Gap = ShieldRailKit::BedHalfWidthAtGround - 5.0;
		return Network.GetStretches().ContainsByPredicate([&Network, &Area](const FShieldRailStretch& Stretch)
		{
			const FShieldRailTrack* Track = Network.FindTrack(Stretch.TrackId);
			if (Track == nullptr || Track->Source != EShieldRailTrackSource::Loop ||
				Stretch.Curve.GetGapTo(Area.BoundsCentre) > Area.BoundsRadius + Gap)
			{
				return false;
			}
			const double Length = Stretch.Curve.GetLength();
			const int32 StepCount = FMath::Max(1, FMath::CeilToInt32(Length / Step));
			for (int32 StepIndex = 0; StepIndex <= StepCount; ++StepIndex)
			{
				if (Area.GetIsWithin(Stretch.Curve.GetPoint(Length * StepIndex / StepCount), Gap))
				{
					return true;
				}
			}
			return false;
		});
	}

	/** @return What the loops go round: what they went round before, and what is new and not on their track. */
	TArray<FShieldRailObstacle> GetLoopObstacles(
		const FShieldRailNetwork& Network, const TArray<FShieldRailObstacle>& BlockedAreas)
	{
		constexpr double SamePlace = 1.0;
		TArray<FShieldRailObstacle> Obstacles;
		if (const TArray<FShieldRailObstacle>* Known = Network.GetLoopObstacles())
		{
			Obstacles = *Known;
		}
		const int32 KnownCount = Obstacles.Num();
		for (const FShieldRailObstacle& Area : BlockedAreas)
		{
			bool bIsKnown = false;
			for (int32 KnownIndex = 0; KnownIndex < KnownCount && not bIsKnown; ++KnownIndex)
			{
				bIsKnown = Obstacles[KnownIndex].BoundsCentre.Equals(Area.BoundsCentre, SamePlace) &&
					FMath::IsNearlyEqual(Obstacles[KnownIndex].BoundsRadius, Area.BoundsRadius, SamePlace);
			}
			if (not bIsKnown && not GetIsOnLoopTrack(Network, Area))
			{
				Obstacles.Add(Area);
			}
		}
		return Obstacles;
	}

	void FBaseUpdate::MakeLoops(const FShieldRailNetwork& Network)
	{
		FShieldRailTerrain LoopTerrain = Terrain;
		LoopTerrain.BlockedAreas = GetLoopObstacles(Network, Terrain.BlockedAreas);
		const TArray<FShieldRailObstacle> LoopObstacles = LoopTerrain.BlockedAreas;
		for (int32 GroupIndex = 0; GroupIndex < Groups.Num(); ++GroupIndex)
		{
			if (GroupIndex == HQGroup)
			{
				continue;
			}
			for (const FShieldRailRegion& Region : Groups[GroupIndex])
			{
				LoopTerrain.BlockedAreas.Add(Region.GetOutline());
			}
		}
		FShieldRailLoopResult Loops = ShieldRailLoopGenerator::MakeLoops(Groups[HQGroup], LoopTerrain, Network);
		Result.Network = MoveTemp(Loops.Network);
		Result.Network.SetLoopObstacles(LoopObstacles);
		Result.NewTrackIds = MoveTemp(Loops.NewTrackIds);
		Sides = MoveTemp(Loops.Sides);
	}

	void FBaseUpdate::MakeExit()
	{
		const FShieldRailRegion* HQ = Regions.FindByPredicate([](const FShieldRailRegion& Region) { return Region.bIsHQ; });
		if (HQ != nullptr)
		{
			ShieldRailExit::Update(*HQ, Terrain, Result.Network);
		}
	}

	void FBaseUpdate::MakeSpurs()
	{
		ShieldRailSpur::RemoveLoose(Regions, Result.Network);
		for (const FShieldRailRegion& Region : Groups[HQGroup])
		{
			ShieldRailSpur::LayToLoop(Region, Terrain, Result.Network);
		}
	}

	/** @return The nodes on a region's own sides and on its platform, sorted. */
	TArray<int32> FBaseUpdate::GetRegionNodes(const FShieldRailRegion& Region) const
	{
		const FShieldRailObstacle Outline = Region.GetOutline();
		TArray<int32> NodeIds;
		for (const FShieldRailNode& Node : Result.Network.GetNodes())
		{
			const FVector2D Location(Node.Location);
			const bool bIsOnSide = Sides.ContainsByPredicate([&Region, &Location](const FShieldRailPlannedSide& Side)
			{
				return Side.bIsKept && Side.RegionIds.Contains(Region.Id) &&
					Side.Curve.GetGapTo(Location) < ShieldRailRules::SamePointTolerance;
			});
			if (bIsOnSide || Outline.GetDistance(Location) <= 0.0)
			{
				NodeIds.Add(Node.Id);
			}
		}
		return NodeIds;
	}

	TArray<int32> FBaseUpdate::GetGroupNodes(const int32 GroupIndex) const
	{
		TArray<int32> NodeIds;
		for (const FShieldRailRegion& Region : Groups[GroupIndex])
		{
			for (const int32 NodeId : GetRegionNodes(Region))
			{
				NodeIds.AddUnique(NodeId);
			}
		}
		NodeIds.Sort();
		return NodeIds;
	}

	TArray<int32> FBaseUpdate::GetHomeNodes() const
	{
		return Result.Network.GetNodesReachableFrom(GetGroupNodes(HQGroup), EShieldRailCutRule::Ignored);
	}

	TArray<int32> FBaseUpdate::GetIslandsByDistance() const
	{
		TArray<int32> Islands;
		for (int32 GroupIndex = 0; GroupIndex < Groups.Num(); ++GroupIndex)
		{
			if (GroupIndex != HQGroup)
			{
				Islands.Add(GroupIndex);
			}
		}
		const FVector2D Home = Groups[HQGroup][0].Centre;
		Islands.StableSort([this, &Home](const int32 Left, const int32 Right)
		{
			return FVector2D::DistSquared(Groups[Left][0].Centre, Home) <
				FVector2D::DistSquared(Groups[Right][0].Centre, Home);
		});
		return Islands;
	}

	void FBaseUpdate::LinkIsland(const int32 GroupIndex)
	{
		// The link of a gun with an ammunition car starts at its buffer stop, so every such plate has its own.
		for (const FShieldRailRegion& Plate : Groups[GroupIndex])
		{
			if (Plate.GetHasSpur() && ShieldRailSpur::Find(Result.Network, Plate) == nullptr)
			{
				LinkPlates({Plate});
			}
		}
		const TArray<int32> HomeNodes = GetHomeNodes();
		const TArray<int32> IslandNodes = GetGroupNodes(GroupIndex);
		const bool bIsLinked = IslandNodes.ContainsByPredicate([&HomeNodes](const int32 NodeId)
		{
			return Algo::BinarySearch(HomeNodes, NodeId) != INDEX_NONE;
		});
		if (bIsLinked)
		{
			return;
		}
		LinkPlates(Groups[GroupIndex]);
	}

	void FBaseUpdate::LinkPlates(const TArray<FShieldRailRegion>& Plates)
	{
		const TArray<int32> HomeNodes = GetHomeNodes();
		FShieldRailLinkRequest Request;
		Request.TargetNodeIds = HomeNodes;
		Request.AllRegions = Regions;
		const bool bIsChosen = Plates.ContainsByPredicate([this](const FShieldRailRegion& Plate)
		{
			return Plate.Id == Choice.RegionId;
		});
		TArray<FShieldRailLinkRoute> AllRoutes;
		for (const FShieldRailRegion& Plate : Plates)
		{
			Request.Region = Plate;
			TArray<FShieldRailLinkRoute> Routes;
			// Nothing to go to is no route either; an empty list would take any track.
			if (not HomeNodes.IsEmpty())
			{
				ShieldRailLinkGenerator::FindRoutes(Result.Network, Request, Terrain, bIsChosen ? Choice.WantedCount : 1, Routes);
			}
			AllRoutes.Append(MoveTemp(Routes));
		}
		if (AllRoutes.IsEmpty())
		{
			for (const FShieldRailRegion& Plate : Plates)
			{
				LinkRefusals.Add(Plate.Id, EShieldRailRefusal::NoRoute);
			}
			return;
		}
		AllRoutes.StableSort([](const FShieldRailLinkRoute& Left, const FShieldRailLinkRoute& Right)
		{
			return Left.Cost < Right.Cost;
		});
		const int32 RouteCount = FMath::Min(AllRoutes.Num(), bIsChosen ? FMath::Max(1, Choice.WantedCount) : 1);
		FShieldRailLinkRoute& Route = AllRoutes[bIsChosen ? FMath::Max(0, Choice.RouteIndex) % RouteCount : 0];
		Result.RouteCount = bIsChosen ? RouteCount : Result.RouteCount;
		Result.Network = MoveTemp(Route.Network);
		Result.NewTrackIds.Add(Route.TrackId);
	}

	void FBaseUpdate::MakeLinks()
	{
		for (const int32 GroupIndex : GetIslandsByDistance())
		{
			LinkIsland(GroupIndex);
		}
	}

	/** One that is there stays as it is. The owner does not pay for this track. */
	void FBaseUpdate::MakeSupplyLines()
	{
		ShieldRailSupplyRoute::RemoveLoose(Regions, Result.Network);
		for (const FShieldRailRegion& Region : Regions)
		{
			if (Region.bHasSupplyLine && not LinkRefusals.Contains(Region.Id) &&
				ShieldRailSupplyRoute::Lay(Region, Regions, Terrain, Result.Network) != EShieldRailRefusal::None)
			{
				Result.RegionsWithoutSupplyLine.Add(Region.Id);
			}
		}
	}

	void FBaseUpdate::UpdateAnchors()
	{
		TArray<FShieldRailAnchor> Anchors;
		for (int32 GroupIndex = 0; GroupIndex < Groups.Num(); ++GroupIndex)
		{
			// Plates that touch share every entry to their island.
			const TArray<int32> IslandNodes = GroupIndex == HQGroup ? TArray<int32>() : GetGroupNodes(GroupIndex);
			for (const FShieldRailRegion& Region : Groups[GroupIndex])
			{
				FShieldRailAnchor Anchor;
				Anchor.RegionId = Region.Id;
				Anchor.bIsHQ = Region.bIsHQ;
				Anchor.NodeIds = GroupIndex == HQGroup ? GetRegionNodes(Region) : IslandNodes;
				Anchors.Add(MoveTemp(Anchor));
			}
		}
		Anchors.Sort([](const FShieldRailAnchor& Left, const FShieldRailAnchor& Right)
		{
			return Left.RegionId < Right.RegionId;
		});
		Result.Network.SetAnchors(Anchors);
	}

	void FBaseUpdate::MakeReports()
	{
		UpdateAnchors();
		for (const FShieldRailAnchor& Anchor : Result.Network.GetAnchors())
		{
			FShieldRailRegionReport Report;
			Report.RegionId = Anchor.RegionId;
			Report.bIsLinkedToHQ = Result.Network.GetIsRegionLinkedToHQ(Anchor.RegionId);
			Report.LinkRefusal = LinkRefusals.FindRef(Anchor.RegionId);
			for (const FShieldRailPlannedSide& Side : Sides)
			{
				if (not Side.RegionIds.Contains(Anchor.RegionId))
				{
					continue;
				}
				if (Side.bIsKept)
				{
					++Report.LoopSideCount;
					continue;
				}
				Report.DroppedSides.Add(Side.DropReason);
			}
			Result.Regions.Add(MoveTemp(Report));
		}
	}
}

double FShieldRailBaseResult::GetNewTrackLength() const
{
	double Length = 0.0;
	for (const FShieldRailStretch& Stretch : Network.GetStretches())
	{
		Length += NewTrackIds.Contains(Stretch.TrackId) ? Stretch.Curve.GetLength() : 0.0;
	}
	return Length;
}

const FShieldRailRegionReport* FShieldRailBaseResult::FindRegion(const int32 RegionId) const
{
	return Regions.FindByPredicate([RegionId](const FShieldRailRegionReport& Report)
	{
		return Report.RegionId == RegionId;
	});
}

FShieldRailBaseResult ShieldRailBaseBuilder::UpdateBase(
	const TArray<FShieldRailRegion>& Regions, const FShieldRailTerrain& Terrain, const FShieldRailNetwork& Network,
	const FShieldRailRouteChoice& Choice)
{
	if (Regions.IsEmpty())
	{
		FShieldRailBaseResult Unchanged;
		Unchanged.Network = Network;
		return Unchanged;
	}
	ShieldRailBaseBuilderPrivate::FBaseUpdate Update(Regions, Terrain);
	Update.Choice = Choice;
	Update.MakeLoops(Network);
	// Before the links, which join track where there is room left.
	Update.MakeExit();
	Update.MakeSpurs();
	Update.MakeLinks();
	Update.MakeSupplyLines();
	Update.MakeReports();
	return MoveTemp(Update.Result);
}
