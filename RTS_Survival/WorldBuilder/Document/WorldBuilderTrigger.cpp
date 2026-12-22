// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderTrigger.h"

#include "WorldBuilderMission.h"

namespace WorldBuilderTriggersPrivate
{
	/** @return Whether the thing that a trigger waits for is there, with an objective for the caller to look into. */
	bool GetHasCause(const FWorldBuilderMission& Mission, const FWorldBuilderTrigger& Trigger)
	{
		switch (Trigger.Cause)
		{
		case EWorldBuilderTriggerCause::EnterRegion:
			return Mission.FindRegion(Trigger.PointKey) != nullptr;
		case EWorldBuilderTriggerCause::Destroyed:
			return Trigger.TargetKey != INDEX_NONE;
		case EWorldBuilderTriggerCause::ObjectiveDone:
			// Buildings to protect without a time are only safe when the match is over.
			return Mission.Objectives.IsValidIndex(Trigger.Objective) && Mission.Objectives[Trigger.Objective].GetCanBeDone();
		default:
			return true;
		}
	}

	/** Moves one place in the list of objectives along with the list. */
	void ForgetPlace(int32& Place, const int32 Removed)
	{
		if (Place == Removed)
		{
			Place = INDEX_NONE;
			return;
		}
		Place -= Place > Removed ? 1 : 0;
	}
}

bool FWorldBuilderTrigger::GetHasMessage() const
{
	return not Message.TrimStartAndEnd().IsEmpty();
}

bool FWorldBuilderTrigger::GetHasResult() const
{
	return GetHasMessage() || GetGivesResources() || not Forces.IsEmpty() || StartedObjective != INDEX_NONE
		|| RevealedKey != INDEX_NONE;
}

bool FWorldBuilderTrigger::operator==(const FWorldBuilderTrigger& Other) const
{
	// The engine compares strings without looking at capitals.
	return Cause == Other.Cause && Minutes == Other.Minutes && PointKey == Other.PointKey && TargetKey == Other.TargetKey
		&& Objective == Other.Objective && Forces == Other.Forces && StartedObjective == Other.StartedObjective
		&& RevealedKey == Other.RevealedKey && Radixite == Other.Radixite && Metal == Other.Metal
		&& VehicleParts == Other.VehicleParts && Speaker == Other.Speaker
		&& Message.Equals(Other.Message, ESearchCase::CaseSensitive);
}

bool WorldBuilderTriggers::GetIsForceHeld(const FWorldBuilderMission& Mission, const int32 GroupKey)
{
	return Mission.Triggers.ContainsByPredicate([GroupKey](const FWorldBuilderTrigger& Trigger)
	{
		return Trigger.Forces.Contains(GroupKey);
	});
}

bool WorldBuilderTriggers::GetIsObjectiveHeld(const FWorldBuilderMission& Mission, const int32 Objective)
{
	return Mission.Triggers.ContainsByPredicate([Objective](const FWorldBuilderTrigger& Trigger)
	{
		return Trigger.StartedObjective == Objective;
	});
}

bool WorldBuilderTriggers::GetCanObjectiveStart(const FWorldBuilderMission& Mission, const TArray<bool>& Possible,
                                                const int32 Objective)
{
	if (not GetIsObjectiveHeld(Mission, Objective))
	{
		return true;
	}
	for (int32 Index = 0; Index < Mission.Triggers.Num(); ++Index)
	{
		if (Possible[Index] && Mission.Triggers[Index].StartedObjective == Objective)
		{
			return true;
		}
	}
	return false;
}

TArray<bool> WorldBuilderTriggers::ListPossible(const FWorldBuilderMission& Mission)
{
	TArray<bool> Possible;
	Possible.Init(false, Mission.Triggers.Num());
	// Every round finds at least one more, or nothing changes any longer.
	for (int32 Round = 0; Round < Mission.Triggers.Num(); ++Round)
	{
		const TArray<bool> Before = Possible;
		for (int32 Index = 0; Index < Mission.Triggers.Num(); ++Index)
		{
			const FWorldBuilderTrigger& Trigger = Mission.Triggers[Index];
			const bool bWaitsForObjective = Trigger.Cause == EWorldBuilderTriggerCause::ObjectiveDone;
			Possible[Index] = WorldBuilderTriggersPrivate::GetHasCause(Mission, Trigger)
				&& (not bWaitsForObjective || GetCanObjectiveStart(Mission, Before, Trigger.Objective));
		}
		if (Possible == Before)
		{
			break;
		}
	}
	return Possible;
}

void WorldBuilderTriggers::ForgetObjective(FWorldBuilderMission& Mission, const int32 Objective)
{
	for (FWorldBuilderTrigger& Trigger : Mission.Triggers)
	{
		WorldBuilderTriggersPrivate::ForgetPlace(Trigger.Objective, Objective);
		WorldBuilderTriggersPrivate::ForgetPlace(Trigger.StartedObjective, Objective);
	}
}
