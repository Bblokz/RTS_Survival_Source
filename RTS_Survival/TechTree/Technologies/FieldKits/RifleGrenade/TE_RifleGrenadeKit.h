// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/TechTree/Technologies/TechnologyEffect/TechnologyEffect.h"
#include "TE_RifleGrenadeKit.generated.h"

class ASquadController;

/**
 * @brief Schiessbecher field kit, researched at the barracks: the player's resistance rifle squads get the
 * Rifle-Grenade Volley card (URifleGrenadeComponent), for the current mission only. Their Kar98k shows the cup
 * launcher by itself (AInfantryWeaponMaster::FieldKitMeshTechnology on Ger_Weapon_Kar98); this effect refreshes the
 * weapons already in the field. Squads trained later get the card through the tech manager.
 */
UCLASS()
class RTS_SURVIVAL_API UTE_RifleGrenadeKit : public UTechnologyEffect
{
	GENERATED_BODY()

public:
	UTE_RifleGrenadeKit();

protected:
	// Every subtype: the squad class decides (URifleGrenadeComponent::GetIsEligibleSquad), not a subtype list.
	virtual TArray<ESquadSubtype> GetSquadsToApplyTo_Internal() const override;
	virtual void ApplyOnSquad_Internal(ASquadController* Squad) override;
};
