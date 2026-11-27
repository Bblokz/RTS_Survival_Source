// Copyright (C) Bas Blokzijl - All rights reserved.

#include "SovietCounterattackHeavyWaveSettings.h"

#include "LevelSequence.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"

USovietCounterattackHeavyWaveSettings::USovietCounterattackHeavyWaveSettings()
{
	// User request 2026-11-26: one IS-1 in the middle and four Mosin squads on every difficulty; the KV-1 L-11 count
	// grows with the difficulty.
	NewToRTS.HeavyTankCount = 1;
	Normal.HeavyTankCount = 2;
	Hard.HeavyTankCount = 3;
	Brutal.HeavyTankCount = 4;
	Ironman.HeavyTankCount = 4;
}

const FSovietCounterattackHeavyWaveComposition& USovietCounterattackHeavyWaveSettings::GetComposition(
	const ERTSGameDifficulty Difficulty) const
{
	switch (Difficulty)
	{
	case ERTSGameDifficulty::NewToRTS:
		return NewToRTS;
	case ERTSGameDifficulty::Hard:
		return Hard;
	case ERTSGameDifficulty::Brutal:
		return Brutal;
	case ERTSGameDifficulty::Ironman:
		return Ironman;
	default:
		return Normal;
	}
}
