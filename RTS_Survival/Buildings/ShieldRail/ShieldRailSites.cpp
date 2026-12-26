// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailSites.h"

#include "ShieldRailBuildings.h"
#include "ShieldRailCurve.h"
#include "ShieldRailLoopOutline.h"
#include "ShieldRailPlates.h"

namespace ShieldRailSitesPrivate
{
	// Room for one track between two platforms of the loop.
	constexpr double LoopGap = 2.0 * ShieldRailKit::PlatformOffset;
	// Platforms further apart than this are separate islands, with room for a track that passes between them.
	constexpr double IslandGap = 1500.0;

	bool GetHoldsRegion(const TArray<FShieldRailRegion>& Group, const int32 RegionId)
	{
		return Group.ContainsByPredicate([RegionId](const FShieldRailRegion& Region) { return Region.Id == RegionId; });
	}

	/** @brief Collects places for one building. */
	class FSiteFinder
	{
	public:
		FSiteFinder(
			const FShieldRailBuilding& Building, const TArray<FShieldRailRegion>& Regions, const FShieldRailSiteQuery& Query);

		TArray<FShieldRailSite> Find();

	private:
		const FShieldRailBuilding& M_Building;
		const TArray<FShieldRailRegion>& M_Regions;
		const FShieldRailSiteQuery& M_Query;
		TArray<FShieldRailRegion> M_HQGroup;
		TArray<TArray<FShieldRailRegion>> M_Islands;
		TArray<FShieldRailSite> M_Sites;

		void AddSitesBeside(const FShieldRailRegion& Neighbour, double Gap, EShieldRailSiteKind Kind);
		void AddIslandsRound(const FVector2D& Anchor, double YawDegrees);
		void AddSite(const FVector2D& Centre, double ActorYawDegrees, EShieldRailSiteKind Kind, int32 NeighbourId);
		bool GetKeepsOffPlatforms(const FShieldRailRegion& Region, EShieldRailSiteKind Kind, int32 NeighbourId) const;
	};

	FSiteFinder::FSiteFinder(
		const FShieldRailBuilding& Building, const TArray<FShieldRailRegion>& Regions, const FShieldRailSiteQuery& Query)
		: M_Building(Building)
		, M_Regions(Regions)
		, M_Query(Query)
	{
		const FShieldRailRegion* HQ = Regions.FindByPredicate([](const FShieldRailRegion& Region) { return Region.bIsHQ; });
		if (HQ == nullptr)
		{
			return;
		}
		for (const TArray<FShieldRailRegion>& Group : ShieldRailLoopOutline::GetTouchingGroups(Regions))
		{
			if (GetHoldsRegion(Group, HQ->Id))
			{
				M_HQGroup = Group;
			}
		}
		for (const TArray<FShieldRailRegion>& Group : ShieldRailLoopOutline::GetPlateGroups(Regions))
		{
			if (not GetHoldsRegion(M_HQGroup, Group[0].Id))
			{
				M_Islands.Add(Group);
			}
		}
	}

	TArray<FShieldRailSite> FSiteFinder::Find()
	{
		if (M_HQGroup.IsEmpty())
		{
			return {};
		}
		for (const FShieldRailRegion& Region : M_HQGroup)
		{
			AddSitesBeside(Region, LoopGap, EShieldRailSiteKind::Loop);
		}
		for (const TArray<FShieldRailRegion>& Island : M_Islands)
		{
			if (Island.Num() >= ShieldRailPlates::LargestPlateCount)
			{
				continue;
			}
			for (const FShieldRailRegion& Region : Island)
			{
				AddSitesBeside(Region, 0.0, EShieldRailSiteKind::SharedIsland);
			}
		}
		const FShieldRailRegion& HQ = *M_HQGroup.FindByPredicate([](const FShieldRailRegion& Region) { return Region.bIsHQ; });
		TArray<FVector2D> Anchors = M_Query.IslandAnchors;
		if (Anchors.IsEmpty())
		{
			Anchors.Add(HQ.Centre);
		}
		for (const FVector2D& Anchor : Anchors)
		{
			AddIslandsRound(Anchor, HQ.YawDegrees);
		}
		return M_Sites;
	}

