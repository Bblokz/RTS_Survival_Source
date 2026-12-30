// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailBaseState.h"

#include "ShieldRailBaseBuilder.h"
#include "ShieldRailExit.h"
#include "ShieldRailJunctions.h"
#include "ShieldRailSettings.h"
#include "ShieldRailSpur.h"
#include "Roundhouse/ShieldRailTrainPilot.h"

namespace ShieldRailBaseStatePrivate
{
	constexpr double CentimetresPerMetre = 100.0;

	double GetTrackLength(const FShieldRailNetwork& Network, const TArray<int32>& TrackIds)
	{
		double Length = 0.0;
		for (const int32 TrackId : TrackIds)
		{
			const FShieldRailTrack* Track = Network.FindTrack(TrackId);
			Length += Track == nullptr ? 0.0 : Track->Length;
		}
		return Length;
	}

	bool GetIsOnTrack(const FShieldRailObstacle& Area, const FShieldRailCurve& Curve, const double Clearance)
	{
		constexpr double Step = 200.0;
		if (Curve.GetGapTo(Area.BoundsCentre) > Area.BoundsRadius + Clearance)
		{
			return false;
		}
		const double Length = Curve.GetLength();
		const int32 StepCount = FMath::Max(1, FMath::CeilToInt32(Length / Step));
		for (int32 StepIndex = 0; StepIndex <= StepCount; ++StepIndex)
		{
			if (Area.GetIsWithin(Curve.GetPoint(Length * StepIndex / StepCount), Clearance))
			{
				return true;
			}
		}
		return false;
	}

	/** @return Whether the platform would lie on another one; plates that only touch are fine. */
	bool GetIsOnPlatform(const FShieldRailRegion& Region, const TArray<FShieldRailPlatform>& Platforms)
	{
		constexpr double Tolerance = 10.0;
		FShieldRailRegion Inside = Region;
		Inside.HalfExtent -= FVector2D(Tolerance, Tolerance);
		const FShieldRailObstacle Outline = Inside.GetOutline();
		return Platforms.ContainsByPredicate([&Region, &Outline](const FShieldRailPlatform& Other)
		{
			return Other.Region.Id != Region.Id && Outline.GetDoesOverlap(Other.Region.GetOutline(), 0.0);
		});
	}

	/** @return How many junctions the kit of pieces cannot build. */
	int32 GetBadJunctionCount(const FShieldRailNetwork& Network)
	{
		const FShieldRailJunctionSolver Solver(Network);
		int32 Count = 0;
		for (const FShieldRailNode& Node : Network.GetNodes())
		{
			const FShieldRailJunction* Junction = Solver.FindJunction(Node.Id);
			Count += Junction != nullptr && (Junction->bIsTooTight || not Junction->bIsConnected) ? 1 : 0;
		}
		return Count;
	}

	EShieldRailRefusal GetRefusal(const FShieldRailRegionReport& Report)
	{
		if (Report.LinkRefusal != EShieldRailRefusal::None)
		{
			return Report.LinkRefusal;
		}
		if (not Report.DroppedSides.IsEmpty() && Report.LoopSideCount == 0)
		{
			return Report.DroppedSides[0];
		}
		return EShieldRailRefusal::NoRoute;
	}
}

const FShieldRailPlatform* FShieldRailBaseState::FindPlatform(const int32 RegionId) const
{
	return M_Platforms.FindByPredicate([RegionId](const FShieldRailPlatform& Platform)
	{
		return Platform.Region.Id == RegionId;
	});
}

const FShieldRailPlatform* FShieldRailBaseState::FindHQ() const
{
	return M_Platforms.FindByPredicate([](const FShieldRailPlatform& Platform) { return Platform.Region.bIsHQ; });
}

TArray<FShieldRailRegion> FShieldRailBaseState::GetRegions() const
{
	TArray<FShieldRailRegion> Regions;
	Regions.Reserve(M_Platforms.Num());
	for (const FShieldRailPlatform& Platform : M_Platforms)
	{
		Regions.Add(Platform.Region);
	}
	return Regions;
}

void FShieldRailBaseState::SetHeadquarters(const FShieldRailPlatform& Platform)
{
	M_Platforms = {Platform};
	M_Platforms[0].Region.bIsHQ = true;
	M_NextRegionId = Platform.Region.Id + 1;
	M_Network = FShieldRailNetwork();
	M_Damage.Reset();
	M_TrackQueue.Reset();
	M_LaidLength = 0.0;
	bM_IsHQLost = false;
	++M_Revision;
	++M_TravelRevision;
}

