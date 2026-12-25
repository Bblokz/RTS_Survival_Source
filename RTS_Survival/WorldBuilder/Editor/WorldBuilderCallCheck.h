// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderTrigger.h"

struct FWorldBuilderMission;
struct FWorldBuilderStatementPlace;
class FWorldBuilderTriggerIndex;

/**
 * The part of the trigger check about triggers that run each other. One that is called again before its shortest time is
 * over does not run, so a circle only goes on when its waits together are as long as that.
 */
class FWorldBuilderCallCheck
{
public:
	/** Both have to stay as long as this. */
	FWorldBuilderCallCheck(const FWorldBuilderMission& Mission, const FWorldBuilderTriggerIndex& Index);

	/** @return Whether the trigger sets itself off without end, if need be through others. */
	bool GetRunsItself(const FWorldBuilderTrigger& Trigger) const;

	/** @param Place Of a line "Run a trigger". @return Whether the other trigger can still have its pause by then. */
	static bool GetComesTooSoon(const FWorldBuilderTrigger& Called, const FWorldBuilderTrigger& Caller, const FWorldBuilderStatementPlace& Place);

private:
	/** A trigger that runs because of another one, and how many seconds later. */
	struct FFollower
	{
		int32 Id = INDEX_NONE;
		float Rest = 0.f;
	};

	/** A way through the triggers that the search has found. */
	struct FStep
	{
		int32 Id = INDEX_NONE;
		float Rest = 0.f;
		// The longest pause on the way.
		float Pause = 0.f;
		// The step before it, or INDEX_NONE.
		int32 Before = INDEX_NONE;
	};

	/** @return Whether a step is worth following: no other way there waits as long with pauses as short, and it is no circle. */
	static bool GetIsNew(const TArray<FStep>& Steps, const FStep& Step, TMap<int32, TArray<int32>>& Seen);

	const FWorldBuilderMission& M_Mission;
	const FWorldBuilderTriggerIndex& M_Index;
	// By the id of the one that is followed.
	TMap<int32, TArray<FFollower>> M_Followers;
};
