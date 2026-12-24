// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderTriggerRunner.h"

#include "RTS_Survival/WorldBuilder/Document/WorldBuilderObjectiveProgress.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderObjectiveTrigger.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatementTable.h"
#include "WorldBuilderTriggerLog.h"

// The triggers that decide an objective: they have no events, the runner looks at them again and again.

void FWorldBuilderTriggerRunner::AdvanceObjective(const int32 Trigger)
{
	const FWorldBuilderTrigger& Each = M_Triggers[Trigger];
	FTriggerState& State = M_States[Trigger];
	if (not Each.bIsEnabled || not State.bIsOn || Each.Objective == INDEX_NONE)
	{
		return;
	}
	if (State.Runs == 0)
	{
		if (TryStartObjective(Trigger))
		{
			++State.Runs;
			State.StartedSeconds = M_Seconds;
			M_World.Report(FString::Printf(TEXT("trigger %d: its objective is active after %.0f s"), Trigger, M_Seconds));
			Note(EWorldBuilderTriggerLogKind::Started, Trigger);
			BeginActions(Trigger, EWorldBuilderTriggerPart::Main);
		}
		// The players see the objective at least until the next look.
		return;
	}
	const bool bIsOpen = M_World.GetObjectiveLeft(Each.Objective) > FWorldBuilderObjectiveProgress::Done;
	if (State.bHasBegunEnd || not bIsOpen)
	{
		return;
	}
	// When both are true at the same moment, the player gets the better one.
	if (not TryEndObjective(Trigger, EWorldBuilderTriggerPart::Complete))
	{
		(void)TryEndObjective(Trigger, EWorldBuilderTriggerPart::Fail);
	}
}

bool FWorldBuilderTriggerRunner::TryStartObjective(const int32 Trigger)
{
	const FWorldBuilderTrigger& Each = M_Triggers[Trigger];
	const bool bIsWaiting = M_World.GetObjectiveLeft(Each.Objective) == FWorldBuilderObjectiveProgress::Waiting;
	if (bIsWaiting && WorldBuilderObjectiveTriggers::GetStartsItself(M_Triggers, Each) && GetDoConditionsHold(Trigger))
	{
		FWorldBuilderStatement Start = WorldBuilderStatements::Make(EWorldBuilderStatementKind::StartObjective);
		Start.Objective = Each.Objective;
		(void)M_World.Execute(Trigger, INDEX_NONE, Start);
	}
	return M_World.GetObjectiveLeft(Each.Objective) > FWorldBuilderObjectiveProgress::Done;
}

bool FWorldBuilderTriggerRunner::TryEndObjective(const int32 Trigger, const EWorldBuilderTriggerPart Part)
{
	const FWorldBuilderTrigger& Each = M_Triggers[Trigger];
	// One that is not finished never ends its objective; without conditions it would do that at once.
	if (not WorldBuilderObjectiveTriggers::GetIsReady(Each, Part) || not GetDoConditionsHold(Trigger, Part))
	{
		return false;
	}
	M_States[Trigger].bHasBegunEnd = true;
	M_World.Report(FString::Printf(TEXT("trigger %d %s its objective after %.0f s"), Trigger,
	                               Part == EWorldBuilderTriggerPart::Complete ? TEXT("completes") : TEXT("fails"), M_Seconds));
	Note(Part == EWorldBuilderTriggerPart::Complete ? EWorldBuilderTriggerLogKind::Completed : EWorldBuilderTriggerLogKind::Failed, Trigger);
	BeginActions(Trigger, Part);
	return true;
}
