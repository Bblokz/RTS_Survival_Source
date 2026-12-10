// Copyright (C) Bas Blokzijl - All rights reserved.

#include "SkirmishHarvesterEscortData.h"

const TArray<ETankSubtype>& USkirmishHarvesterEscortData::GetVehicleOptionsForDifficulty(
	const ERTSGameDifficulty Difficulty) const
{
	switch (Difficulty)
	{
	case ERTSGameDifficulty::NewToRTS:
		return NewToRTS;
	case ERTSGameDifficulty::Hard:
		return Hard;
	case ERTSGameDifficulty::Brutal:
	case ERTSGameDifficulty::Ironman:
		return Brutal;
	default:
		return Normal;
	}
}
