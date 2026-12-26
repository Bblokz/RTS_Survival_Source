// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
// First: the project headers below use engine types they do not include.
#include "RTS_Survival/Missions/Warsaw/WarsawEngine.h"
#include "RTS_Survival/Enemy/Convoy/ConvoyRouteActor/EnemyConvoyRoute.h"
#include "RTS_Survival/Missions/Warsaw/Rules/WarsawTypes.h"

#include "WarsawConvoyRoute.generated.h"

/** @brief The road of one grain convoy, spawned by UWarsawConvoysPart; its path comes from the layout asset. */
UCLASS(NotPlaceable)
class RTS_SURVIVAL_API AWarsawConvoyRoute : public AEnemyConvoyRoute
{
	GENERATED_BODY()

public:
	AWarsawConvoyRoute();

	/**
	 * @brief Call before FinishSpawning.
	 * @param Path World points, first = where the column forms, last = where it leaves the map.
	 * @param GuardTier Step of the convoy definition's guard, the same on every difficulty.
	 */
	void Prepare(EWarsawRoad InRoad, int32 InNumber, const TArray<FVector>& Path, int32 GuardTier, UConvoyDefinition* InDefinition);

	EWarsawRoad GetRoad() const { return M_Road; }
	int32 GetNumber() const { return M_Number; }

private:
	EWarsawRoad M_Road = EWarsawRoad::None;
	int32 M_Number = 0;
};
