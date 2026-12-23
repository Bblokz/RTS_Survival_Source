// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "RTSVehicleNavFootprintSubsystem.generated.h"

class UPathFollowingComponent;

/**
 * @brief Tank paths ignore navmesh invalidation (their own moving modifiers would make them repath all the time), so a
 * building that deploys on a route would be driven through. URTSVehicleNavFootprintComponent reports each new footprint
 * here; once the tiles had time to rebuild, vehicles whose remaining path crosses it plan again.
 */
UCLASS()
class URTSVehicleNavFootprintSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	/**
	 * @brief Schedules the repath of vehicles whose path crosses the changed area (twice: tiles rebuild asynchronously).
	 * @param ChangedBounds World bounds of the footprint that changed.
	 */
	void OnFootprintChanged(const FBox& ChangedBounds);

	/**
	 * @brief A way over a ditch is gone: squads whose soldiers still have to cross it start their order again once the
	 * tiles are rebuilt. Squad paths are private copies that nothing else renews.
	 * @param ChangedBounds World bounds of the crossing.
	 */
	void OnInfantryCrossingClosed(const FBox& ChangedBounds);

	/** @return How many repaths this subsystem asked for; map tests read it. */
	int32 GetRepathRequestCount() const { return M_RepathRequestCount; }

private:
	int32 M_RepathRequestCount = 0;

	void RepathVehiclesCrossing(const FBox& ChangedBounds);
	void RepathSquadsCrossing(const FBox& ChangedBounds) const;
	static FBox MakeFlatArea(const FBox& ChangedBounds, float Margin);
	static bool GetDoesRemainingPathCross(const UPathFollowingComponent& PathFollowing, const FBox& Area);
};
