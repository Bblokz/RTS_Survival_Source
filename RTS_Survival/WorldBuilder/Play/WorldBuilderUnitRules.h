// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderMission.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatement.h"

/** Which units the players may train on a map. */
namespace WorldBuilderUnitRules
{
	/** @return The kind of a unit; unset for what a map never blocks, like trucks, harvesters and buildings. */
	TOptional<EWorldBuilderUnitKind> GetKind(const FTrainingOption& Unit);
	/** @return What a building of the triggers is in the game; all of them are German. */
	ENomadicSubtype GetGameBuilding(EWorldBuilderBuilding Building);
	/** @return Every training option of the game that the rules leave open. */
	TArray<FTrainingOption> ListAllowed(const FWorldBuilderPlayerRules& Rules);
	/**
	 * @brief Paratroopers are made hidden on the ground below their plane, and jump some seconds later.
	 * @return Whether a unit lives and stands on the map; of a squad with parachutes the first soldier must be down.
	 */
	bool GetIsOnMap(AActor* Unit);
}
