// Copyright (C) Bas Blokzijl - All rights reserved.

#include "EnemyAirPatrolData.h"

UEnemyAirPatrolData::UEnemyAirPatrolData()
{
	// The same guarding as the placed patrol wave spawners.
	PatrolSettings.AmountIterationsAtPatrolPoint = 2;
	PatrolSettings.GuardTimePerPatrolPointIteration = 12.f;
	PatrolSettings.GuardSphereRadius = 800.f;
	PatrolSettings.AttackMoveSettings.HelpOffsetRadiusMltMax = 1.2f;
	PatrolSettings.AttackMoveSettings.HelpOffsetRadiusMltMin = 1.f;
	PatrolSettings.AttackMoveSettings.MaxAttackTimeBeforeAdvancingToNextWayPoint = 0.f;
	PatrolSettings.AttackMoveSettings.MaxTriesFindNavPointForHelpOffset = 3;
	PatrolSettings.AttackMoveSettings.ProjectionScale = 1.f;

	// The same combat support as the placed attack wave spawners.
	AttackSettings.HelpOffsetRadiusMltMax = 1.2f;
	AttackSettings.HelpOffsetRadiusMltMin = 1.f;
	AttackSettings.MaxAttackTimeBeforeAdvancingToNextWayPoint = 30.f;
	AttackSettings.MaxTriesFindNavPointForHelpOffset = 3;
	AttackSettings.ProjectionScale = 1.f;
	// A soldier stranded in a ruin must not hold the group on its way to the player's base.
	AttackSettings.MaxStragglerWaitSeconds = 90.f;
}

const TArray<FEnemyAirDropUnitEntry>& UEnemyAirPatrolData::GetPatrolUnitsForDifficulty(
	const ERTSGameDifficulty Difficulty) const
{
	switch (Difficulty)
	{
	case ERTSGameDifficulty::NewToRTS:
		return NewToRTS.PatrolUnits;
	case ERTSGameDifficulty::Hard:
		return Hard.PatrolUnits;
	case ERTSGameDifficulty::Brutal:
	case ERTSGameDifficulty::Ironman:
		return Brutal.PatrolUnits;
	default:
		return Normal.PatrolUnits;
	}
}