	void FSiteFinder::AddSitesBeside(const FShieldRailRegion& Neighbour, const double Gap, const EShieldRailSiteKind Kind)
	{
		const FVector2D PlateHalf = M_Building.GetPlate().GetExtent();
		for (int32 Turn = 0; Turn < 4; ++Turn)
		{
			// The plate's size along the neighbour's axes.
			const FVector2D Half = Turn % 2 == 0 ? PlateHalf : FVector2D(PlateHalf.Y, PlateHalf.X);
			for (int32 Side = 0; Side < 4; ++Side)
			{
				const int32 Axis = Side % 2;
				const double SideYaw = FMath::DegreesToRadians(Neighbour.YawDegrees) + Side * UE_DOUBLE_HALF_PI;
				const FVector2D Outward = ShieldRailMath::GetDirection(SideYaw);
				const FVector2D Along = ShieldRailMath::GetRight(SideYaw);
				const double Aligned = Neighbour.HalfExtent[1 - Axis] - Half[1 - Axis];
				TArray<double, TInlineAllocator<3>> Slides = {0.0};
				if (FMath::Abs(Aligned) > 1.0)
				{
					Slides.Append({Aligned, -Aligned});
				}
				for (const double Slide : Slides)
				{
					AddSite(Neighbour.Centre + Outward * (Neighbour.HalfExtent[Axis] + Half[Axis] + Gap) + Along * Slide,
					        Neighbour.YawDegrees + Turn * 90.0, Kind, Neighbour.Id);
				}
			}
		}
	}

	void FSiteFinder::AddIslandsRound(const FVector2D& Anchor, const double YawDegrees)
	{
		constexpr int32 DirectionCount = 24;
		constexpr double RingStep = 800.0;
		// An island has a track of its own, so it may stand askew where the ground asks for it.
		constexpr int32 TurnCount = 8;
		for (double Distance = M_Query.IslandRange.X; Distance <= M_Query.IslandRange.Y; Distance += RingStep)
		{
			for (int32 Direction = 0; Direction < DirectionCount; ++Direction)
			{
				const double Yaw = UE_DOUBLE_TWO_PI * Direction / DirectionCount;
				for (int32 Turn = 0; Turn < TurnCount; ++Turn)
				{
					AddSite(Anchor + ShieldRailMath::GetDirection(Yaw) * Distance,
					        YawDegrees + Turn * 360.0 / TurnCount, EShieldRailSiteKind::Island, INDEX_NONE);
				}
			}
		}
	}

	void FSiteFinder::AddSite(
		const FVector2D& Centre, const double ActorYawDegrees, const EShieldRailSiteKind Kind, const int32 NeighbourId)
	{
		FShieldRailSite Site;
		Site.Kind = Kind;
		Site.ActorYawDegrees = FRotator3d::NormalizeAxis(ActorYawDegrees);
		Site.ActorLocation = M_Building.GetActorLocation(Centre, Site.ActorYawDegrees);
		Site.Region = M_Building.MakeRegion(M_Query.RegionId, Site.ActorLocation, Site.ActorYawDegrees);
		if (GetKeepsOffPlatforms(Site.Region, Kind, NeighbourId))
		{
			M_Sites.Add(MoveTemp(Site));
		}
	}

	bool FSiteFinder::GetKeepsOffPlatforms(
		const FShieldRailRegion& Region, const EShieldRailSiteKind Kind, const int32 NeighbourId) const
	{
		constexpr double Tolerance = 5.0;
		const FShieldRailObstacle Outline = Region.GetOutline();
		return not M_Regions.ContainsByPredicate([&](const FShieldRailRegion& Other)
		{
			if (Other.Id == NeighbourId)
			{
				return false;
			}
			const bool bIsLoopPair = Kind == EShieldRailSiteKind::Loop && GetHoldsRegion(M_HQGroup, Other.Id);
			return Outline.GetDoesOverlap(Other.GetOutline(), (bIsLoopPair ? LoopGap : IslandGap) - Tolerance);
		});
	}
}

TArray<FShieldRailSite> ShieldRailSites::GetSites(
	const FShieldRailBuilding& Building, const TArray<FShieldRailRegion>& Regions, const FShieldRailSiteQuery& Query)
{
	return ShieldRailSitesPrivate::FSiteFinder(Building, Regions, Query).Find();
}
