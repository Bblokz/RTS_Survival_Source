// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderGroupTexts.h"

#define LOCTEXT_NAMESPACE "WorldBuilderMissionPanels"

FText WorldBuilderGroupTexts::GetTypeName(const EWorldBuilderGroupType Type)
{
	switch (Type)
	{
	case EWorldBuilderGroupType::Guard: return LOCTEXT("Guard", "Guard");
	case EWorldBuilderGroupType::Patrol: return LOCTEXT("Patrol", "Patrol");
	case EWorldBuilderGroupType::AttackWave: return LOCTEXT("Attack", "Attack wave");
	case EWorldBuilderGroupType::Own: return LOCTEXT("Own", "Player units");
	default: return LOCTEXT("AirDrop", "Air drop");
	}
}

FText WorldBuilderGroupTexts::GetTypeNote(const EWorldBuilderGroupType Type)
{
	switch (Type)
	{
	case EWorldBuilderGroupType::Guard:
		return LOCTEXT("GuardNote", "Stands here from the start and fights what comes near.");
	case EWorldBuilderGroupType::Patrol:
		return LOCTEXT("PatrolNote", "Walks between the stops of its route in random order from the start.");
	case EWorldBuilderGroupType::AttackWave:
		return LOCTEXT("AttackNote", "Appears here and attacks along its route.");
	case EWorldBuilderGroupType::Own:
		return LOCTEXT("OwnNote", "Units of the player that stand here from the start or arrive later.");
	default:
		return LOCTEXT("AirDropNote", "Lands here with a transport and joins the enemy.");
	}
}

const TCHAR* WorldBuilderGroupTexts::GetIcon(const EWorldBuilderGroupType Type)
{
	switch (Type)
	{
	case EWorldBuilderGroupType::Guard: return TEXT("Guard");
	case EWorldBuilderGroupType::Patrol: return TEXT("Patrol");
	case EWorldBuilderGroupType::AttackWave: return TEXT("AttackWave");
	case EWorldBuilderGroupType::Own: return TEXT("PlayerUnits");
	default: return TEXT("AirDrop");
	}
}

#undef LOCTEXT_NAMESPACE
