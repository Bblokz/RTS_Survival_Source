// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Behaviours/Behaviour.h"
#include "PurpleDeathExposureBehaviour.generated.h"

/**
 * @brief Shows the player that a unit is being eaten by the growth. The damage itself comes from
 * UPurpleDeathGrowthSubsystem, because soldiers of one squad stand in and out of the growth separately.
 */
UCLASS()
class UPurpleDeathExposureBehaviour : public UBehaviour
{
	GENERATED_BODY()

public:
	UPurpleDeathExposureBehaviour();

	/** @brief Shows the effect on a unit or keeps it alive; an existing one is not made again. */
	static void Show(AActor* Unit);
};
