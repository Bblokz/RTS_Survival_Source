// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "NavAreas/NavAreaMeta.h"
#include "NavArea_RTSVehicleBlocked.generated.h"

/**
 * @brief Area of a building, expansion or field defence footprint (URTSVehicleNavFootprintComponent). It resolves per
 * navmesh: true NavArea_Null on the vehicle navmeshes, which no query filter can open and no later cost modifier
 * (a parked tank's AroundTanksObstacle) can overwrite, and the engine's NavArea_Obstacle cost on the infantry navmesh,
 * so infantry trained inside a building still walk out of it.
 */
UCLASS()
class RTS_SURVIVAL_API UNavArea_RTSVehicleBlocked : public UNavAreaMeta
{
	GENERATED_BODY()

public:
	UNavArea_RTSVehicleBlocked(const FObjectInitializer& ObjectInitializer);

	virtual TSubclassOf<UNavAreaBase> PickAreaClassForAgent(const AActor& Actor,
	                                                        const FNavAgentProperties& NavAgent) const override;

	/** @return True for a navmesh built for vehicles (wider than the infantry agent). */
	static bool GetIsVehicleNavAgent(const FNavAgentProperties& NavAgent);
};
