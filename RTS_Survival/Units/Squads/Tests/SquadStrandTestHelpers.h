// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "CoreMinimal.h"

class AActor;
class ASquadController;
class ASquadUnit;
class UWorld;

/** @brief Puts soldiers where they find no path, for the tests of what happens then. */
namespace SquadStrandTestHelpers
{
	/**
	 * @brief Sets soldiers on a block so high that the navmesh below it is out of their reach.
	 * @param World Game world.
	 * @param Soldiers Who goes up there.
	 * @param Ground Where the block stands.
	 * @param HeightCm From 500 a soldier no longer finds the navmesh from up there.
	 * @return The block; the test destroys it.
	 */
	AActor* StrandOnBlock(UWorld& World, const TArray<ASquadUnit*>& Soldiers, const FVector& Ground, double HeightCm = 500.0);

	/** @brief Walls around the top of the block, so that nobody walks off it. They go with the block. */
	void WallIn(AActor& Block);

	TArray<ASquadUnit*> GetLivingSoldiers(const ASquadController& Squad);
}

#endif
