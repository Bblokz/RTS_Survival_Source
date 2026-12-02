// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSDynamicMusicSettings.h"

URTSDynamicMusicSettings::URTSDynamicMusicSettings()
{
	CategoryName = TEXT("Game");
	SectionName = TEXT("Dynamic Battle Music");

	DefaultProfile.NoCombatMusicTypes = {ERTSMusicType::PostApoNotDesert};
	DefaultProfile.LongNoCombatMusicTypes = {ERTSMusicType::MainTheme};
	DefaultProfile.CombatMusicTypes = {ERTSMusicType::TensionLoop};
	DefaultProfile.IntenseCombatMusicTypes = {ERTSMusicType::CombatLoop};
}
