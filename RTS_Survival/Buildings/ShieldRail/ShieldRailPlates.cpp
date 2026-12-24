// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailPlates.h"

#include "ShieldRailLoopOutline.h"

namespace ShieldRailPlatesPrivate
{
	// How much further a plate moves to line up with its neighbour.
	constexpr double AlignPull = 150.0;
	constexpr double SameCost = 0.01;

	/** @brief A place against a side of a plate. */
	struct FCandidate
	{
		FShieldRailRegion Region;
		int32 NeighbourId = INDEX_NONE;
		double Cost = 0.0;
	};

	bool GetHoldsRegion(const TArray<FShieldRailRegion>& Group, const int32 RegionId)
	{
		return Group.ContainsByPredicate([RegionId](const FShieldRailRegion& Region) { return Region.Id == RegionId; });
	}

	/** @return Whether a region belongs to the base round the HQ. */
	bool GetIsInBase(const TArray<FShieldRailRegion>& Regions, const int32 RegionId)
	{
		return ShieldRailLoopOutline::GetTouchingGroups(Regions).ContainsByPredicate(
			[RegionId](const TArray<FShieldRailRegion>& Group)
			{
				return GetHoldsRegion(Group, RegionId) &&
					Group.ContainsByPredicate([](const FShieldRailRegion& Region) { return Region.bIsHQ; });
			});
	}

	void AddCandidatesOnSide(
		const FShieldRailRegion& Held, const FShieldRailRegion& Neighbour, const int32 SideIndex,
		TArray<FCandidate>& OutCandidates)
	{
		const int32 QuarterTurns = FMath::RoundToInt32((Held.YawDegrees - Neighbour.YawDegrees) / 90.0);
		// The held plate's size along the neighbour's axes.
		const FVector2D Half =
			QuarterTurns % 2 == 0 ? Held.HalfExtent : FVector2D(Held.HalfExtent.Y, Held.HalfExtent.X);
		const int32 Axis = SideIndex % 2;
		const double SideYaw = FMath::DegreesToRadians(Neighbour.YawDegrees) + SideIndex * UE_DOUBLE_HALF_PI;
		const FVector2D Outward = ShieldRailMath::GetDirection(SideYaw);
		const FVector2D Along = ShieldRailMath::GetRight(SideYaw);
		const double OwnHalf = Half[1 - Axis];
		const double NeighbourHalf = Neighbour.HalfExtent[1 - Axis];
		const double SharedEdge = FMath::Min3(ShieldRailPlates::SmallestSharedEdge, OwnHalf * 2.0, NeighbourHalf * 2.0);
		const double LargestSlide = OwnHalf + NeighbourHalf - SharedEdge;
		const double HeldSlide = FMath::Clamp(
			FVector2D::DotProduct(Held.Centre - Neighbour.Centre, Along), -LargestSlide, LargestSlide);
		const double AlignedSlide = NeighbourHalf - OwnHalf;
		const double Slides[] = {HeldSlide, 0.0, AlignedSlide, -AlignedSlide};
		for (int32 SlideIndex = 0; SlideIndex < UE_ARRAY_COUNT(Slides); ++SlideIndex)
		{
			FCandidate Candidate;
			Candidate.Region = Held;
			Candidate.Region.YawDegrees = Neighbour.YawDegrees + QuarterTurns * 90.0;
			Candidate.Region.Centre =
				Neighbour.Centre + Outward * (Neighbour.HalfExtent[Axis] + Half[Axis]) + Along * Slides[SlideIndex];
			Candidate.NeighbourId = Neighbour.Id;
			const double Moved = FVector2D::Distance(Candidate.Region.Centre, Held.Centre);
			Candidate.Cost = Moved - (SlideIndex == 0 ? 0.0 : AlignPull);
			if (Moved <= ShieldRailPlates::SnapDistance)
			{
				OutCandidates.Add(Candidate);
			}
		}
	}

