// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.

#include "TE_BurrowerStG44Kit.h"

#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"

namespace BurrowerStG44KitSettings
{
	const TCHAR* const KitSoldierPath =
		TEXT("/Game/RTS_Survival/Blueprints/Squads/Ger/Burrowers/Ger_Inf_BurrowerKumpelSTG.Ger_Inf_BurrowerKumpelSTG_C");
}

UTE_BurrowerStG44Kit::UTE_BurrowerStG44Kit()
{
	Technology = ETechnology::Tech_FieldKit_BurrowerStG44;
	// The owner's pick (2026-12-03): the Scavengers only, not the Medic or Elite Scavengers.
	SquadsToApplyTo = {ESquadSubtype::Squad_Ger_Scavengers};
	KitSoldierClass = TSoftClassPtr<ASquadUnit>(FSoftObjectPath(BurrowerStG44KitSettings::KitSoldierPath));
}

void UTE_BurrowerStG44Kit::ApplyOnSquad_Internal(ASquadController* Squad)
{
	if (not IsValid(Squad))
	{
		return;
	}
	Squad->AddFieldKitSoldier(KitSoldierClass);
}