FShieldRailChanges FShieldRailBaseState::LoseHeadquarters(const double Reach)
{
	FShieldRailChanges Changes;
	const FShieldRailPlatform* HQ = FindHQ();
	if (HQ == nullptr || bM_IsHQLost)
	{
		return Changes;
	}
	bM_IsHQLost = true;
	for (const int32 TrackId : TArray<int32>(M_TrackQueue))
	{
		M_Network.RemoveTrack(TrackId);
	}
	M_TrackQueue.Reset();
	M_Damage.Reset();
	const FShieldRailObstacle Outline = HQ->Region.GetOutline();
	for (const FShieldRailTrack& Track : M_Network.GetTracks())
	{
		for (int32 SectionIndex = 0; SectionIndex < Track.GetSectionCount(); ++SectionIndex)
		{
			const FShieldRailSectionId Section{Track.Id, SectionIndex};
			const bool bIsNear = Track.Source == EShieldRailTrackSource::Exit ||
				Outline.GetDistance(FVector2D(GetSectionLocation(Section))) < Reach;
			if (bIsNear && not GetIsCut(Section))
			{
				Changes.Cut.Add(Section);
			}
		}
	}
	for (const FShieldRailSectionId& Section : Changes.Cut)
	{
		M_Network.SetSectionCut(Section.TrackId, Section.SectionIndex, true);
	}
	++M_Revision;
	++M_TravelRevision;
	return Changes;
}

FShieldRailTerrain FShieldRailBaseState::GetTerrainWithPlatforms(
	const FShieldRailTerrain& Terrain, const FShieldRailPlatform* ExtraPlatform) const
{
	TArray<TPair<FShieldRailObstacle, double>> Tops;
	for (const FShieldRailPlatform& Platform : M_Platforms)
	{
		Tops.Emplace(Platform.Region.GetOutline(), Platform.TopHeight);
	}
	if (ExtraPlatform != nullptr)
	{
		Tops.Emplace(ExtraPlatform->Region.GetOutline(), ExtraPlatform->TopHeight);
	}
	FShieldRailTerrain WithPlatforms = Terrain;
	WithPlatforms.GroundHeight = [Tops = MoveTemp(Tops), Ground = Terrain.GroundHeight](const FVector2D& Point)
	{
		for (const TPair<FShieldRailObstacle, double>& Top : Tops)
		{
			// Inside the distance is zero, so it needs some clearance to count.
			constexpr double EdgeClearance = 1.0;
			if (Top.Key.GetIsWithin(Point, EdgeClearance))
			{
				return Top.Value;
			}
		}
		return Ground ? Ground(Point) : 0.0;
	};
	return WithPlatforms;
}

bool FShieldRailBaseState::GetIsOutOfReach(const FShieldRailRegion& Region, const FShieldRailNetwork& Changed) const
{
	const bool bIsCut = Changed.GetTracks().ContainsByPredicate([](const FShieldRailTrack& Track)
	{
		return not Track.CutSections.IsEmpty();
	});
	// While track is shot the way may be missing for that reason only; it comes back with the repair.
	if (bIsCut || (not Region.GetHasSpur() && not Region.GetHasSecondSpur()))
	{
		return false;
	}
	FShieldRailNetwork Built = Changed;
	for (const FShieldRailTrack& Track : Changed.GetTracks())
	{
		Built.SetTrackBuilt(Track.Id, true);
	}
	// A car can turn on a short piece of track, a train cannot.
	const bool bIsTrainShutIn = Region.GetIsForTrain() && not FShieldRailTrainPilot::GetHasWayOut(Built, Region);
	return bIsTrainShutIn || not ShieldRailSpur::GetCanBeReached(Built, Region);
}

bool FShieldRailBaseState::GetLosesSpur(
	const TArray<FShieldRailRegion>& Regions, const FShieldRailNetwork& Changed) const
{
	return Regions.ContainsByPredicate([this, &Changed](const FShieldRailRegion& Region)
	{
		const bool bNeedsSpur = Region.GetHasSpur() &&
			(FindPlatform(Region.Id) == nullptr || ShieldRailSpur::Find(M_Network, Region) != nullptr);
		return bNeedsSpur && ShieldRailSpur::Find(Changed, Region) == nullptr;
	});
}

