// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "RTS_Survival/Audio/RTSVoiceLines/RTSVoicelines.h"
#include "RTS_Survival/Game/Net/Events/RTSNetCues.h"

namespace RTSInfantryVoiceCue
{
	inline ERTSNetCue Kind(const ERTSVoiceLine Line)
	{
		switch (Line)
		{
		case ERTSVoiceLine::IdleTalk:
		case ERTSVoiceLine::InCombatTalk:
			return ERTSNetCue::InfantryChatter;
		case ERTSVoiceLine::Stressed:
			return ERTSNetCue::StressShout;
		default:
			return ERTSNetCue::None;
		}
	}
}
