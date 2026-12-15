// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.

#include "BehSperberNightSight.h"

namespace SperberNightSightBehaviourSettings
{
	constexpr float VisionRadiusMultiplier = 1.1f;
	constexpr float AccuracyMultiplier = 1.2f;
	constexpr int32 MaxStackCount = 1;
}

UBehSperberNightSight::UBehSperberNightSight()
{
	BehaviourLifeTime = EBehaviourLifeTime::Permanent;
	BehaviourStackRule = EBehaviourStackRule::Exclusive;
	M_MaxStackCount = SperberNightSightBehaviourSettings::MaxStackCount;
	BehaviourIcon = EBehaviourIcon::AimForWeakSpots;
	M_BuffType = EBuffDebuffType::Buff;
	M_TitleText = "Sperber Night Sight";
	M_DisplayText = "Infrared lamp on the cupola: vision radius increased by 10% and accuracy increased by 20%.";
	VisionRadiusMultiplier = SperberNightSightBehaviourSettings::VisionRadiusMultiplier;
	BehaviourWeaponMultipliers.AccuracyMlt = SperberNightSightBehaviourSettings::AccuracyMultiplier;
}
