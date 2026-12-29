// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/StaticMeshComponent.h"

#include "RuinWalkMeshComponent.generated.h"

/**
 * @brief Floors and smooth ramps inside a ruin that only infantry walks on. Never drawn: the ruin's own meshes show the steps.
 * Only the infantry navmesh is built over it, so no vehicle ever plans a path up here, and hulls, shells and the ground traces
 * of vehicles pass through it. UClimbableRuinComponent switches it off when that part of the ruin falls.
 */
UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class URuinWalkMeshComponent : public UStaticMeshComponent
{
	GENERATED_BODY()

public:
	URuinWalkMeshComponent(const FObjectInitializer& ObjectInitializer);

	virtual void GetNavigationData(FNavigationRelevantData& Data) const override;

	/** @return Whether this navmesh is the infantry's: narrower than the narrowest vehicle's. */
	static bool GetIsInfantryNavigation(const FNavDataConfig* NavConfig);

protected:
	virtual void OnRegister() override;

private:
	void SetUpWalkCollision();
};
