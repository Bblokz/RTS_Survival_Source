// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderEnemyFaction.h"

class UWorldBuilderCatalog;
struct FWorldBuilderCatalogEntry;
struct FWorldBuilderDocument;
struct FWorldBuilderMission;
struct FWorldBuilderStatement;
struct FWorldBuilderUnitEntry;
enum class EWorldBuilderField : uint8;

/**
 * @brief Which units each side of a map has. The units of the two German factions come from the training menu of the game;
 * a German unit that neither of them trains fits both.
 */
namespace WorldBuilderRosters
{
	/**
	 * @param bIsEnemy False for the players, who can have every German unit.
	 * @param Faction Of the enemy.
	 */
	bool GetFits(const FWorldBuilderUnitEntry& Unit, bool bIsEnemy, EWorldBuilderEnemyFaction Faction);
	/** @return Whether the enemy of this faction has a building, vehicle or anything else with an owner. */
	bool GetFitsEnemy(const FWorldBuilderCatalogEntry& Entry, const UWorldBuilderCatalog& Catalog, EWorldBuilderEnemyFaction Faction);
	/** @return The unit that a new force starts with, or null when the catalog has none for that side. */
	const FWorldBuilderUnitEntry* FindFirst(const UWorldBuilderCatalog& Catalog, bool bIsEnemy, EWorldBuilderEnemyFaction Faction);
	/** @return The unit itself when it fits, or else one of the same kind and about as strong; null when there is none. */
	const FWorldBuilderUnitEntry* FindCounterpart(const UWorldBuilderCatalog& Catalog, const FWorldBuilderUnitEntry& Unit,
	                                              bool bIsEnemy, EWorldBuilderEnemyFaction Faction);
	/**
	 * @brief Gives a line of a trigger a unit that its side has.
	 * @param Field Unit, or SearchUnit.
	 * @return Whether the unit had to change.
	 */
	bool FitUnit(FWorldBuilderStatement& Statement, EWorldBuilderField Field, const UWorldBuilderCatalog& Catalog,
	             EWorldBuilderEnemyFaction Faction);
	/** The same for each unit of the enemy that the line names. @return How many had to change. */
	int32 FitEnemyUnits(FWorldBuilderStatement& Statement, const UWorldBuilderCatalog& Catalog, EWorldBuilderEnemyFaction Faction);
	/**
	 * @brief Gives the enemy forces, and the lines of the triggers about the enemy, units of the faction of the mission.
	 * @return How many kinds of unit had to change.
	 */
	int32 FitEnemies(FWorldBuilderMission& Mission, const UWorldBuilderCatalog& Catalog);
	/**
	 * @brief Counts what the enemy owns on the map from an army that is not its own.
	 * @param OutFirst Where the first of them stands.
	 */
	int32 CountStrangers(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog, FVector2D& OutFirst);
}
