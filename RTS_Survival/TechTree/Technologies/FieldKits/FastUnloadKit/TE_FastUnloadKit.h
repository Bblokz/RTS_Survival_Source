// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/TechTree/Technologies/TechnologyEffect/TechnologyEffect.h"
#include "TE_FastUnloadKit.generated.h"

class ANomadicVehicle;

/**
 * @brief Field modification kit sold at the HQ's Harvester Hub: the HQ's loop crane, the refinery's knuckle-boom crane
 * and the metal depot's bucket elevator unload harvesters faster for the rest of the mission.
 * Sets the speed on each building's UResourceDropOff, which its unload station reads every tick, so trucks still
 * packed get it when they deploy and a redeploy keeps it.
 */
UCLASS()
class RTS_SURVIVAL_API UTE_FastUnloadKit : public UTechnologyEffect
{
	GENERATED_BODY()

public:
	UTE_FastUnloadKit();

protected:
	virtual void ApplyOnNomadic_Internal(ANomadicVehicle* Nomadic) override;

private:
	// How much faster every unload rig runs: 1.33 = an unload takes 1/1.33 of the time (owner's pick, 2026-12-03).
	UPROPERTY(EditDefaultsOnly, Category = "Technology|Field Kit")
	float M_UnloadSpeedMultiplier;
};
