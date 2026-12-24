// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderTriggerRunner.h"

#include "RTS_Survival/WorldBuilder/Document/WorldBuilderObjectiveProgress.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatementTable.h"
#include "WorldBuilderTriggerLog.h"

// Only for a match that was started from the builder: what the triggers did, and the trigger that it starts with.

void FWorldBuilderTriggerRunner::Watch(const TSharedRef<FWorldBuilderTriggerLog>& Log)
{
	M_Log = Log;
}

void FWorldBuilderTriggerRunner::Note(const EWorldBuilderTriggerLogKind Kind, const int32 Trigger, const int32 Condition) const
{
	if (not M_Log.IsValid() || not M_Log->Add(Kind, Trigger, static_cast<float>(M_Seconds), Condition))
	{
		return;
	}
	// The runner writes the other kinds to the log of the game itself, in every match.
	const TArray<FWorldBuilderStatement>& Conditions = M_Triggers[Trigger].Conditions;
	if (Kind == EWorldBuilderTriggerLogKind::Held && Conditions.IsValidIndex(Condition))
	{
		M_World.Report(FString::Printf(TEXT("trigger %d does not run after %.0f s: condition %d is false (%s)"), Trigger, M_Seconds, Condition,
		                               *WorldBuilderStatements::Get(Conditions[Condition].Kind).Name.ToString()));
	}
}

void FWorldBuilderTriggerRunner::RunChosen()
{
	const int32 Chosen = M_Log.IsValid() && not bM_HasStarted ? M_Log->GetFirstTrigger() : INDEX_NONE;
	if (not M_Triggers.IsValidIndex(Chosen))
	{
		return;
	}
	M_World.Report(FString::Printf(TEXT("the match starts with trigger %d"), Chosen));
	const FWorldBuilderTrigger& Each = M_Triggers[Chosen];
	if (not Each.bIsForObjective)
	{
		TryRun(Chosen, ERunReason::Chosen);
		return;
	}
	const bool bIsWaiting = M_World.GetObjectiveLeft(Each.Objective) == FWorldBuilderObjectiveProgress::Waiting;
	if (not Each.bIsEnabled || Each.Objective == INDEX_NONE || not bIsWaiting)
	{
		return;
	}
	TurnOn(Chosen);
	FWorldBuilderStatement Start = WorldBuilderStatements::Make(EWorldBuilderStatementKind::StartObjective);
	Start.Objective = Each.Objective;
	(void)M_World.Execute(Chosen, INDEX_NONE, Start);
}
