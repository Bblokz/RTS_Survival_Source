#include "SkirmishTrenchSpots.h"

void SkirmishTrenchSpots::SortGunsFirst(TArray<FSkirmishTrenchSpot>& InOutSpots, const FVector& SquadLocation)
{
	InOutSpots.Sort([&SquadLocation](const FSkirmishTrenchSpot& First, const FSkirmishTrenchSpot& Second)
	{
		if (First.bIsFreeEmplacement != Second.bIsFreeEmplacement)
		{
			return First.bIsFreeEmplacement;
		}
		return FVector::DistSquared2D(First.Point.Location, SquadLocation)
			< FVector::DistSquared2D(Second.Point.Location, SquadLocation);
	});
}

TArray<int32> SkirmishTrenchSpots::AssignSpotsToSoldiers(const TArray<FSkirmishTrenchSpot>& SortedSpots,
	const TArray<float>& SoldierRanges, const FVector& ThreatLocation)
{
	// Indices into SortedSpots still free, in the order they are offered.
	TArray<int32> FreeSpots;
	for (int32 SpotIndex = 0; SpotIndex < SortedSpots.Num(); ++SpotIndex)
	{
		FreeSpots.Add(SpotIndex);
	}
	TArray<int32> Assignment;
	Assignment.Init(INDEX_NONE, SoldierRanges.Num());
	bool bHasAnchor = false;
	FVector Anchor = FVector::ZeroVector;
	for (int32 SoldierIndex = 0; SoldierIndex < SoldierRanges.Num(); ++SoldierIndex)
	{
		const double RangeSquared = FMath::Square(static_cast<double>(SoldierRanges[SoldierIndex]));
		const int32 FreeIndex = FreeSpots.IndexOfByPredicate([&](const int32 SpotIndex)
		{
			const FRTSCoverPoint& Point = SortedSpots[SpotIndex].Point;
			const bool bInRange = FVector::DistSquared2D(Point.GetHoldLocation(), ThreatLocation) <= RangeSquared;
			return bInRange && (not bHasAnchor
				|| FVector::DistSquared2D(Point.Location, Anchor) <= FMath::Square(MaximumSpreadAlongTrench));
		});
		if (FreeIndex == INDEX_NONE)
		{
			continue;
		}
		const int32 SpotIndex = FreeSpots[FreeIndex];
		FreeSpots.RemoveAt(FreeIndex);
		Assignment[SoldierIndex] = SpotIndex;
		if (bHasAnchor)
		{
			continue;
		}
		bHasAnchor = true;
		Anchor = SortedSpots[SpotIndex].Point.Location;
		// The rest of the squad fills the stretch around the first spot.
		FreeSpots.Sort([&SortedSpots, &Anchor](const int32 First, const int32 Second)
		{
			return FVector::DistSquared2D(SortedSpots[First].Point.Location, Anchor)
				< FVector::DistSquared2D(SortedSpots[Second].Point.Location, Anchor);
		});
	}
	return Assignment;
}
