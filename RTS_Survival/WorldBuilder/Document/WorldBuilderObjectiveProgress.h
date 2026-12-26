// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "WorldBuilderMission.h"

/** What counts for one objective at one moment of a match. */
struct FWorldBuilderObjectiveSight
{
	// Destroy: units and buildings that are left. Protect: buildings and forces of which something is left.
	int32 Targets = 0;
	// Targets that were on the map and of which nothing is left.
	int32 LostTargets = 0;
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
	// Targets to protect that fell before the objective began, so nobody was asked to protect them.
	int32 LostBefore = 0;
	// Time that counted so far.
	float Seconds = 0.f;
	// Whether anything to destroy or to protect was ever there. A map can start without, and then such an objective stays open.
	bool bHadTargets = false;

	/** Starts an objective that waited, with the targets that are left and lost by now. */
	void Begin(const FWorldBuilderObjectiveSight& Sight);
	/** Starts one whose kind is known, so that the players see at once how much is left. It is over at the next look at the earliest. */
	void Begin(const FWorldBuilderObjective& Objective, const FWorldBuilderObjectiveSight& Sight);
	/** Goes on by some seconds; an objective that is done, lost or waiting stays that way. */
	void Advance(const FWorldBuilderObjective& Objective, const FWorldBuilderObjectiveSight& Sight, float PassedSeconds);

private:
	void AdvanceTargets(const FWorldBuilderObjective& Objective, const FWorldBuilderObjectiveSight& Sight, float PassedSeconds);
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
	 * @return Lost as soon as one is lost, and won when every one that can be completed is done. Bonus objectives decide nothing.
	 */
	EWorldBuilderOutcome GetOutcome(const TArray<FWorldBuilderObjective>& Objectives, const TArray<int32>& Left);
}
