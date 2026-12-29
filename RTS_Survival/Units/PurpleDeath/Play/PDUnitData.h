// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/UnitData/SquadData.h"
#include "RTS_Survival/UnitData/VehicleData.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponSystems.h"

enum class ESquadSubtype : uint8;
enum class ETankSubtype : uint8;

/** Puts the numbers of PDUnitNumbers.h in the game state's tables. Each copies existing entries, so each runs after them. */
namespace PDUnitData
{
	void AddWeapons(TMap<EWeaponName, FWeaponData>& WeaponDataMap);
	void AddTanks(TMap<ETankSubtype, FTankData>& TankDataMap);
	void AddSquads(TMap<ESquadSubtype, FSquadData>& SquadDataMap);
}
