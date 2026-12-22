// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/GameUI/Portrait/RTSPortraitTypes.h"

struct FWorldBuilderMission;

/** Limits of the triggers on a map; larger lists in a file are refused. */
namespace WorldBuilderTriggerLimits
{
	// A co-op match tells the second player which ones happened with one bit each.
	inline constexpr int32 MaxTriggers = 30;
	inline constexpr int32 MaxForces = 10;
	inline constexpr int32 MaxMessageLength = 240;
	inline constexpr int32 MaxResource = 2000;
	inline constexpr float MinMinutes = 0.f;
	inline constexpr float RevealSeconds = 60.f;
}

/** What makes a trigger happen. */
enum class EWorldBuilderTriggerCause : uint8
{
	// Some minutes of the match have passed.
	Time,
	// A squad or vehicle of a player is in a region.
	EnterRegion,
	// Nothing is left of an enemy building, guard or patrol.
	Destroyed,
	ObjectiveDone,
	// Keep last: the number of causes.
	Count
};

/** Something that happens once in a match, and what follows from it. Every result is optional. */
struct FWorldBuilderTrigger
{
	EWorldBuilderTriggerCause Cause = EWorldBuilderTriggerCause::Time;
	// Time only: minutes from the start of the match.
	float Minutes = 1.f;
	// EnterRegion only: the region.
	int32 PointKey = INDEX_NONE;
	// Destroyed only: an enemy building, or a group that stands on the map from the start.
	int32 TargetKey = INDEX_NONE;
	// ObjectiveDone only: a place in the list of objectives.
	int32 Objective = INDEX_NONE;

	// Attack waves and air drops that wait for this trigger instead of the start of the match.
	TArray<int32> Forces;
	// An objective that the players do not see before this trigger, as a place in the list.
	int32 StartedObjective = INDEX_NONE;
	// A region that the players can see into for a while.
	int32 RevealedKey = INDEX_NONE;
	int32 Radixite = 0;
	int32 Metal = 0;
	int32 VehicleParts = 0;
	FString Message;
	ERTSPortraitTypes Speaker = ERTSPortraitTypes::GermanAnnouncer;

	bool GetHasMessage() const;
	bool GetGivesResources() const { return Radixite > 0 || Metal > 0 || VehicleParts > 0; }
	/** @return Whether anything follows from this trigger. */
	bool GetHasResult() const;

	bool operator==(const FWorldBuilderTrigger& Other) const;
};

/** What the triggers of a map mean for its forces and objectives. */
namespace WorldBuilderTriggers
{
	/** @return Whether a trigger sends this attack wave or air drop, so it does not come by itself. */
	bool GetIsForceHeld(const FWorldBuilderMission& Mission, int32 GroupKey);
	/** @return Whether a trigger starts this objective, so it waits for that. */
	bool GetIsObjectiveHeld(const FWorldBuilderMission& Mission, int32 Objective);
	/**
	 * @brief Works out which triggers can happen at all: one can wait for an objective that only another one starts.
	 * @return For every trigger of the map whether it can happen, in the same order.
	 */
	TArray<bool> ListPossible(const FWorldBuilderMission& Mission);
	/** @return Whether an objective starts at once or by a trigger that can happen. */
	bool GetCanObjectiveStart(const FWorldBuilderMission& Mission, const TArray<bool>& Possible, int32 Objective);
	/** Keeps the triggers on their objectives when one of those is taken out of the list. */
	void ForgetObjective(FWorldBuilderMission& Mission, int32 Objective);
}
