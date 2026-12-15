// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/TechTree/Technologies/TechnologyEffect/TechnologyEffect.h"
#include "TE_ZeissOpticsKit.generated.h"

class ASquadController;

/**
 * @brief Field modification kit researched in the barracks' Sniper Loft once a tier 2 building stands: every FG 42 and
 * StG 44 of the player shows the Zeiss night optic mesh with its infrared lamp, for the current mission only.
 * The weapons choose the mesh themselves (AInfantryWeaponMaster::ApplyFieldKitWeaponMesh) when their soldier is set
 * up, so later soldiers carry it too; this effect only refreshes the weapons already in the field.
 */
UCLASS()
class RTS_SURVIVAL_API UTE_ZeissOpticsKit : public UTechnologyEffect
{
	GENERATED_BODY()

public:
	UTE_ZeissOpticsKit();

protected:
	// Every squad: which of them carry an FG 42 or StG 44 is decided by each weapon, not by a squad list.
	virtual TArray<ESquadSubtype> GetSquadsToApplyTo_Internal() const override;
	virtual void ApplyOnSquad_Internal(ASquadController* Squad) override;
};
