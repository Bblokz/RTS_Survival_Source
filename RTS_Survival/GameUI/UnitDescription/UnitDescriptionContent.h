// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "UnitDescriptionCatalog.h"

class AActor;
class UObject;
class UWeaponState;
struct FTrainingOption;

/** A weapon as the panel draws it: levels are filled dots, 1 to 10. */
struct FUnitDescriptionWeaponView
{
	FName WeaponRow = NAME_None;
	FText Name;
	int32 DamageLevel = 1;
	int32 PenetrationLevel = 1;
	int32 FireRateLevel = 1;
};

/** Everything one description panel shows. */
struct FUnitDescriptionContent
{
	// The row is not drawn.
	static constexpr int32 NoRow = -1;

	TArray<FUnitDescriptionWeaponView> Weapons;
	TArray<FUnitAbilityEntry> Abilities;
	TArray<FUnitDescriptionEffect> Effects;
	FText PicturesCaption;
	TArray<TObjectPtr<UTexture2D>> Pictures;
	int32 HealthLevel = NoRow;
	// 0 is a row without filled dots: no armor.
	int32 ArmorLevel = NoRow;
	int32 SpeedLevel = NoRow;

	bool GetIsEmpty() const;
};

/** Turns measured values into the panels' ten dots. Scales: Docs/UI/UnitDescriptions.md. */
namespace UnitDescriptionLevels
{
	int32 GetFireRateLevel(float RoundsPerMinute);
	int32 GetHealthLevel(float Health);
	int32 GetArmorLevel(float FrontArmorMm);
	int32 GetSpeedLevel(float SpeedKmh);
}

/** Reads a spawned unit. The stats of units that are not on the map were measured with the same functions. */
namespace UnitDescriptionReader
{
	/** @return The weapons of a vehicle, aircraft, squad, team weapon or expansion; bombs are not in the list. */
	TArray<UWeaponState*> GetWeapons(AActor& Unit);

	/** @return One entry per weapon type, the strongest first. */
	TArray<FUnitDescriptionWeapon> ReadWeapons(const UObject* WorldContextObject, int32 OwningPlayer,
	                                           const TArray<UWeaponState*>& Weapons);

	FUnitDescriptionStats ReadUnit(AActor& Unit, int32 OwningPlayer);
}

namespace UnitDescriptionContentBuilder
{
	/** @brief For something that can be trained or built, with the variant the player chose for it. */
	FUnitDescriptionContent BuildForOption(const UObject* WorldContextObject, const UUnitDescriptionCatalog& Catalog,
	                                       const FTrainingOption& TrainingOption);

	/** @brief For a unit on the map, with the weapons, health and armor it has now. */
	FUnitDescriptionContent BuildForUnit(const UUnitDescriptionCatalog& Catalog, AActor& Unit,
	                                     const FTrainingOption& TrainingOption);

	/** @brief Without a world: the levels and the filtering only. */
	FUnitDescriptionContent BuildFromStats(const UUnitDescriptionCatalog& Catalog, const FUnitDescriptionStats& Stats,
	                                       const FUnitDescriptionNotes* Notes);
}