FShieldRailPurchase FShieldRailBaseState::PlanRegion(
	const FShieldRailPlatform& Platform, const FShieldRailTerrain& Terrain, const FShieldRailPlanOptions& Options) const
{
	FShieldRailPurchase Purchase;
	Purchase.Platform = Platform;
	Purchase.Revision = M_Revision;
	if (bM_IsHQLost)
	{
		Purchase.Refusal = EShieldRailRefusal::NoRoute;
		return Purchase;
	}
	const FShieldRailObstacle Outline = Platform.Region.GetOutline();
	const bool bIsOnBlockedGround = Terrain.BlockedAreas.ContainsByPredicate([&Outline](const FShieldRailObstacle& Area)
	{
		return Outline.GetDoesOverlap(Area, 0.0);
	});
	// The player may point at a plate that is there, and the search for a site is not asked then.
	const bool bIsBlocked = bIsOnBlockedGround ||
		ShieldRailBaseStatePrivate::GetIsOnPlatform(Platform.Region, M_Platforms);
	// A loop makes way for the platform, but links and hand-laid track stay where they are.
	for (const FShieldRailStretch& Stretch : M_Network.GetStretches())
	{
		const FShieldRailTrack* Track = M_Network.FindTrack(Stretch.TrackId);
		if (Track != nullptr && Track->Source != EShieldRailTrackSource::Loop &&
			ShieldRailBaseStatePrivate::GetIsOnTrack(Outline, Stretch.Curve, ShieldRailKit::BedHalfWidthAtGround))
		{
			Purchase.Refusal = EShieldRailRefusal::TooCloseToTrack;
			return Purchase;
		}
	}
	if (FindHQ() != nullptr && ShieldRailExit::GetIsBlockedBy(FindHQ()->Region, Platform.Region))
	{
		Purchase.Refusal = EShieldRailRefusal::BlocksExit;
		return Purchase;
	}
	if (FindHQ() == nullptr || bIsBlocked)
	{
		Purchase.Refusal = bIsBlocked ? EShieldRailRefusal::Blocked : EShieldRailRefusal::NotConnected;
		return Purchase;
	}
	TArray<FShieldRailRegion> Regions = GetRegions();
	Regions.Add(Platform.Region);
	FShieldRailBaseResult Result = ShieldRailBaseBuilder::UpdateBase(
		Regions, GetTerrainWithPlatforms(Terrain, &Platform), M_Network,
		{Platform.Region.Id, Options.RouteIndex, Options.WantedRouteCount});
	Purchase.RouteCount = Result.RouteCount;
	Purchase.NewTrackLength = Result.GetNewTrackLength();
	Purchase.Network = MoveTemp(Result.Network);
	const FShieldRailRegionReport* Report = Result.FindRegion(Platform.Region.Id);
	if (Report == nullptr)
	{
		Purchase.Refusal = EShieldRailRefusal::NoRoute;
		return Purchase;
	}
	Purchase.LoopSideCount = Report->LoopSideCount;
	// The first region round the HQ may hang on the HQ's own loop; what counts is that there is a route.
	Purchase.Refusal = Report->bIsLinkedToHQ
		                   ? EShieldRailRefusal::None
		                   : ShieldRailBaseStatePrivate::GetRefusal(*Report);
	Purchase.Refusal = Purchase.GetIsAllowed() && Result.RegionsWithoutSupplyLine.Contains(Platform.Region.Id)
		                   ? EShieldRailRefusal::NoSupplyLine
		                   : Purchase.Refusal;
	// A loop that gives way to the new platform can squeeze a junction that was fine.
	const bool bSpoilsJunction = Purchase.Refusal == EShieldRailRefusal::None &&
		ShieldRailBaseStatePrivate::GetBadJunctionCount(Purchase.Network) >
		ShieldRailBaseStatePrivate::GetBadJunctionCount(M_Network);
	Purchase.Refusal = bSpoilsJunction ? EShieldRailRefusal::NoRoomForJunction : Purchase.Refusal;
	Purchase.Refusal = Purchase.GetIsAllowed() && GetLosesSpur(Regions, Purchase.Network)
		                   ? EShieldRailRefusal::NoRoute
		                   : Purchase.Refusal;
	const bool bIsTrainShutIn = GetRegions().ContainsByPredicate([this, &Purchase](const FShieldRailRegion& Region)
	{
		return Region.GetIsForTrain() && GetIsOutOfReach(Region, Purchase.Network) && not GetIsOutOfReach(Region, M_Network);
	});
	Purchase.Refusal = Purchase.GetIsAllowed() && bIsTrainShutIn ? EShieldRailRefusal::NoWayOutForTrain : Purchase.Refusal;
	Purchase.Refusal = Purchase.GetIsAllowed() && GetIsOutOfReach(Platform.Region, Purchase.Network)
		                   ? (Platform.Region.GetIsForTrain() ? EShieldRailRefusal::NoWayOutForTrain : EShieldRailRefusal::NoRoute)
		                   : Purchase.Refusal;
	const bool bIsTooFar = Options.LargestNewTrackLength > 0.0 && Purchase.RouteCount > 0 &&
		Purchase.NewTrackLength > Options.LargestNewTrackLength;
	Purchase.Refusal = Purchase.GetIsAllowed() && bIsTooFar ? EShieldRailRefusal::TooFarForLink : Purchase.Refusal;
	return Purchase;
}

