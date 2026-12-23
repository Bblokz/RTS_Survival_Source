// Copyright (C) Bas Blokzijl - All rights reserved.

#include "BehSquadChilled.h"

#include "RTS_Survival/Utils/RTSRichTextConverters/FRTSRichTextConverter.h"

namespace BehSquadChilledConstants
{
	constexpr float DefaultChillSeconds = 5.f;
	constexpr float ComponentTickIntervalSeconds = 0.25f;
	constexpr float WalkSpeedMultiplier = 0.6f;
}

UBehSquadChilled::UBehSquadChilled()
{
	using namespace BehSquadChilledConstants;
	BehaviourLifeTime = EBehaviourLifeTime::Timed;
	BehaviourStackRule = EBehaviourStackRule::Refresh;
	M_MaxStackCount = 1;
	bM_UsesTick = true;
	M_LifeTimeDuration = DefaultChillSeconds;
	M_ComponentTickIntervalSeconds = ComponentTickIntervalSeconds;
	M_BuffType = EBuffDebuffType::Debuff;
	BehaviourIcon = EBehaviourIcon::CryoChilled;
	BehaviourMovementMultipliers.MaxWalkSpeedMultiplier = WalkSpeedMultiplier;
	M_TitleText = FRTSRichTextConverter::MakeRTSRich("Chilled", ERTSRichText::Text_BadTitle);
	M_DisplayText = "Moves slower until the cold wears off.";
}
