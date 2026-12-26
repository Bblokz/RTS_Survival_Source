// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Resources/ResourceDropOff/ResourceDropOff.h"

#include "ShieldRailIdleStock.generated.h"

/**
 * @brief Lets the cranes of an AI's rail HQ stand there without a storage: a crane station needs a drop-off, and a real one
 * would draw the AI's harvesters away from its refineries. No harvester finds this one and it counts for nobody.
 */
UCLASS()
class UShieldRailIdleStock : public UResourceDropOff
{
	GENERATED_BODY()

protected:
	virtual bool UsesEconomyStorage() const override { return false; }
};
