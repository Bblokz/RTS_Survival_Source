// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/UnitData/VehicleData.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponSystems.h"

enum class ETankSubtype : uint8;

/** Puts the numbers of PDWormNumbers.h in the game state's tables. They copy the Ram, so call them after PDUnitData. */
namespace PDWormData
{
	void AddWeapons(TMap<EWeaponName, FWeaponData>& WeaponDataMap);
	void AddTanks(TMap<ETankSubtype, FTankData>& TankDataMap);
}
