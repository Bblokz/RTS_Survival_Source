// Copyright (C) Bas Blokzijl - All rights reserved.

#include "FactionBanner.h"

#include "RTS_Survival/FactionSystem/FactionFlags/FRTS_FactionFlags.h"
#include "RTS_Survival/FactionSystem/TeamColor/FRTS_TeamColor.h"

AFactionBanner::AFactionBanner()
{
	PrimaryActorTick.bCanEverTick = false;
}

void AFactionBanner::ShowFaction(const ERTSFaction CurrentFaction)
{
	BP_OnFactionChanged(CurrentFaction);
	FRTS_FactionFlags::PaintFlags(*this, FRTS_TeamColor::GetPlayerTeamColor(this));
}
