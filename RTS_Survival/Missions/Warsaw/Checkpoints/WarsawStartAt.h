// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "WarsawStartAt.generated.h"

/**
 * @brief Drop one on Ger_Warschau and pick a checkpoint: Play then starts there. It is editor-only, so a packaged game
 * never sees it. Set Checkpoint to None (or delete the actor) for a normal start.
 */
UCLASS(HideCategories = (Rendering, Collision, Input, HLOD, Physics, LOD, Cooking, Replication))
class RTS_SURVIVAL_API AWarsawStartAt : public AActor
{
	GENERATED_BODY()

public:
	AWarsawStartAt();

	UPROPERTY(EditAnywhere, Category = "Warsaw", meta = (GetOptions = "GetCheckpointNames"))
	FName Checkpoint;

	UFUNCTION()
	TArray<FName> GetCheckpointNames() const;
};
