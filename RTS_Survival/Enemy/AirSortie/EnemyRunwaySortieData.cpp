// Copyright (C) Bas Blokzijl - All rights reserved.

#include "EnemyRunwaySortieData.h"

UEnemyRunwaySortieData::UEnemyRunwaySortieData()
{
	// Starting values: more and longer sorties, sooner, the harder the game. The Berlin targets are up to 800 m from
	// the strip (~30 s of flight for an Il-2), so a sortie needs well over that to strafe and hunt.
	NewToRTS.AircraftCount = 1;
	NewToRTS.SecondsBetweenSorties = 360.f;
	NewToRTS.SortieDurationSeconds = 60.f;
	Normal.AircraftCount = 2;
	Normal.SecondsBetweenSorties = 300.f;
	Normal.SortieDurationSeconds = 75.f;
	Hard.AircraftCount = 2;
	Hard.SecondsBetweenSorties = 240.f;
	Hard.SortieDurationSeconds = 85.f;
	Brutal.AircraftCount = 3;
	Brutal.SecondsBetweenSorties = 180.f;
	Brutal.SortieDurationSeconds = 100.f;
}

const FEnemyRunwaySortieLevel& UEnemyRunwaySortieData::GetLevelForDifficulty(const ERTSGameDifficulty Difficulty) const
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
