// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderTrigger.h"

struct FWorldBuilderMission;
struct FWorldBuilderStatementPlace;
class FWorldBuilderTriggerIndex;

/**
 * The part of the trigger check about triggers that run each other. One that is called again before its shortest time is
 * over, or while it still waits itself, does not run. So a circle only goes on when its waits together are as long as that.
 */
class FWorldBuilderCallCheck
{
public:
	/** Both have to stay as long as this. */
	FWorldBuilderCallCheck(const FWorldBuilderMission& Mission, const FWorldBuilderTriggerIndex& Index);

	/** @return Whether the trigger sets itself off without end, if need be through others. */
	bool GetRunsItself(const FWorldBuilderTrigger& Trigger) const;

	/** @return How many seconds after its start a trigger can run again at the earliest; WorldBuilderCallTimes::Endless for never. */
	static double GetBusySeconds(const FWorldBuilderTrigger& Called);
	/** @param Place Of a line "Run a trigger". @return Whether the other trigger surely cannot run again by then. */
	static bool GetComesTooSoon(const FWorldBuilderTrigger& Called, const FWorldBuilderTrigger& Caller, const FWorldBuilderStatementPlace& Place);

private:
	/** A trigger that runs because of another one, and how many seconds later. */
	struct FFollower
	{
		int32 Id = INDEX_NONE;
		double Rest = 0.0;
	};

	/** Finds the triggers that can be in a circle: somebody in it runs them, and they run somebody in it. */
	void FindCircles();

	/** A way through the triggers that the search has found. */
	struct FStep
	{
		int32 Id = INDEX_NONE;
		double Rest = 0.0;
		// The longest time on the way that a trigger cannot run again.
		double Busy = 0.0;
		// The step before it, or INDEX_NONE.
		int32 Before = INDEX_NONE;
	};

	/** @param bIsThorough Whether to follow more ways, for a circle that a quicker look misses. */
	bool GetFindsWayBack(const FWorldBuilderTrigger& Trigger, bool bIsThorough) const;

	/**
	 * @param WorkLeft How much longer the search may take; goes down here.
	 * @return Whether a step is worth following: no other way there waits as long with pauses as short, and it is no circle.
	 */
	static bool GetIsNew(const TArray<FStep>& Steps, const FStep& Step, TMap<int32, TArray<int32>>& Seen, bool bIsThorough, int32& WorkLeft);
	/** @return Whether all triggers on the way to one step are also on the way that ends with the other. */
	static bool GetIsOnWay(const TArray<FStep>& Steps, int32 Way, int32 Other, int32& WorkLeft);

	const FWorldBuilderMission& M_Mission;
	const FWorldBuilderTriggerIndex& M_Index;
	// By the id of the one that is followed.
	TMap<int32, TArray<FFollower>> M_Followers;
	// By id: how long a trigger cannot run again after its start, with all its waits as long as they can be.
	TMap<int32, double> M_BusySeconds;
	// By id, only triggers without a maximum number of runs: one with a maximum ends every circle.
	TSet<int32> M_InCircle;
	// Those that a search has already found in a circle that goes on; the others in it need no search of their own.
	mutable TSet<int32> M_GoesOn;
};
