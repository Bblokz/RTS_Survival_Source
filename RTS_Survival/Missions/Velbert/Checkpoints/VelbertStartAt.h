// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "VelbertStartAt.generated.h"

/**
 * @brief Drop one on Ger_Velbert and pick a checkpoint: Play then starts there. It is editor-only, so a packaged game
 * never sees it. Set Checkpoint to None (or delete the actor) for a normal start.
 */
UCLASS(HideCategories = (Rendering, Collision, Input, HLOD, Physics, LOD, Cooking, Replication))
class RTS_SURVIVAL_API AVelbertStartAt : public AActor
{
	GENERATED_BODY()

public:
	AVelbertStartAt();

	UPROPERTY(EditAnywhere, Category = "Velbert", meta = (GetOptions = "GetCheckpointNames"))
	FName Checkpoint;

	UFUNCTION()
	TArray<FName> GetCheckpointNames() const;
};
