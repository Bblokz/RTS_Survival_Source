// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Behaviours/Behaviour.h"
#include "BehRailDrumSwap.generated.h"

/**
 * @brief On the vehicle while its crane handles a drum. The ability adds it, which starts the swap; the drum stock of
 * the vehicle takes it off again. Texts and icon come from the Blueprint child.
 */
UCLASS(Blueprintable)
class RTS_SURVIVAL_API UBehRailDrumSwap : public UBehaviour
{
	GENERATED_BODY()

public:
	UBehRailDrumSwap();

	virtual void OnAdded(AActor* BehaviourOwner) override;
};
