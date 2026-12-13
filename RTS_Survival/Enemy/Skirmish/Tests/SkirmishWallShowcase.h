#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS
class FJsonObject;
struct FSkirmishWallRingState;
struct FSkirmishWallStats;
struct FSkirmishShowcaseShot;

/**
 * @brief The wall ring part of the base showcase (-SkirmishShowcaseWalls): a JSON of every piece as planned and as it
 * stands in the world (actor and mesh transforms to the millimetre), for the alignment check in
 * Tools/SkirmishAI/Walls/check_wall_ring.py, and close pictures of the corners, the gates and the joints; for the base
 * ring, the keep around the HQ and the annexes alike.
 */
namespace SkirmishWallShowcase
{
	/** @return The ring and its pieces. */
	TSharedPtr<FJsonObject> MakeWallJson(const FSkirmishWallRingState& Walls);

	/** @brief Adds the wall component's counters. */
	void AddStatsJson(const FSkirmishWallStats& Stats, FJsonObject& OutJson);

	/**
	 * @brief Queues the pictures of one of an AI player's rings.
	 * @param Walls The ring.
	 * @param Player The player.
	 * @param FilePrefix Path and checkpoint prefix of the files.
	 * @param ViewPrefix Start of the view names (wall, wall_keep); the annotation sheets group views starting wall_.
	 * @param OutShots Receives the shots.
	 * @param bDetailShots Also the corners, a joint and the walkway; without, the top and the gates (annexes).
	 */
	void AddWallShots(const FSkirmishWallRingState& Walls, int32 Player, const FString& FilePrefix, const FString& ViewPrefix,
	                  TArray<FSkirmishShowcaseShot>& OutShots, bool bDetailShots = true);

	/** @brief Queues one straight-down picture that takes in all the player's rings (view wall_overview). */
	void AddOverviewShot(const TArray<const FSkirmishWallRingState*>& Rings, int32 Player, const FString& FilePrefix,
	                     TArray<FSkirmishShowcaseShot>& OutShots);

	/** @return The ring side named by Word (front, left, back, right, or a number 0 to 3) for this ring. */
	int32 ResolveSide(const FSkirmishWallRingState& Walls, const FString& Word);
}
#endif
