// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "TimerManager.h"
#include "RTS_Survival/Environment/DestructableEnvActor/DestructableEnvActor.h"

#include "WarsawCitadelWall.generated.h"

class UStaticMeshComponent;

/**
 * @brief One piece of the Citadel's walls on Ger_Warschau. It takes shell holes, but it never falls and never lets units
 * through: at zero health it only stops taking damage and keeps the holes it has.
 * @note The Blueprint adds the mesh, one WallHoleDamage component and the NavBlock boxes; no graph is needed.
 */
UCLASS()
class AWarsawCitadelWall : public ADestructableEnvActor
{
	GENERATED_BODY()

public:
	AWarsawCitadelWall(const FObjectInitializer& ObjectInitializer);

	/**
	 * @brief The hole component puts the whole wall back when its owner dies; a wall that stays standing must not heal.
	 * @param Wall The owner of the hole components. Call from BeginPlay.
	 */
	static void KeepHolesAtZeroHealth(const ADestructableEnvActor& Wall);

protected:
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Citadel")
	TObjectPtr<USceneComponent> WallRoot;

	// The name is the default wall mesh of the hole component.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Citadel")
	TObjectPtr<UStaticMeshComponent> StaticMesh;
};