bool FShieldRailBaseState::Commit(const FShieldRailPurchase& Purchase)
{
	if (not Purchase.GetIsAllowed() || Purchase.Revision != M_Revision)
	{
		return false;
	}
	M_Platforms.Add(Purchase.Platform);
	M_NextRegionId = FMath::Max(M_NextRegionId, Purchase.Platform.Region.Id + 1);
	SetNetworkKeepingCuts(Purchase.Network);
	return true;
}

void FShieldRailBaseState::SetNetworkKeepingCuts(const FShieldRailNetwork& Network)
{
	const TArray<FShieldRailCut> Cuts = GetCuts();
	const FShieldRailNetwork OldNetwork = M_Network;
	SetNetwork(Network);
	// What was repaired since the plan was made is still cut in the plan.
	for (const FShieldRailCut& Cut : GetCuts())
	{
		const FShieldRailTrack* OldTrack = OldNetwork.FindTrack(Cut.Section.TrackId);
		if (OldTrack != nullptr && not OldTrack->CutSections.Contains(Cut.Section.SectionIndex))
		{
			M_Network.SetSectionCut(Cut.Section.TrackId, Cut.Section.SectionIndex, false);
		}
	}
	for (const FShieldRailCut& Cut : Cuts)
	{
		const FShieldRailTrack* Track = M_Network.FindTrack(Cut.Section.TrackId);
		if (Track != nullptr && Cut.Section.SectionIndex < Track->GetSectionCount())
		{
			M_Network.SetSectionCut(Cut.Section.TrackId, Cut.Section.SectionIndex, true);
		}
	}
}

int32 FShieldRailBaseState::FindRegionAt(const FVector2D& Point) const
{
	const FShieldRailPlatform* Platform = M_Platforms.FindByPredicate([&Point](const FShieldRailPlatform& Candidate)
	{
		return Candidate.Region.GetOutline().GetDistance(Point) <= 0.0;
	});
	return Platform == nullptr ? INDEX_NONE : Platform->Region.Id;
}

bool FShieldRailBaseState::RemoveRegion(const int32 RegionId, const FShieldRailTerrain& Terrain)
{
	const FShieldRailRemoval Removal = PlanRemoval(RegionId, Terrain);
	return Removal.CutOffRegions.IsEmpty() && CommitRemoval(Removal);
}

bool FShieldRailBaseState::CommitRemoval(const FShieldRailRemoval& Removal)
{
	if (not Removal.bIsPossible || Removal.Revision != M_Revision)
	{
		return false;
	}
	M_Platforms.RemoveAll([&Removal](const FShieldRailPlatform& Platform)
	{
		return Platform.Region.Id == Removal.RegionId;
	});
	SetNetworkKeepingCuts(Removal.Network);
	return true;
}

int32 FShieldRailBaseState::GetRouteCount(const int32 RegionId) const
{
	constexpr int32 LargestCount = 2;
	return M_Network.GetRouteCountToHQ(RegionId, LargestCount);
}

