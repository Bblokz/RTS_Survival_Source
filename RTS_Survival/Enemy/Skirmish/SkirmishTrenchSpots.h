#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Navigation/CoverFinder/CoverFinderTypes.h"

/** One spot of the side's own trench that faces the threat; the base defence sends a soldier there. */
struct FSkirmishTrenchSpot
{
	FRTSCoverPoint Point;
	// A trench gun's operator slot nobody holds: it is taken before any other spot.
	bool bIsFreeEmplacement = false;
};

/**
 * Which trench spots a defending squad takes: pure value logic, so USkirmishBaseDefenseComponent and the
 * RTS.Skirmish.TrenchSpots tests share it.
 */
namespace SkirmishTrenchSpots
{
	// The squad's soldiers take spots this close to the first one, so the squad holds one stretch of trench.
	constexpr double MaximumSpreadAlongTrench = 2500.0;

	/** Free trench guns first, then the spots nearest the squad. */
	void SortGunsFirst(TArray<FSkirmishTrenchSpot>& InOutSpots, const FVector& SquadLocation);

	/**
	 * @brief The first soldier who can fight from it takes the first spot; his squad mates take the free spots nearest
	 * to it, within the spread. A soldier only takes a spot whose hold location is within his weapon range of the threat.
	 * @param SortedSpots Spots in SortGunsFirst order.
	 * @param SoldierRanges Each soldier's weapon range.
	 * @param ThreatLocation Where the attacker is.
	 * @return Per soldier the index of his spot in SortedSpots, or INDEX_NONE when none suits him.
	 */
	TArray<int32> AssignSpotsToSoldiers(const TArray<FSkirmishTrenchSpot>& SortedSpots, const TArray<float>& SoldierRanges,
		const FVector& ThreatLocation);
}
