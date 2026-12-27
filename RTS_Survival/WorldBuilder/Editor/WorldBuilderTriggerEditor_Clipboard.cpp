// Copyright (C) Bas Blokzijl - All rights reserved.

// Copying triggers and lines, also to another map, and showing which triggers use one thing of the map.

#include "WorldBuilderTriggerEditor.h"

#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderRosters.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderObjectiveTrigger.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatementTable.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderTextCut.h"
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
	M_Clipboard->Take(Lines, M_Document->Mission, Trigger->Id);
	return true;
}

bool FWorldBuilderTriggerEditor::Cut()
{
	const bool bIsCopied = Copy();
	// The copy has the whole line, also while a step of one of its numbers is chosen.
	SelectStep(INDEX_NONE);
	return bIsCopied && DeleteSelected();
}

bool FWorldBuilderTriggerEditor::Duplicate()
{
	const TSharedRef<FWorldBuilderTriggerClipboard> Kept = M_Clipboard;
	M_Clipboard = MakeShared<FWorldBuilderTriggerClipboard>();
	const bool bIsDone = Copy() && Paste();
	M_Clipboard = Kept;
	// The change went past it.
	FollowObjectives();
	return bIsDone;
}

bool FWorldBuilderTriggerEditor::GetCanPaste() const
{
	if (M_Clipboard->GetTrigger().IsSet())
	{
		return M_Document && M_Document->Mission.Triggers.Num() < WorldBuilderTriggerLimits::MaxTriggers;
	}
	return GetCanInsert(M_Clipboard->GetLines());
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
	const FWorldBuilderTrigger* const Trigger = GetTrigger();
	const int32 OwnId = Trigger && M_Clipboard->GetIsFromOtherMap() ? Trigger->Id : INDEX_NONE;
	for (FWorldBuilderStatement& Line : Lines)
	{
		FitEnemyUnit(Line);
		WorldBuilderStatements::ForEachKey(Line, [OwnId](const EWorldBuilderField Field, int32& Key)
		{
			// Of another map only the trigger itself is left: here that is the one that gets the lines.
			const bool bIsItself = Field == EWorldBuilderField::Trigger && Key != INDEX_NONE && not WorldBuilderFields::GetIsOfMatch(Field, Key);
			Key = bIsItself && OwnId != INDEX_NONE ? OwnId : Key;
		});
	}
	return InsertStatements(LOCTEXT("PasteStatement", "Paste a line of a trigger"), Lines, NewVariables,
	                        Trigger && not M_Clipboard->GetIsFrom(*Trigger));
}

void FWorldBuilderTriggerEditor::FitEnemyUnit(FWorldBuilderStatement& Line) const
{
	if (M_Catalog.IsValid())
	{
		(void)WorldBuilderRosters::FitEnemyUnits(Line, *M_Catalog, M_Document->Mission.EnemyAI.Faction);
	}
}

bool FWorldBuilderTriggerEditor::PasteTrigger()
{
	FWorldBuilderTrigger Trigger = M_Clipboard->GetTrigger().GetValue();
	const TArray<FWorldBuilderVariable> NewVariables = M_Clipboard->FitVariables(M_Document->Mission.Variables, Trigger);
	if (not M_Clipboard->GetIsFromOtherMap())
	{
		const auto MakeCopyName = [](const FString& Name)
		{
			return FText::Format(LOCTEXT("CopyName", "{0} (copy)"), FText::FromString(Name)).ToString();
		};
		// Of a long name the end goes, not the word that tells the two apart.
		const int32 Room = FMath::Max(WorldBuilderTriggerLimits::MaxNameLength - MakeCopyName(FString()).Len(), 0);
		Trigger.Name = WorldBuilderTextCut::Left(MakeCopyName(WorldBuilderTextCut::Left(Trigger.Name, Room)),
		                                         WorldBuilderTriggerLimits::MaxNameLength);
	}
	// What named the trigger itself means the copy now.
	const int32 OldId = Trigger.Id;
	const int32 NewId = WorldBuilderTriggers::GetFreeId(M_Document->Mission);
	Trigger.ForEachStatement([this, OldId, NewId](FWorldBuilderStatement& Statement)
	{
		FitEnemyUnit(Statement);
		// Also in its calculated numbers.
		WorldBuilderStatements::ForEachKey(Statement, [OldId, NewId](const EWorldBuilderField Field, int32& Key)
		{
			Key = Field == EWorldBuilderField::Trigger && Key == OldId ? NewId : Key;
		});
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

void FWorldBuilderTriggerEditor::ForgetUseOfObjectives()
{
	if (M_Use.IsSet() && M_Use->Field == EWorldBuilderField::Objective)
	{
		M_Use.Reset();
	}
}

TOptional<FWorldBuilderTriggerUse> FWorldBuilderTriggerEditor::GetUse() const
{
	if (not M_Use.IsSet() || not M_Document || not M_Catalog.IsValid())
	{
		return {};
	}
	const bool bIsMoved = M_Use->Field == EWorldBuilderField::Objective && M_Document->Mission.Objectives.Num() != M_UseObjectives;
	const bool bIsThere = not bIsMoved && WorldBuilderTriggerSearch::Describe(*M_Document, *M_Catalog, *M_Use).Key == M_Use->Key;
	return bIsThere ? M_Use : TOptional<FWorldBuilderTriggerUse>();
}

#undef LOCTEXT_NAMESPACE
