// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RecoveryCrewComponent.h"
#include "RTS_Survival/TechTree/Technologies/TechnologyEffect/TechnologyEffect.h"
#include "TE_RecoveryCrewKit.generated.h"

class ANomadicVehicle;

/**
 * @brief Field modification kit sold at the Medium Tank Factory's Schürzen Rack: every Light Steel Forge and Medium
 * Tank Factory of the player keeps a 3-man Scavenger repair crew outside for the rest of the mission. The crew cannot
 * die and repairs damaged vehicles near the factory; selecting the factory shows its repair range.
 * Adds a URecoveryCrewComponent to each factory, which spawns the crew whenever the factory stands as a building, so
 * trucks still packed get their crew when they deploy.
 */
UCLASS()
class UTE_RecoveryCrewKit : public UTechnologyEffect
{
	GENERATED_BODY()

public:
	UTE_RecoveryCrewKit();
	const FRecoveryCrewSettings& GetCrewSettings() const { return M_CrewSettings; }

protected:
	virtual void ApplyOnNomadic_Internal(ANomadicVehicle* Nomadic) override;

private:
	UPROPERTY(EditDefaultsOnly, Category = "Technology|Field Kit")
	FRecoveryCrewSettings M_CrewSettings;
};
