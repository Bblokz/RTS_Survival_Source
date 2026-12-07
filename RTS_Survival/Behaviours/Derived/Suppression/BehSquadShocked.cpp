// Copyright (C) Bas Blokzijl - All rights reserved.

#include "BehSquadShocked.h"

#include "RTS_Survival/Utils/RTSRichTextConverters/FRTSRichTextConverter.h"

namespace BehSquadShockedConstants
{
	constexpr float LyingSeconds = 4.f;
	constexpr float GetUpSeconds = 1.7f;
}

UBehSquadShocked::UBehSquadShocked()
{
	M_LifeTimeDuration = BehSquadShockedConstants::LyingSeconds + BehSquadShockedConstants::GetUpSeconds;
	M_TitleText = FRTSRichTextConverter::MakeRTSRich("Shocked", ERTSRichText::Text_BadTitle);
	M_DisplayText = "Just got out of a burning wreck: the crew lies flat and can neither move nor fire. Orders wait "
		"until it is up.";
	AnimatedTextSettings.TextSettings.TextOnSubjects = FRTSRichTextConverter::MakeRTSRich(
		"Shocked!", ERTSRichText::Text_Bad14);
}

float UBehSquadShocked::GetLyingSeconds()
{
	return BehSquadShockedConstants::LyingSeconds;
}

float UBehSquadShocked::GetGetUpSeconds()
{
	return BehSquadShockedConstants::GetUpSeconds;
}
