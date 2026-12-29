// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "CollisionQueryParams.h"
#include "PurpleDeathField.h"

class AActor;
class UWorld;

/** @brief Reads the ground of the map for the growth: it creeps over rubble and low walls, not up a house front. */
class FPurpleDeathTerrainProbe final : public IPurpleDeathTerrain
{
public:
	void SetWorld(UWorld* World) { M_World = World; }
	// The growth's own bodies are no ground.
	void Ignore(const AActor& Actor) { M_QueryParams.AddIgnoredActor(&Actor); }
	const FCollisionQueryParams& GetQueryParams() const { return M_QueryParams; }

	virtual FPurpleDeathTerrainSample Sample(const FVector& From, const FVector2D& Location) override;

	/**
	 * @brief Height of the street around a shaft: under each catacomb entrance is a pit of 6 m.
	 * @param Location Centre of the shaft; its height is only the answer when no ground is found around it.
	 * @return Middle height on a ring at 9 m.
	 */
	float GetStreetLevel(const FVector& Location) const;
	// Height of the ground here, also under a roof or a bridge that starts higher than a house door.
	float GetGroundAt(const FVector& Location) const;

private:
	TWeakObjectPtr<UWorld> M_World;
	FCollisionQueryParams M_QueryParams = FCollisionQueryParams(SCENE_QUERY_STAT(PurpleDeathGround), false);
};
