// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/UnitData/SquadData.h"
#include "RTS_Survival/UnitData/UnitAbilityEntry.h"
#include "RTS_Survival/UnitData/VehicleData.h"
#include "RTS_Survival/Utils/HFunctionLibary.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponSystems.h"

enum class ESquadSubtype : uint8;
enum class ETankSubtype : uint8;

/** Puts the numbers of PDUnitNumbers.h in the game state's tables. Each copies existing entries, so each runs after them. */
namespace PDUnitData
{
	/** @return False, with an error report, when the entry to start from is missing. */
	template <typename KeyType, typename DataType>
	bool TryCopy(const TMap<KeyType, DataType>& Table, const KeyType Source, DataType& OutData)
	{
		const DataType* const Found = Table.Find(Source);
		if (Found == nullptr)
		{
			RTSFunctionLibrary::ReportError("PDUnitData: an entry to copy is missing: "
				+ FString::FromInt(static_cast<int32>(Source)));
			return false;
		}
		OutData = *Found;
		return true;
	}

	/** Makes the weapon a touch: no shell, no splash, never misses and never empties. */
	void MakeContactWeapon(FWeaponData& Weapon, float Damage, float ArmorPen, float SecondsBetween, float ReachCm);

	/** @return The abilities as entries of a unit's bar, the rest of the bar empty. */
	TArray<FUnitAbilityEntry> MakeAbilities(TArray<EAbilityID> Abilities);

	void AddWeapons(TMap<EWeaponName, FWeaponData>& WeaponDataMap);
	void AddTanks(TMap<ETankSubtype, FTankData>& TankDataMap);
	void AddClouds(TMap<ETankSubtype, FTankData>& TankDataMap);
	void AddSquads(TMap<ESquadSubtype, FSquadData>& SquadDataMap);
	void AddCrawlers(TMap<ESquadSubtype, FSquadData>& SquadDataMap);
	void AddHuskSquad(TMap<ESquadSubtype, FSquadData>& SquadDataMap);
}
