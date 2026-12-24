// Copyright (C) Bas Blokzijl - All rights reserved.

// Copying triggers and lines, also to another map, and showing which triggers use one thing of the map.

#include "WorldBuilderTriggerEditor.h"

#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderObjectiveTrigger.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderTriggerLog.h"
#include "WorldBuilderMissionEditor.h"
#include "WorldBuilderTriggerChoices.h"

#define LOCTEXT_NAMESPACE "WorldBuilderTriggerEditorClipboard"

void FWorldBuilderTriggerEditor::UseClipboard(const TSharedRef<FWorldBuilderTriggerClipboard>& Clipboard,
                                              const TSharedRef<FWorldBuilderDocument>& Map)
{
	M_Clipboard = Clipboard;
	M_Clipboard->EnterMap(Map);
}

bool FWorldBuilderTriggerEditor::Copy()
{
	const FWorldBuilderTrigger* const Trigger = GetTrigger();
	const TArray<FWorldBuilderStatement> Lines = ListChosenLines();
	if (not Trigger || (GetStatement() && Lines.IsEmpty()))
	{
		return false;
	}
	if (Lines.IsEmpty())
	{
		M_Clipboard->Take(*Trigger, M_Document->Mission);
		return true;
	}
	M_Clipboard->Take(Lines, M_Document->Mission);
	return true;
}

bool FWorldBuilderTriggerEditor::Cut()
{
	return Copy() && DeleteSelected();
}

bool FWorldBuilderTriggerEditor::GetCanPaste() const
{
	return M_Clipboard->GetTrigger().IsSet() || GetCanInsert(M_Clipboard->GetLines());
}

void FWorldBuilderTriggerEditor::FollowObjectives()
{
	if (not M_Document)
	{
		return;
	}
	M_Clipboard->Follow(M_Document->Mission);
	if (M_Log.IsValid() && M_Log->GetIsOf(*M_Document))
	{
		M_Log->Follow(M_Document->Mission);
	}
}

bool FWorldBuilderTriggerEditor::Paste()
{
	if (not M_Document)
	{
		return false;
	}
	if (M_Clipboard->GetTrigger().IsSet())
	{
		return PasteTrigger();
	}
	TArray<FWorldBuilderStatement> Lines = M_Clipboard->GetLines();
	const TArray<FWorldBuilderVariable> NewVariables = M_Clipboard->FitVariables(M_Document->Mission.Variables, Lines);
	return InsertStatements(LOCTEXT("PasteStatement", "Paste a line of a trigger"), Lines, NewVariables);
}

bool FWorldBuilderTriggerEditor::PasteTrigger()
{
	FWorldBuilderTrigger Trigger = M_Clipboard->GetTrigger().GetValue();
	const TArray<FWorldBuilderVariable> NewVariables = M_Clipboard->FitVariables(M_Document->Mission.Variables, Trigger);
	if (not M_Clipboard->GetIsFromOtherMap())
	{
		const FString Name = FText::Format(LOCTEXT("CopyName", "{0} (copy)"), FText::FromString(Trigger.Name)).ToString();
		Trigger.Name = Name.Left(WorldBuilderTriggerLimits::MaxNameLength);
	}
	// What named the trigger itself means the copy now.
	const int32 OldId = Trigger.Id;
	const int32 NewId = WorldBuilderTriggers::GetFreeId(M_Document->Mission);
	Trigger.ForEachStatement([OldId, NewId](FWorldBuilderStatement& Statement)
	{
		Statement.TriggerId = Statement.TriggerId == OldId ? NewId : Statement.TriggerId;
	});
	// Only a trigger that was cut can have its objective back.
	const bool bIsTaken = WorldBuilderObjectiveTriggers::FindFor(M_Document->Mission, Trigger.Objective) != nullptr;
	Trigger.Objective = bIsTaken ? INDEX_NONE : Trigger.Objective;
	constexpr bool bFindsObjectives = false;
	return InsertTriggers(LOCTEXT("PasteTrigger", "Paste trigger"), {Trigger}, bFindsObjectives, NewVariables);
}

void FWorldBuilderTriggerEditor::AddNeededVariables(const FText& Label, const TArray<FWorldBuilderVariable>& NewVariables)
{
	if (NewVariables.IsEmpty())
	{
		return;
	}
	// What needs them follows, and closes the step of undo.
	constexpr bool bIsFinal = false;
	M_MissionEditor->Edit(Label, [&NewVariables](FWorldBuilderMission& Mission) { Mission.Variables.Append(NewVariables); }, bIsFinal);
}

// ------------------------------------------------------------------------------------------------------------ Uses

void FWorldBuilderTriggerEditor::ShowUses(const FWorldBuilderTriggerUse& Use)
{
	M_Use = Use;
	M_UseObjectives = M_Document ? M_Document->Mission.Objectives.Num() : 0;
}

TOptional<FWorldBuilderTriggerUse> FWorldBuilderTriggerEditor::GetUse() const
{
	if (not M_Use.IsSet() || not M_Document || not M_Catalog.IsValid())
	{
		return {};
	}
	const bool bIsMoved = M_Use->Field == EWorldBuilderField::Objective && M_Document->Mission.Objectives.Num() != M_UseObjectives;
	const bool bIsThere = not bIsMoved && WorldBuilderTriggerChoices::GetFits(*M_Document, *M_Catalog, M_Use->Field, M_Use->Key);
	return bIsThere ? M_Use : TOptional<FWorldBuilderTriggerUse>();
}

#undef LOCTEXT_NAMESPACE
