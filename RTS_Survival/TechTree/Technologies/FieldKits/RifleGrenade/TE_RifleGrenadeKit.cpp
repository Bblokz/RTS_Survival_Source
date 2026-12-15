// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.

#include "TE_RifleGrenadeKit.h"

#include "RTS_Survival/RTSComponents/AbilityComponents/GrenadeComponent/RifleGrenade/RifleGrenadeComponent.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Weapons/InfantryWeapon/InfantryWeaponMaster.h"

UTE_RifleGrenadeKit::UTE_RifleGrenadeKit()
{
	Technology = ETechnology::Tech_FieldKit_RifleGrenadeVolley;
}

TArray<ESquadSubtype> UTE_RifleGrenadeKit::GetSquadsToApplyTo_Internal() const
{
	TArray<ESquadSubtype> AllSquadSubtypes;
	const UEnum* SquadSubtypeEnum = StaticEnum<ESquadSubtype>();
	if (not SquadSubtypeEnum)
	{
		return AllSquadSubtypes;
	}
	// NumEnums counts the generated _MAX entry too.
	const int32 SquadSubtypeCount = SquadSubtypeEnum->NumEnums() - 1;
	for (int32 EnumIndex = 0; EnumIndex < SquadSubtypeCount; ++EnumIndex)
	{
		AllSquadSubtypes.Add(static_cast<ESquadSubtype>(SquadSubtypeEnum->GetValueByIndex(EnumIndex)));
	}
	return AllSquadSubtypes;
}

void UTE_RifleGrenadeKit::ApplyOnSquad_Internal(ASquadController* Squad)
{
	if (not IsValid(Squad) || not URifleGrenadeComponent::GetIsEligibleSquad(*Squad))
	{
		return;
	}
	URifleGrenadeComponent::AddToEligibleSquad(*Squad);
	for (const ASquadUnit* SquadUnit : Squad->GetSquadUnitsChecked())
	{
		AInfantryWeaponMaster* InfantryWeapon = IsValid(SquadUnit) ? SquadUnit->GetInfantryWeapon() : nullptr;
		if (IsValid(InfantryWeapon))
		{
			InfantryWeapon->ApplyFieldKitWeaponMesh();
		}
	}
}