FShieldRailRemoval FShieldRailBaseState::PlanRemoval(const int32 RegionId, const FShieldRailTerrain& Terrain) const
{
	FShieldRailRemoval Removal;
	Removal.RegionId = RegionId;
	Removal.Revision = M_Revision;
	const FShieldRailPlatform* Platform = FindPlatform(RegionId);
	if (Platform == nullptr || Platform->Region.bIsHQ)
	{
		return Removal;
	}
	TArray<FShieldRailPlatform> Platforms = M_Platforms;
	Platforms.RemoveAll([RegionId](const FShieldRailPlatform& Other) { return Other.Region.Id == RegionId; });
	const auto GetCutOff = [this, &Platforms](const FShieldRailNetwork& Network)
	{
		TArray<int32> CutOff;
		for (const FShieldRailPlatform& Other : Platforms)
		{
			const int32 OtherId = Other.Region.Id;
			if (M_Network.GetIsRegionLinkedToHQ(OtherId) && not Network.GetIsRegionLinkedToHQ(OtherId))
			{
				CutOff.Add(OtherId);
			}
		}
		return CutOff;
	};
	// A point on the edge counts too.
	constexpr double EdgeTolerance = 1.0;
	FShieldRailNetwork Network = M_Network;
	TArray<int32> LinkIds;
	for (const FShieldRailTrack& Track : M_Network.GetTracks())
	{
		if (Track.Source == EShieldRailTrackSource::Link)
		{
			LinkIds.Add(Track.Id);
		}
	}
	// Only the links that end on this platform; the others were laid for somebody else.
	const FShieldRailObstacle Outline = Platform->Region.GetOutline();
	for (const int32 LinkId : LinkIds)
	{
		const bool bServesRegion = M_Network.GetStretches().ContainsByPredicate([LinkId, EdgeTolerance, &Outline](const FShieldRailStretch& Stretch)
		{
			return Stretch.TrackId == LinkId && ShieldRailBaseStatePrivate::GetIsOnTrack(Outline, Stretch.Curve, EdgeTolerance);
		});
		FShieldRailNetwork Without = Network;
		Without.RemoveTrack(LinkId);
		if (bServesRegion && GetCutOff(Without).IsEmpty())
		{
			Network = MoveTemp(Without);
		}
	}
	TArray<FShieldRailRegion> Regions = GetRegions();
	Regions.RemoveAll([RegionId](const FShieldRailRegion& Region) { return Region.Id == RegionId; });
	FShieldRailBaseResult Result =
		ShieldRailBaseBuilder::UpdateBase(Regions, GetTerrainWithPlatforms(Terrain), Network);
	Removal.CutOffRegions = GetCutOff(Result.Network);
	Removal.Network = MoveTemp(Result.Network);
	Removal.bIsPossible = true;
	return Removal;
}

FShieldRailTrackPlan FShieldRailBaseState::PlanTrack(
	const TArray<FVector2D>& Points, const FShieldRailTerrain& Terrain, const double SnapDistance) const
{
	if (bM_IsHQLost)
	{
		FShieldRailTrackPlan Refused;
		Refused.Refusal = EShieldRailRefusal::NoRoute;
		return Refused;
	}
	FShieldRailTerrain WithPlatforms = GetTerrainWithPlatforms(Terrain);
	for (const FShieldRailPlatform& Platform : M_Platforms)
	{
		WithPlatforms.BlockedAreas.Add(Platform.Region.GetOutline());
	}
	return ShieldRailPaths::PlanDraggedTrack(M_Network, Points, WithPlatforms, SnapDistance);
}

FShieldRailTrackPlan FShieldRailBaseState::PlanPassing(
	const FShieldRailPassingRequest& Request, const FShieldRailTerrain& Terrain) const
{
	if (bM_IsHQLost)
	{
		FShieldRailTrackPlan Refused;
		Refused.Refusal = EShieldRailRefusal::NoRoute;
		return Refused;
	}
	FShieldRailTerrain WithPlatforms = GetTerrainWithPlatforms(Terrain);
	for (const FShieldRailPlatform& Platform : M_Platforms)
	{
		WithPlatforms.BlockedAreas.Add(Platform.Region.GetOutline());
	}
	return ShieldRailPassing::Plan(M_Network, Request, WithPlatforms);
}

bool FShieldRailBaseState::CommitTrack(const FShieldRailTrackPlan& TrackPlan, const int32 PlanRevision)
{
	if (not TrackPlan.GetIsAllowed() || PlanRevision != M_Revision)
	{
		return false;
	}
	SetNetwork(TrackPlan.Network);
	return true;
}

