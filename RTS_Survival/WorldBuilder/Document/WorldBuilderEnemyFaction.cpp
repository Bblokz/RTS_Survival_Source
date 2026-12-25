// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderEnemyFaction.h"

#define LOCTEXT_NAMESPACE "WorldBuilderEnemyFaction"

FText WorldBuilderEnemyFactions::GetName(const EWorldBuilderEnemyFaction Faction)
{
	switch (Faction)
	{
	case EWorldBuilderEnemyFaction::StrikeDivision: return LOCTEXT("StrikeDivision", "Strike Division");
	case EWorldBuilderEnemyFaction::Breakthrough: return LOCTEXT("Breakthrough", "Breakthrough");
	default: return LOCTEXT("Soviet", "Soviets");
	}
}

bool WorldBuilderEnemyFactions::GetIsGerman(const EWorldBuilderEnemyFaction Faction)
{
	return Faction == EWorldBuilderEnemyFaction::StrikeDivision || Faction == EWorldBuilderEnemyFaction::Breakthrough;
}

EWorldBuilderEnemyFaction WorldBuilderEnemyFactions::FromFile(const uint8 Value)
{
	return Value < static_cast<uint8>(EWorldBuilderEnemyFaction::Count) ? static_cast<EWorldBuilderEnemyFaction>(Value)
	                                                                    : EWorldBuilderEnemyFaction::Soviet;
}

#undef LOCTEXT_NAMESPACE
