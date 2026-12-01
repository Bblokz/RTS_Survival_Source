// Copyright (C) Bas Blokzijl - All rights reserved.

#include "DugInContactWarningSettings.h"

UDugInContactWarningSettings::UDugInContactWarningSettings()
{
	CategoryName = TEXT("Game");
	WatchedTankSubtypes = {ETankSubtype::Tank_SU_85, ETankSubtype::Tank_SU_85_L};
	EnemyCrewLine.PortraitType = ERTSPortraitTypes::SovietInterceptStarik;
	AnnouncerLine.PortraitType = ERTSPortraitTypes::GermanAnnouncer;
}
