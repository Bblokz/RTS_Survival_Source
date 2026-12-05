// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/TechTree/Technologies/TechnologyEffect/TechnologyEffect.h"
#include "TE_ElectricTurretDrive.generated.h"

class ATankMaster;

/**
 * @brief Field modification kit researched in the Light Forge's Radixite Reactor: radixite-fed electric traverse
 * motors make every turret of the eligible vehicles turn faster, for the current mission only.
 * The boost is a separate tank-level multiplier, so veterancy, stuns and low energy (which cache and restore the base
 * turret speed) never wipe it, and turrets registered or swapped after research inherit it.
 */
UCLASS()
class RTS_SURVIVAL_API UTE_ElectricTurretDrive : public UTechnologyEffect
{
	GENERATED_BODY()

public:
	UTE_ElectricTurretDrive();

protected:
	virtual void ApplyOnTank_Internal(ATankMaster* Tank) override;

	// Multiplies the turret traverse speed of every eligible vehicle; 1.33 = +33 % (owner, 2026-12-03).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Field Kit", meta = (ClampMin = "1.0"))
	float TraverseMultiplier = 1.33f;
};
