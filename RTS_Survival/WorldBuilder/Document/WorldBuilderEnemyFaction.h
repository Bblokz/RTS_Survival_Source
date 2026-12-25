// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

/** The army that the enemy of a mission or co-op map plays. Part of the file: add new ones before Count. */
enum class EWorldBuilderEnemyFaction : uint8
{
	Soviet,
	StrikeDivision,
	Breakthrough,
	// Keep last: the number of factions.
	Count
};

namespace WorldBuilderEnemyFactions
{
	FText GetName(EWorldBuilderEnemyFaction Faction);
	bool GetIsGerman(EWorldBuilderEnemyFaction Faction);
	/** @return The faction in a file; the Soviets for one that only a later version of the game has. */
	EWorldBuilderEnemyFaction FromFile(uint8 Value);
}