void FShieldRailBaseState::SetNetwork(const FShieldRailNetwork& Network)
{
	M_Network = Network;
	++M_Revision;
	++M_TravelRevision;
	M_TrackQueue.RemoveAll([this](const int32 TrackId) { return M_Network.FindTrack(TrackId) == nullptr; });
	for (const FShieldRailTrack& Track : M_Network.GetTracks())
	{
		if (not Track.bIsBuilt)
		{
			M_TrackQueue.AddUnique(Track.Id);
		}
	}
	// It is long, and the base needs its own track first.
	M_TrackQueue.StableSort([this](const int32 Left, const int32 Right)
	{
		const auto GetIsSupply = [this](const int32 TrackId)
		{
			return M_Network.FindTrack(TrackId)->Source == EShieldRailTrackSource::Supply;
		};
		return not GetIsSupply(Left) && GetIsSupply(Right);
	});
	for (auto It = M_Damage.CreateIterator(); It; ++It)
	{
		const FShieldRailTrack* Track = M_Network.FindTrack(It.Key().TrackId);
		if (Track == nullptr || It.Key().SectionIndex >= Track->GetSectionCount())
		{
			It.RemoveCurrent();
		}
	}
}

bool FShieldRailBaseState::LayTrack(const double Metres)
{
	if (M_TrackQueue.IsEmpty())
	{
		M_LaidLength = 0.0;
		return false;
	}
	bool bHasLaid = false;
	M_LaidLength += Metres * ShieldRailBaseStatePrivate::CentimetresPerMetre;
	while (not M_TrackQueue.IsEmpty())
	{
		const FShieldRailTrack* Track = M_Network.FindTrack(M_TrackQueue[0]);
		const double Length = Track == nullptr ? 0.0 : Track->Length;
		if (M_LaidLength < Length)
		{
			break;
		}
		M_LaidLength -= Length;
		M_Network.SetTrackBuilt(M_TrackQueue[0], true);
		M_TrackQueue.RemoveAt(0);
		bHasLaid = true;
	}
	return bHasLaid;
}

FShieldRailChanges FShieldRailBaseState::Advance(const double Seconds, const UShieldRailSettings& Settings)
{
	FShieldRailChanges Changes;
	Changes.bHasLaidTrack = LayTrack(Seconds * Settings.TrackMetresPerSecond);
	for (auto It = M_Damage.CreateIterator(); It; ++It)
	{
		FSectionDamage& Damage = It.Value();
		const FShieldRailSectionId Section = It.Key();
		Damage.SecondsSinceHit += Seconds;
		if (not GetIsCut(Section))
		{
			if (Damage.SecondsSinceHit >= Settings.ForgetDamageSeconds)
			{
				It.RemoveCurrent();
			}
			continue;
		}
		if (Damage.RepairSecondsLeft < 0.0)
		{
			continue;
		}
		Damage.RepairSecondsLeft -= Seconds;
		if (Damage.RepairSecondsLeft <= 0.0)
		{
			M_Network.SetSectionCut(Section.TrackId, Section.SectionIndex, false);
			Changes.Repaired.Add(Section);
			It.RemoveCurrent();
		}
	}
	M_TravelRevision += Changes.GetHasAny() ? 1 : 0;
	return Changes;
}

FShieldRailChanges FShieldRailBaseState::ApplyBlast(const FShieldRailBlast& Blast, const UShieldRailSettings& Settings)
{
	FShieldRailChanges Changes;
	if (Blast.Damage < Settings.SmallestBlastDamage || Blast.Radius <= 0.0)
	{
		return Changes;
	}
	for (const FShieldRailTrack& Track : M_Network.GetTracks())
	{
		if (Track.bIsBuilt)
		{
			HitTrack(Track, Blast, Settings, Changes.Cut);
		}
	}
	for (const FShieldRailSectionId& Section : Changes.Cut)
	{
		M_Network.SetSectionCut(Section.TrackId, Section.SectionIndex, true);
	}
	M_TravelRevision += Changes.GetHasAny() ? 1 : 0;
	return Changes;
}

