// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/TechTree/Technologies/TechnologyEffect/TechnologyEffect.h"
#include "TE_HarvesterScavenging.generated.h"

class ATankMaster;

/**
 * @brief Campaign technology "Harvester Scavenging": harvesters can scavenge wrecks and crates with their saw.
 * Gives every harvester a UHarvesterScavengeComponent with Scavenge on its command card. The object's base scavenge
 * time applies; Scavenging Speed and Scavenging Reward also boost harvesters (the owner's pick, 2026-12-05).
 */
UCLASS()
class RTS_SURVIVAL_API UTE_HarvesterScavenging : public UTechnologyEffect
{
	GENERATED_BODY()

public:
	UTE_HarvesterScavenging();

	/** The German harvesters; Scavenging Speed and Scavenging Reward reach them through the same list. */
	static TArray<ETankSubtype> GetHarvesterSubtypes();

protected:
	virtual void ApplyOnTank_Internal(ATankMaster* Tank) override;
};
