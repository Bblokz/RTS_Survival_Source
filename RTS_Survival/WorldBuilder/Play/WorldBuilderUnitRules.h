// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderMission.h"

/** Which units the players may train on a map. */
namespace WorldBuilderUnitRules
{
	/** @return The kind of a unit; unset for what a map never blocks, like trucks, harvesters and buildings. */
	TOptional<EWorldBuilderUnitKind> GetKind(const FTrainingOption& Unit);
	/** @return Every training option of the game that the rules leave open. */
	TArray<FTrainingOption> ListAllowed(const FWorldBuilderPlayerRules& Rules);
}
