// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Game/RTSGameInstance/WorldMissionContext/WorldMissionEnteringDivision.h"

/** Pure rules of how an entering division fared; the director feeds them, the automation tests check them. */
namespace MissionDivisionOutcomeRules
{
	/**
	 * @brief Fate of one scheduled division when the mission reports its result. Nothing that cannot be proven dead is
	 * Destroyed: an untracked division (its spawner gone) survives, so the world map never removes it by mistake.
	 * @param bHasArrived The division's units spawned and were sent on (arrival status Arrived).
	 * @param SpawnedUnitCount Units that spawned for it.
	 * @param bIsTracked Its army spawner still exists and can count its living units.
	 * @param SurvivingUnitCount Units of it alive and hostile to the player now.
	 * @return NotEntered, Survived or Destroyed.
	 */
	inline EWorldMissionDivisionFate GetDivisionFate(const bool bHasArrived, const int32 SpawnedUnitCount,
	                                                 const bool bIsTracked, const int32 SurvivingUnitCount)
	{
		if (not bHasArrived || SpawnedUnitCount <= 0)
		{
			return EWorldMissionDivisionFate::NotEntered;
		}

		if (not bIsTracked || SurvivingUnitCount > 0)
		{
			return EWorldMissionDivisionFate::Survived;
		}

		return EWorldMissionDivisionFate::Destroyed;
	}
}