void FShieldRailBaseState::HitTrack(
	const FShieldRailTrack& Track, const FShieldRailBlast& Blast, const UShieldRailSettings& Settings,
	TArray<FShieldRailSectionId>& OutCut)
{
	// One blast hits one section of a track: the nearest.
	double Nearest = Blast.Radius + ShieldRailKit::BedHalfWidthAtGround;
	double TrackDistance = -1.0;
	for (const FShieldRailStretch& Stretch : M_Network.GetStretches())
	{
		if (Stretch.TrackId != Track.Id)
		{
			continue;
		}
		double Gap = 0.0;
		const double Distance = Stretch.Curve.GetNearestDistance(Blast.Location, Gap);
		if (Gap < Nearest)
		{
			Nearest = Gap;
			TrackDistance = Stretch.TrackStart + Distance;
		}
	}
	if (TrackDistance < 0.0)
	{
		return;
	}
	const FShieldRailSectionId Section{Track.Id, M_Network.GetSectionAt(Track.Id, TrackDistance)};
	const double GapToBed = FMath::Max(0.0, Nearest - ShieldRailKit::BedHalfWidthAtGround);
	FSectionDamage& Damage = M_Damage.FindOrAdd(Section);
	Damage.Damage += Blast.Damage * (1.0 - GapToBed / Blast.Radius);
	Damage.SecondsSinceHit = 0.0;
	if (GetIsCut(Section))
	{
		// A hit on a section that is being repaired breaks the work off.
		Damage.RepairSecondsLeft = -1.0;
	}
	else if (Damage.Damage >= Settings.SectionHealth)
	{
		OutCut.Add(Section);
	}
}

bool FShieldRailBaseState::GetIsCut(const FShieldRailSectionId& Section) const
{
	const FShieldRailTrack* Track = M_Network.FindTrack(Section.TrackId);
	return Track != nullptr && Track->CutSections.Contains(Section.SectionIndex);
}

FVector FShieldRailBaseState::GetSectionLocation(const FShieldRailSectionId& Section) const
{
	const FShieldRailTrack* Track = M_Network.FindTrack(Section.TrackId);
	if (Track == nullptr)
	{
		return FVector::ZeroVector;
	}
	const double Distance = (Section.SectionIndex + 0.5) * Track->GetSectionLength();
	const FShieldRailStretch* Stretch = M_Network.FindStretchOnTrack(Track->Id, Distance);
	return Stretch == nullptr ? FVector::ZeroVector : Stretch->Curve.GetLocation(Distance - Stretch->TrackStart);
}

TArray<FShieldRailCut> FShieldRailBaseState::GetCuts() const
{
	TArray<FShieldRailCut> Cuts;
	for (const FShieldRailTrack& Track : M_Network.GetTracks())
	{
		for (const int32 SectionIndex : Track.CutSections)
		{
			FShieldRailCut Cut;
			Cut.Section = {Track.Id, SectionIndex};
			Cut.Location = GetSectionLocation(Cut.Section);
			if (const FSectionDamage* Damage = M_Damage.Find(Cut.Section))
			{
				Cut.SecondsSinceHit = Damage->SecondsSinceHit;
				Cut.bIsBeingRepaired = Damage->RepairSecondsLeft >= 0.0;
			}
			Cuts.Add(Cut);
		}
	}
	return Cuts;
}

bool FShieldRailBaseState::StartRepair(const FShieldRailSectionId& Section, const UShieldRailSettings& Settings)
{
	if (bM_IsHQLost || not GetIsCut(Section))
	{
		return false;
	}
	const FSectionDamage* Known = M_Damage.Find(Section);
	const bool bIsUnderFire = Known != nullptr && Known->SecondsSinceHit < Settings.RepairAfterHitSeconds;
	const bool bIsBeingRepaired = Known != nullptr && Known->RepairSecondsLeft >= 0.0;
	if (bIsUnderFire || bIsBeingRepaired)
	{
		return false;
	}
	FSectionDamage& Damage = M_Damage.FindOrAdd(Section);
	Damage.RepairSecondsLeft = Settings.RepairSeconds;
	return true;
}

TOptional<FShieldRailSectionId> FShieldRailBaseState::FindCutNear(const FVector2D& Point, const double Reach) const
{
	TOptional<FShieldRailSectionId> Nearest;
	if (bM_IsHQLost)
	{
		return Nearest;
	}
	double NearestDistance = Reach;
	for (const FShieldRailCut& Cut : GetCuts())
	{
		const double Distance = FVector2D::Distance(FVector2D(Cut.Location), Point);
		if (Distance <= NearestDistance)
		{
			NearestDistance = Distance;
			Nearest = Cut.Section;
		}
	}
	return Nearest;
}

