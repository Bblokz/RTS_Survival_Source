// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "RTSVehicleNavFootprintSubsystem.generated.h"

class UTrackPathFollowingComponent;

/**
 * @brief Tank paths ignore navmesh invalidation (their own moving modifiers would make them repath all the time), so a
 * building that deploys on a route would be driven through. URTSVehicleNavFootprintComponent reports each new footprint
 * here; once the tiles had time to rebuild, vehicles whose remaining path crosses it plan again.
 */
UCLASS()
class RTS_SURVIVAL_API URTSVehicleNavFootprintSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	/**
	 * @brief Schedules the repath of vehicles whose path crosses the changed area (twice: tiles rebuild asynchronously).
	 * @param ChangedBounds World bounds of the footprint that changed.
	 */
	void OnFootprintChanged(const FBox& ChangedBounds);

	/** @return How many repaths this subsystem asked for; map tests read it. */
	int32 GetRepathRequestCount() const { return M_RepathRequestCount; }

private:
	int32 M_RepathRequestCount = 0;

	void RepathVehiclesCrossing(const FBox& ChangedBounds);
	static bool GetDoesRemainingPathCross(const UTrackPathFollowingComponent& PathFollowing, const FBox& Area);
};
