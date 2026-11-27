// Copyright (C) Bas Blokzijl - All rights reserved.

#include "MissionArrivalForceData.h"

#include "RTS_Survival/FactionSystem/Factions/Factions.h"

const TArray<FMissionArrivalUnit>& UMissionArrivalForceData::GetUnitsForFaction(const ERTSFaction Faction) const
{
	return Faction == ERTSFaction::GerStrikeDivision ? StrikeDivisionUnits : OtherFactionUnits;
}