TArray<FShieldRailSectionId> FShieldRailBaseState::GetCutsOnRouteToHQ(const int32 RegionId) const
{
	TArray<FShieldRailSectionId> Needed;
	if (bM_IsHQLost || M_Network.GetIsRegionLinkedToHQ(RegionId))
	{
		return Needed;
	}
	FShieldRailNetwork Repaired = M_Network;
	for (const FShieldRailCut& Cut : GetCuts())
	{
		Repaired.SetSectionCut(Cut.Section.TrackId, Cut.Section.SectionIndex, false);
		Needed.Add(Cut.Section);
	}
	if (not Repaired.GetIsRegionLinkedToHQ(RegionId))
	{
		return {};
	}
	// Leave out every repair that the route does not need; what is left cannot be made smaller.
	for (int32 Index = Needed.Num() - 1; Index >= 0; --Index)
	{
		Repaired.SetSectionCut(Needed[Index].TrackId, Needed[Index].SectionIndex, true);
		if (Repaired.GetIsRegionLinkedToHQ(RegionId))
		{
			Needed.RemoveAt(Index);
			continue;
		}
		Repaired.SetSectionCut(Needed[Index].TrackId, Needed[Index].SectionIndex, false);
	}
	return Needed;
}

bool FShieldRailBaseState::GetHasCutAtRegion(const int32 RegionId) const
{
	const FShieldRailAnchor* Anchor = M_Network.GetAnchors().FindByPredicate([RegionId](const FShieldRailAnchor& Candidate)
	{
		return Candidate.RegionId == RegionId;
	});
	return Anchor != nullptr && M_Network.GetStretches().ContainsByPredicate([&](const FShieldRailStretch& Stretch)
	{
		return (Anchor->NodeIds.Contains(Stretch.StartNodeId) || Anchor->NodeIds.Contains(Stretch.EndNodeId)) &&
			not M_Network.GetCutsOnStretch(Stretch).IsEmpty();
	});
}

bool FShieldRailBaseState::GetHasSupply(const int32 RegionId, const UShieldRailSettings& Settings) const
{
	const FShieldRailPlatform* Platform = FindPlatform(RegionId);
	if (Platform == nullptr || Platform->Region.bIsHQ || Settings.OutageRule == EShieldRailOutageRule::Never)
	{
		return true;
	}
	return not bM_IsHQLost && M_Network.GetIsRegionLinkedToHQ(RegionId) &&
		(Settings.OutageRule == EShieldRailOutageRule::NoRouteToHQ || not GetHasCutAtRegion(RegionId));
}

double FShieldRailBaseState::GetBuiltTrackLength() const
{
	TArray<int32> BuiltTracks;
	for (const FShieldRailTrack& Track : M_Network.GetTracks())
	{
		// No car of the base drives on the supply line.
		if (Track.bIsBuilt && Track.Source != EShieldRailTrackSource::Supply)
		{
			BuiltTracks.Add(Track.Id);
		}
	}
	return ShieldRailBaseStatePrivate::GetTrackLength(M_Network, BuiltTracks);
}

bool FShieldRailBaseState::GetIsReserved(const FShieldRailObstacle& Area, const double Clearance) const
{
	const bool bIsOnPlatform = M_Platforms.ContainsByPredicate([&Area, Clearance](const FShieldRailPlatform& Platform)
	{
		return Area.GetDoesOverlap(Platform.Region.GetOutline(), Clearance);
	});
	if (bIsOnPlatform)
	{
		return true;
	}
	const double TrackClearance = ShieldRailKit::BedHalfWidthAtGround + Clearance;
	return M_Network.GetStretches().ContainsByPredicate([&Area, TrackClearance](const FShieldRailStretch& Stretch)
	{
		return ShieldRailBaseStatePrivate::GetIsOnTrack(Area, Stretch.Curve, TrackClearance);
	});
}

void FShieldRailBaseState::Restore(TArray<FShieldRailPlatform> Platforms, FShieldRailNetwork Network)
{
	M_Platforms = MoveTemp(Platforms);
	M_Damage.Reset();
	M_TrackQueue.Reset();
	M_Network = MoveTemp(Network);
	++M_Revision;
	++M_TravelRevision;
}
