// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderTriggerEditor.h"

#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderObjectiveTrigger.h"
#include "WorldBuilderMissionEditor.h"

#define LOCTEXT_NAMESPACE "WorldBuilderTriggerEditorObjective"

// How the trigger screen and the objectives panel tie a trigger to an objective.

bool FWorldBuilderTriggerEditor::AddObjectiveTrigger(const int32 Objective)
{
	const bool bIsKnown = M_Document && M_Document->Mission.Objectives.IsValidIndex(Objective);
	if (not bIsKnown || WorldBuilderObjectiveTriggers::FindFor(M_Document->Mission, Objective)
		|| M_Document->Mission.Objectives[Objective].Kind != EWorldBuilderObjectiveKind::ByTrigger)
	{
		return false;
	}
	return InsertTriggers(LOCTEXT("AddObjectiveTrigger", "Add a trigger for an objective"),
	                      {WorldBuilderObjectiveTriggers::Make(M_Document->Mission, Objective)});
}

bool FWorldBuilderTriggerEditor::BindObjective(const int32 TriggerId, const int32 Objective)
{
	const FWorldBuilderTrigger* const Trigger = M_Document ? WorldBuilderTriggers::Find(M_Document->Mission, TriggerId) : nullptr;
	const bool bFits = Trigger && Trigger->bIsForObjective && M_Document->Mission.Objectives.IsValidIndex(Objective)
		&& M_Document->Mission.Objectives[Objective].Kind == EWorldBuilderObjectiveKind::ByTrigger;
	if (not bFits || Trigger->Objective == Objective)
	{
		return false;
	}
	FinishEdit();
	M_MissionEditor->Edit(LOCTEXT("BindObjective", "Choose the trigger of an objective"), [TriggerId, Objective](FWorldBuilderMission& Mission)
	{
		for (FWorldBuilderTrigger& Each : Mission.Triggers)
		{
			Each.Objective = Each.Objective == Objective ? INDEX_NONE : Each.Objective;
			Each.Objective = Each.Id == TriggerId ? Objective : Each.Objective;
		}
	});
	return true;
}

#undef LOCTEXT_NAMESPACE