	bool GetCoversTrack(const FShieldRailObstacle& Plate, const FShieldRailNetwork& Network)
	{
		constexpr double Step = 200.0;
		return Network.GetStretches().ContainsByPredicate([&Plate](const FShieldRailStretch& Stretch)
		{
			const double Length = Stretch.Curve.GetLength();
			const int32 StepCount = FMath::Max(1, FMath::CeilToInt32(Length / Step));
			for (int32 StepIndex = 0; StepIndex <= StepCount; ++StepIndex)
			{
				if (Plate.GetIsWithin(
					Stretch.Curve.GetPoint(Length * StepIndex / StepCount), ShieldRailKit::BedHalfWidthAtGround))
				{
					return true;
				}
			}
			return false;
		});
	}

	EShieldRailRefusal CheckCandidate(
		const FShieldRailRegion& Plate, const TArray<FShieldRailRegion>& Regions, const FShieldRailTerrain& Terrain,
		const FShieldRailNetwork& Network)
	{
		constexpr double Clearance = 1.0;
		TArray<FShieldRailRegion> WithPlate = Regions;
		WithPlate.Add(Plate);
		const bool bIsTooLarge = ShieldRailLoopOutline::GetPlateGroups(WithPlate).ContainsByPredicate(
			[&Plate](const TArray<FShieldRailRegion>& Group)
			{
				return Group.Num() > ShieldRailPlates::LargestPlateCount && GetHoldsRegion(Group, Plate.Id);
			});
		if (bIsTooLarge)
		{
			return EShieldRailRefusal::IslandFull;
		}
		const FShieldRailObstacle Outline = Plate.GetOutline();
		const bool bIsOnPlate = Regions.ContainsByPredicate([&Plate, &Outline](const FShieldRailRegion& Region)
		{
			return not ShieldRailLoopOutline::GetDoPlatesTouch(Region, Plate) &&
				Outline.GetDoesOverlap(Region.GetOutline(), Clearance);
		});
		const bool bIsOnBlockedGround = Terrain.BlockedAreas.ContainsByPredicate([&Outline](const FShieldRailObstacle& Area)
		{
			return Outline.GetDoesOverlap(Area, Clearance);
		});
		// Between the island and the base it would join both, and the loop would have to go round the island.
		if (bIsOnPlate || bIsOnBlockedGround || GetIsInBase(WithPlate, Plate.Id))
		{
			return EShieldRailRefusal::Blocked;
		}
		return GetCoversTrack(Outline, Network) ? EShieldRailRefusal::TooCloseToTrack : EShieldRailRefusal::None;
	}
}

FShieldRailPlateSnap ShieldRailPlates::SnapPlate(
	const FShieldRailRegion& Held, const TArray<FShieldRailRegion>& Regions, const FShieldRailTerrain& Terrain,
	const FShieldRailNetwork& Network)
{
	using namespace ShieldRailPlatesPrivate;
	TArray<FShieldRailRegion> Sorted = Regions;
	Sorted.Sort([](const FShieldRailRegion& Left, const FShieldRailRegion& Right) { return Left.Id < Right.Id; });
	TArray<FCandidate> Candidates;
	for (const FShieldRailRegion& Region : Sorted)
	{
		if (GetIsInBase(Sorted, Region.Id))
		{
			continue;
		}
		for (int32 SideIndex = 0; SideIndex < 4; ++SideIndex)
		{
			AddCandidatesOnSide(Held, Region, SideIndex, Candidates);
		}
	}
	Candidates.StableSort([](const FCandidate& Left, const FCandidate& Right)
	{
		return Left.Cost < Right.Cost - SameCost;
	});
	FShieldRailPlateSnap Snap;
	Snap.Region = Held;
	for (const FCandidate& Candidate : Candidates)
	{
		const EShieldRailRefusal Refusal = CheckCandidate(Candidate.Region, Sorted, Terrain, Network);
		if (Refusal == EShieldRailRefusal::None)
		{
			Snap.bIsSnapped = true;
			Snap.Region = Candidate.Region;
			Snap.NeighbourId = Candidate.NeighbourId;
			Snap.Refusal = EShieldRailRefusal::None;
			return Snap;
		}
		// The nearest place says best why.
		Snap.Refusal = Snap.Refusal == EShieldRailRefusal::None ? Refusal : Snap.Refusal;
	}
	return Snap;
}
