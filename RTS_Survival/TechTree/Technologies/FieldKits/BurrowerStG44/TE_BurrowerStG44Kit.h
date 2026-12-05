// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/TechTree/Technologies/TechnologyEffect/TechnologyEffect.h"
#include "TE_BurrowerStG44Kit.generated.h"

class ASquadController;
class ASquadUnit;

/**
 * @brief Field modification kit researched in the HQ Harvester Hub: every Scavenger squad gets one extra soldier, a
 * Burrower (cellar miner body) with an StG 44, for the current mission only. Squads trained after the research get
 * him too. The squad's reinforcement roster grows with him, so a lost kit soldier is reinforced like the others.
 */
UCLASS()
class RTS_SURVIVAL_API UTE_BurrowerStG44Kit : public UTechnologyEffect
{
	GENERATED_BODY()

public:
	UTE_BurrowerStG44Kit();

protected:
	virtual void ApplyOnSquad_Internal(ASquadController* Squad) override;

	// The soldier that joins each Scavenger squad.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Field Kit")
	TSoftClassPtr<ASquadUnit> KitSoldierClass;
};
