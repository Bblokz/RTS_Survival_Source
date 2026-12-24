// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderObjectiveFile.h"

#include "WorldBuilderMission.h"
#include "WorldBuilderTriggerFile.h"

namespace WorldBuilderObjectiveFilePrivate
{
	constexpr uint8 NewestLayout = 1;

	/** @return Whether this game can read what follows. */
	bool SerializeLayout(FArchive& Archive)
	{
		uint8 Layout = NewestLayout;
		Archive << Layout;
		if (Layout != NewestLayout)
		{
			Archive.SetError();
		}
		return not Archive.IsError();
	}

	void SerializeBranch(FArchive& Archive, FWorldBuilderTriggerBranch& Branch)
	{
		Archive << Branch.bNeedsAllConditions;
		WorldBuilderTriggerFile::SerializeStatements(Archive, Branch.Conditions, EWorldBuilderStatementRole::Condition);
		WorldBuilderTriggerFile::SerializeStatements(Archive, Branch.Actions, EWorldBuilderStatementRole::Action);
	}

	void SerializeObjectives(FArchive& Archive, TArray<FWorldBuilderObjective>& Objectives)
	{
		int32 Count = Objectives.Num();
		Archive << Count;
		if (Count != Objectives.Num())
		{
			Archive.SetError();
			return;
		}
		for (FWorldBuilderObjective& Objective : Objectives)
		{
			WorldBuilderTriggerFile::SerializeText(Archive, Objective.Description, WorldBuilderMissionLimits::MaxDescriptionLength);
			Archive << Objective.bIsBonus;
		}
	}

	TArray<int32> ListDeciders(const TArray<FWorldBuilderTrigger>& Triggers)
	{
		TArray<int32> Places;
		for (int32 Index = 0; Index < Triggers.Num(); ++Index)
		{
			if (Triggers[Index].bIsForObjective)
			{
				Places.Add(Index);
			}
		}
		return Places;
	}
}

void WorldBuilderObjectiveFile::SerializeDetails(FArchive& Archive, FWorldBuilderMission& Mission)
{
	using namespace WorldBuilderObjectiveFilePrivate;
	if (not SerializeLayout(Archive))
	{
		return;
	}
	SerializeObjectives(Archive, Mission.Objectives);
	const TArray<int32> Deciders = Archive.IsSaving() ? ListDeciders(Mission.Triggers) : TArray<int32>();
	int32 Count = Deciders.Num();
	Archive << Count;
	if (Count < 0 || Count > Mission.Triggers.Num())
	{
		Archive.SetError();
	}
	for (int32 Index = 0; Index < Count && not Archive.IsError(); ++Index)
	{
		int32 Place = Archive.IsSaving() ? Deciders[Index] : INDEX_NONE;
		Archive << Place;
		// The same trigger twice is as impossible as one that is not there.
		if (not Mission.Triggers.IsValidIndex(Place) || (Archive.IsLoading() && Mission.Triggers[Place].bIsForObjective))
		{
			Archive.SetError();
			return;
		}
		FWorldBuilderTrigger& Trigger = Mission.Triggers[Place];
		Trigger.bIsForObjective = true;
		// An objective that does not exist becomes none, like everything that names something that is gone.
		Archive << Trigger.Objective;
		SerializeBranch(Archive, Trigger.Complete);
		SerializeBranch(Archive, Trigger.Fail);
	}
	if (Archive.IsLoading())
	{
		WorldBuilderTriggers::ForgetMissing(Mission);
	}
}

void WorldBuilderObjectiveFile::SerializeRules(FArchive& Archive, FWorldBuilderMatchRules& Rules)
{
	if (WorldBuilderObjectiveFilePrivate::SerializeLayout(Archive))
	{
		Archive << Rules.bHasUnitLimit;
	}
}
