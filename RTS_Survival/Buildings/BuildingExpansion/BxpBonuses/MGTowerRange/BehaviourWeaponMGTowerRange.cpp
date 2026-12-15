// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.

#include "BehaviourWeaponMGTowerRange.h"

#include "RTS_Survival/Weapons/WeaponData/WeaponNameConversion.h"

namespace BehaviourWeaponMGTowerRangeConstants
{
	// Owner's pick (2026-12-14): the tower's MGs get a 3x range boost.
	constexpr float RangeMlt = 3.f;
}

UBehaviourWeaponMGTowerRange::UBehaviourWeaponMGTowerRange()
{
	using namespace BehaviourWeaponMGTowerRangeConstants;
	BehaviourLifeTime = EBehaviourLifeTime::Permanent;
	BehaviourStackRule = EBehaviourStackRule::Exclusive;
	BehaviourIcon = EBehaviourIcon::RangeBoost;
	M_BuffType = EBuffDebuffType::Buff;
	M_TitleText = "Watchtower";
	M_DisplayText = FString::Printf(TEXT("Firing from 8 m up: the MG 42s reach %d times as far."),
	                                FMath::RoundToInt(RangeMlt));
	BehaviourWeaponMultipliers.RangeMlt = RangeMlt;
	// The field-mount MG 42; nothing else is mounted on the tower.
	WeaponNamesToApplyTo = {Global_GetWeaponNameAsFName(EWeaponName::Ger_PitMG42_7_92MM)};
}
