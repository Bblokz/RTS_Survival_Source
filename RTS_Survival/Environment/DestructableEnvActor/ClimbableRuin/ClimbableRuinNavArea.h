// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "NavAreas/NavAreaMeta_SwitchByAgent.h"

#include "ClimbableRuinNavArea.generated.h"

/**
 * @brief The ground inside a climbable ruin, under its floors and round its stairs: plain ground for infantry, closed for light
 * and medium vehicles, and open to the heavy tanks that may break the ruin's walls (they bring stairs and floors down).
 */
UCLASS(Config=Engine)
class UNavAreaMeta_ClimbableRuinInterior : public UNavAreaMeta_SwitchByAgent
{
	GENERATED_BODY()

public:
	UNavAreaMeta_ClimbableRuinInterior(const FObjectInitializer& ObjectInitializer);
};
