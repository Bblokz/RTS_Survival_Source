// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "WorldBuilderMission.h"

/** What counts for one objective at one moment of a match. */
struct FWorldBuilderObjectiveSight
{
	// Targets that still stand.
	int32 Targets = 0;
	// Living squads and vehicles in the region.
	int32 PlayerUnits = 0;
	int32 EnemyUnits = 0;
};

/** How far one objective of a running match is. */
struct FWorldBuilderObjectiveProgress
{
	static constexpr int32 Done = 0;
	static constexpr int32 Lost = -1;
	// A trigger has to start it first; the players do not see it yet.
	static constexpr int32 Waiting = -2;

	// What the players see: targets or seconds left, or one of the values above.
	int32 Left = 1;
	// Buildings to protect that came into the level.
	int32 TargetsAtStart = 0;
	// Time that counted so far.
	float Seconds = 0.f;

	/** Starts an objective that waited, with the targets that are left by now. */
	void Begin(int32 LivingTargets);
	/** Goes on by some seconds; an objective that is done, lost or waiting stays that way. */
	void Advance(const FWorldBuilderObjective& Objective, const FWorldBuilderObjectiveSight& Sight, float PassedSeconds);

private:
	/** Counts seconds down to done. */
	void Count(float Minutes, float PassedSeconds);
};

enum class EWorldBuilderOutcome : uint8
{
	Open,
	Won,
	Lost
};

namespace WorldBuilderObjectives
{
	/**
	 * @param Objectives Those of the map.
	 * @param Left The numbers of their progress, in the same order; empty before the objectives have started.
	 * @return Lost as soon as one is lost, and won when every one that can be completed is done.
	 */
	EWorldBuilderOutcome GetOutcome(const TArray<FWorldBuilderObjective>& Objectives, const TArray<int32>& Left);
}
