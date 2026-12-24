// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderTriggerEditor.h"

#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderBlocks.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderObjectiveTrigger.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderOwnedObjects.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatementTable.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderVariableText.h"
#include "WorldBuilderMissionEditor.h"
#include "WorldBuilderTriggerChoices.h"
#include "WorldBuilderTriggerTemplates.h"

#define LOCTEXT_NAMESPACE "WorldBuilderTriggerEditor"

namespace WorldBuilderTriggerEditorPrivate
{
	using ERole = EWorldBuilderStatementRole;
	using EFocus = EWorldBuilderTriggerFocus;

	int32 FindIndex(const FWorldBuilderMission& Mission, const int32 Id)
	{
		return Mission.Triggers.IndexOfByPredicate([Id](const FWorldBuilderTrigger& Trigger) { return Trigger.Id == Id; });
	}

	int32 FindFolder(const FWorldBuilderMission& Mission, const int32 Id)
	{
		return Mission.TriggerFolders.IndexOfByPredicate([Id](const FWorldBuilderTriggerFolder& Folder) { return Folder.Id == Id; });
	}

	/** @return The place of the one objective that only the longer list has, or INDEX_NONE when they differ in another way. */
	int32 FindExtra(const TArray<FWorldBuilderObjective>& Longer, const TArray<FWorldBuilderObjective>& Shorter)
	{
		if (Longer.Num() != Shorter.Num() + 1)
		{
			return INDEX_NONE;
		}
		int32 Extra = 0;
		while (Extra < Shorter.Num() && Longer[Extra] == Shorter[Extra])
		{
			++Extra;
		}
		for (int32 Index = Extra; Index < Shorter.Num(); ++Index)
		{
			if (not (Longer[Index + 1] == Shorter[Index]))
			{
				return INDEX_NONE;
			}
		}
		return Extra;
	}
}

void FWorldBuilderTriggerEditor::Begin(FWorldBuilderMissionEditor& MissionEditor, FWorldBuilderDocument& Document,
                                       const UWorldBuilderCatalog& Catalog)
{
	M_MissionEditor = &MissionEditor;
	M_Document = &Document;
	M_Catalog = &Catalog;
	// What was copied names things of the other map.
	M_CopiedTrigger.Reset();
	M_CopiedLines.Reset();
	M_View = EWorldBuilderTriggerView::Screen;
	SelectNothing();
	if (not Document.Mission.Triggers.IsEmpty())
	{
		SelectTrigger(Document.Mission.Triggers[0].Id);
	}
}

// -------------------------------------------------------------------------------------------------------- Choosing

void FWorldBuilderTriggerEditor::SelectNothing()
{
	M_FolderId = INDEX_NONE;
	M_TriggerId = INDEX_NONE;
	M_VariableId = INDEX_NONE;
	M_Place = FWorldBuilderStatementPlace();
}

void FWorldBuilderTriggerEditor::SelectFolder(const int32 Id)
{
	FinishEdit();
	SelectNothing();
	M_FolderId = Id;
}

void FWorldBuilderTriggerEditor::SelectTrigger(const int32 Id)
{
	FinishEdit();
	SelectNothing();
	M_TriggerId = Id;
}

void FWorldBuilderTriggerEditor::SelectStatement(const FWorldBuilderStatementPlace& Place)
{
	FinishEdit();
	M_Place = Place;
}

EWorldBuilderTriggerFocus FWorldBuilderTriggerEditor::GetFocus() const
{
	using namespace WorldBuilderTriggerEditorPrivate;
	if (GetStatement())
	{
		return EFocus::Statement;
	}
	if (GetTrigger())
	{
		return EFocus::Trigger;
	}
	if (GetVariable())
	{
		return EFocus::Variable;
	}
	return GetSelectedFolder() != INDEX_NONE ? EFocus::Folder : EFocus::Nothing;
}

int32 FWorldBuilderTriggerEditor::GetSelectedFolder() const
{
	const bool bIsThere = M_Document && WorldBuilderTriggerEditorPrivate::FindFolder(M_Document->Mission, M_FolderId) != INDEX_NONE;
	return bIsThere ? M_FolderId : INDEX_NONE;
}

const FWorldBuilderTrigger* FWorldBuilderTriggerEditor::GetTrigger() const
{
	return M_Document ? WorldBuilderTriggers::Find(M_Document->Mission, M_TriggerId) : nullptr;
}

const FWorldBuilderStatement* FWorldBuilderTriggerEditor::GetStatement() const
{
	const FWorldBuilderTrigger* const Trigger = GetTrigger();
	const bool bIsThere = Trigger && Trigger->GetStatements(M_Place.Role, M_Place.Part).IsValidIndex(M_Place.Index);
	return bIsThere ? &Trigger->GetStatements(M_Place.Role, M_Place.Part)[M_Place.Index] : nullptr;
}

// -------------------------------------------------------------------------------------------------------- Changing

void FWorldBuilderTriggerEditor::FinishEdit()
{
	if (M_MissionEditor)
	{
		M_MissionEditor->FinishEdit();
	}
}

void FWorldBuilderTriggerEditor::EditTrigger(const FText& Label, const TFunctionRef<void(FWorldBuilderTrigger&)> Change,
                                             const bool bIsFinal)
{
	const int32 Id = M_TriggerId;
	if (not GetTrigger())
	{
		return;
	}
	M_MissionEditor->Edit(Label, [Id, &Change](FWorldBuilderMission& Mission)
	{
		Change(Mission.Triggers[WorldBuilderTriggerEditorPrivate::FindIndex(Mission, Id)]);
	}, bIsFinal);
}

void FWorldBuilderTriggerEditor::EditStatement(const FText& Label, const TFunctionRef<void(FWorldBuilderStatement&)> Change,
                                               const bool bIsFinal)
{
	if (not GetStatement())
	{
		return;
	}
	const FWorldBuilderStatementPlace Place = M_Place;
	EditTrigger(Label, [&Place, &Change](FWorldBuilderTrigger& Trigger)
	{
		FWorldBuilderStatement& Statement = Trigger.GetStatements(Place.Role, Place.Part)[Place.Index];
		Change(Statement);
		WorldBuilderStatements::KeepWithinLimits(Statement);
	}, bIsFinal);
}

bool FWorldBuilderTriggerEditor::AddFolder()
{
	if (not M_Document || M_Document->Mission.TriggerFolders.Num() >= WorldBuilderTriggerLimits::MaxFolders)
	{
		return false;
	}
	FinishEdit();
	FWorldBuilderTriggerFolder Folder;
	Folder.Id = WorldBuilderTriggers::GetFreeFolderId(M_Document->Mission);
	Folder.Name = FText::Format(LOCTEXT("NewFolder", "Folder {0}"), Folder.Id).ToString();
	M_MissionEditor->Edit(LOCTEXT("AddFolder", "Add folder"), [&Folder](FWorldBuilderMission& Mission)
	{
		Mission.TriggerFolders.Add(Folder);
	});
	SelectFolder(Folder.Id);
	return true;
}

int32 FWorldBuilderTriggerEditor::GetFolderForNew() const
{
	const FWorldBuilderTrigger* const Trigger = GetTrigger();
	return Trigger ? Trigger->FolderId : GetSelectedFolder();
}

bool FWorldBuilderTriggerEditor::InsertTriggers(const FText& Label, TArray<FWorldBuilderTrigger> Triggers, const bool bFindsObjectives)
{
	const bool bFits = M_Document && M_Document->Mission.Triggers.Num() + Triggers.Num() <= WorldBuilderTriggerLimits::MaxTriggers;
	if (not bFits || Triggers.IsEmpty())
	{
		return false;
	}
	FinishEdit();
	const int32 FolderId = GetFolderForNew();
	const int32 Chosen = WorldBuilderTriggerEditorPrivate::FindIndex(M_Document->Mission, M_TriggerId);
	int32 FirstId = INDEX_NONE;
	M_MissionEditor->Edit(Label, [&](FWorldBuilderMission& Mission)
	{
		int32 Index = Chosen == INDEX_NONE ? Mission.Triggers.Num() : Chosen + 1;
		for (FWorldBuilderTrigger& Trigger : Triggers)
		{
			Trigger.Id = WorldBuilderTriggers::GetFreeId(Mission);
			Trigger.FolderId = FolderId;
			Trigger.Objective = bFindsObjectives && Trigger.bIsForObjective ? WorldBuilderObjectiveTriggers::TakeFreeObjective(Mission)
			                                                                : Trigger.Objective;
			FirstId = FirstId == INDEX_NONE ? Trigger.Id : FirstId;
			Mission.Triggers.Insert(Trigger, Index++);
		}
	});
	SelectTrigger(FirstId);
	return true;
}

bool FWorldBuilderTriggerEditor::AddTrigger()
{
	if (not M_Document)
	{
		return false;
	}
	FWorldBuilderTrigger Trigger;
	Trigger.Name = FText::Format(LOCTEXT("NewTrigger", "Trigger {0}"), WorldBuilderTriggers::GetFreeId(M_Document->Mission)).ToString();
	return InsertTriggers(LOCTEXT("AddTrigger", "Add trigger"), {Trigger});
}

bool FWorldBuilderTriggerEditor::AddTemplate(const EWorldBuilderTriggerTemplate Template)
{
	constexpr bool bFindsObjectives = true;
	return InsertTriggers(LOCTEXT("AddTemplate", "Add triggers from a template"),
	                      WorldBuilderTriggerTemplates::MakeTriggers(Template, [this](const EWorldBuilderStatementKind Kind)
	                      {
		                      return MakeStatement(Kind);
	                      }), bFindsObjectives);
}

FWorldBuilderStatement FWorldBuilderTriggerEditor::MakeStatement(const EWorldBuilderStatementKind Kind) const
{
	FWorldBuilderStatement Statement = WorldBuilderStatements::Make(Kind);
	if (not M_Document || not M_Catalog.IsValid())
	{
		return Statement;
	}
	WorldBuilderStatements::ForEachKey(Statement, [this, Kind](const EWorldBuilderField Field, int32& Key)
	{
		TArray<FWorldBuilderTriggerChoice> Choices = WorldBuilderTriggerChoices::List(*M_Document, *M_Catalog, Field);
		const FWorldBuilderTrigger* const Chosen = GetTrigger();
		const int32 OwnObjective = Chosen && Chosen->bIsForObjective ? Chosen->Objective : INDEX_NONE;
		Choices.RemoveAll([this, Field, OwnObjective](const FWorldBuilderTriggerChoice& Choice)
		{
			// A trigger that waits for itself or runs itself is never what the player wants.
			return (Field == EWorldBuilderField::Trigger && Choice.Key == M_TriggerId)
				|| (Field == EWorldBuilderField::Objective && Choice.Key == OwnObjective);
		});
		if (Choices.IsEmpty())
		{
			Key = Chosen && WorldBuilderTriggerChoices::GetOffersCause(*Chosen, Kind, Field) ? WorldBuilderFields::Cause : Key;
			return;
		}
		// The first objectives are the ones that the match begins with.
		Key = Kind == EWorldBuilderStatementKind::StartObjective ? Choices.Last().Key : Choices[0].Key;
		const FWorldBuilderTriggerChoice* const Fitting = Choices.FindByPredicate([this, Kind](const FWorldBuilderTriggerChoice& Choice)
		{
			const FWorldBuilderMission& Mission = M_Document->Mission;
			const FWorldBuilderGroup* const Group = Mission.FindGroup(Choice.Key);
			return (Kind == EWorldBuilderStatementKind::AddObjectiveTime && Mission.Objectives[Choice.Key].GetCountsTime())
				|| (Kind == EWorldBuilderStatementKind::ShowRoute && Group && Group->GetHasWay());
		});
		Key = Fitting ? Fitting->Key : Key;
		if (Field != EWorldBuilderField::Target)
		{
			return;
		}
		// A force that comes later may be the one that the same trigger sends.
		const FWorldBuilderTriggerChoice* const Standing = Choices.FindByPredicate([this](const FWorldBuilderTriggerChoice& Choice)
		{
			const FWorldBuilderGroup* const Group = M_Document->Mission.FindGroup(Choice.Key);
			return not Group || Group->GetCanBeTarget();
		});
		Key = Standing ? Standing->Key : Key;
		const FWorldBuilderTriggerChoice* const Building = Choices.FindByPredicate([this](const FWorldBuilderTriggerChoice& Choice)
		{
			return M_Document->FindObject(Choice.Key) && WorldBuilderOwnedObjects::GetFitsObjective(
				*M_Document, *M_Catalog, Choice.Key, EWorldBuilderObjectiveKind::Destroy);
		});
		// What has to be destroyed is most often a building of the enemy.
		Key = Building && Kind == EWorldBuilderStatementKind::TargetIsDestroyed ? Building->Key : Key;
	});
	if (WorldBuilderStatements::Get(Kind).FindField(EWorldBuilderField::Unit))
	{
		constexpr bool bIsForPlayer = true;
		const FWorldBuilderUnitEntry* const Unit = M_Catalog->FindFirstUnit(bIsForPlayer);
		Statement.UnitId = Unit ? Unit->Id : NAME_None;
	}
	return Statement;
}

void FWorldBuilderTriggerEditor::Rename(const FString& Name, const bool bIsFinal)
{
	if (GetVariable())
	{
		RenameVariable(Name, bIsFinal);
		return;
	}
	const FString Short = Name.Left(WorldBuilderTriggerLimits::MaxNameLength);
	if (GetTrigger())
	{
		EditTrigger(LOCTEXT("RenameTrigger", "Name of the trigger"), [&Short](FWorldBuilderTrigger& Trigger) { Trigger.Name = Short; },
		            bIsFinal);
		return;
	}
	const int32 Id = GetSelectedFolder();
	if (Id == INDEX_NONE)
	{
		return;
	}
	M_MissionEditor->Edit(LOCTEXT("RenameFolder", "Name of the folder"), [Id, &Short](FWorldBuilderMission& Mission)
	{
		Mission.TriggerFolders[WorldBuilderTriggerEditorPrivate::FindFolder(Mission, Id)].Name = Short;
	}, bIsFinal);
}

bool FWorldBuilderTriggerEditor::ToggleEnabled()
{
	FinishEdit();
	switch (GetFocus())
	{
	case EWorldBuilderTriggerFocus::Statement:
		if (WorldBuilderBlocks::GetIsInnerMark(GetStatement()->Kind))
		{
			return false;
		}
		EditStatement(LOCTEXT("ToggleStatement", "Turn a line on or off"), [](FWorldBuilderStatement& Statement)
		{
			Statement.bIsEnabled = not Statement.bIsEnabled;
		});
		return true;
	case EWorldBuilderTriggerFocus::Trigger:
		EditTrigger(LOCTEXT("ToggleTrigger", "Turn a trigger on or off"), [](FWorldBuilderTrigger& Trigger)
		{
			Trigger.bIsEnabled = not Trigger.bIsEnabled;
		});
		return true;
	default:
		return false;
	}
}

bool FWorldBuilderTriggerEditor::ToggleInitiallyOn()
{
	if (not GetTrigger())
	{
		return false;
	}
	FinishEdit();
	EditTrigger(LOCTEXT("ToggleInitially", "Whether the trigger is on at the start"), [](FWorldBuilderTrigger& Trigger)
	{
		Trigger.bIsInitiallyOn = not Trigger.bIsInitiallyOn;
	});
	return true;
}

// ------------------------------------------------------------------------------------------------ Deleting, moving

bool FWorldBuilderTriggerEditor::DeleteSelected()
{
	FinishEdit();
	switch (GetFocus())
	{
	case EWorldBuilderTriggerFocus::Statement: return DeleteStatement();
	case EWorldBuilderTriggerFocus::Trigger: return DeleteTrigger();
	case EWorldBuilderTriggerFocus::Folder: return DeleteFolder();
	case EWorldBuilderTriggerFocus::Variable: return DeleteVariable();
	default: return false;
	}
}

bool FWorldBuilderTriggerEditor::DeleteTrigger()
{
	const int32 Index = WorldBuilderTriggerEditorPrivate::FindIndex(M_Document->Mission, M_TriggerId);
	// What names the trigger becomes empty, like everything that names something that is gone.
	M_MissionEditor->Edit(LOCTEXT("DeleteTrigger", "Delete trigger"), [Index](FWorldBuilderMission& Mission)
	{
		Mission.Triggers.RemoveAt(Index);
	});
	const TArray<FWorldBuilderTrigger>& Left = M_Document->Mission.Triggers;
	SelectTrigger(Left.IsEmpty() ? INDEX_NONE : Left[FMath::Min(Index, Left.Num() - 1)].Id);
	return true;
}

bool FWorldBuilderTriggerEditor::DeleteFolder()
{
	const int32 Id = GetSelectedFolder();
	// Its triggers move out of it.
	M_MissionEditor->Edit(LOCTEXT("DeleteFolder", "Delete folder"), [Id](FWorldBuilderMission& Mission)
	{
		Mission.TriggerFolders.RemoveAt(WorldBuilderTriggerEditorPrivate::FindFolder(Mission, Id));
	});
	SelectNothing();
	return true;
}

bool FWorldBuilderTriggerEditor::MoveSelected(const int32 Step)
{
	FinishEdit();
	switch (GetFocus())
	{
	case EWorldBuilderTriggerFocus::Statement: return MoveStatement(Step);
	case EWorldBuilderTriggerFocus::Trigger: return MoveTrigger(Step);
	case EWorldBuilderTriggerFocus::Folder: return MoveFolder(Step);
	case EWorldBuilderTriggerFocus::Variable: return MoveVariable(Step);
	default: return false;
	}
}

bool FWorldBuilderTriggerEditor::MoveTrigger(const int32 Step)
{
	const TArray<FWorldBuilderTrigger>& Triggers = M_Document->Mission.Triggers;
	const int32 From = WorldBuilderTriggerEditorPrivate::FindIndex(M_Document->Mission, M_TriggerId);
	// The list shows the triggers of one folder together.
	int32 To = From + Step;
	while (Triggers.IsValidIndex(To) && Triggers[To].FolderId != Triggers[From].FolderId)
	{
		To += Step;
	}
	if (not Triggers.IsValidIndex(To) || Step == 0)
	{
		return false;
	}
	M_MissionEditor->Edit(LOCTEXT("MoveTrigger", "Move trigger"), [From, To](FWorldBuilderMission& Mission)
	{
		Mission.Triggers.Swap(From, To);
	});
	return true;
}

bool FWorldBuilderTriggerEditor::MoveFolder(const int32 Step)
{
	const int32 From = WorldBuilderTriggerEditorPrivate::FindFolder(M_Document->Mission, M_FolderId);
	const int32 To = From + Step;
	if (not M_Document->Mission.TriggerFolders.IsValidIndex(To))
	{
		return false;
	}
	M_MissionEditor->Edit(LOCTEXT("MoveFolder", "Move folder"), [From, To](FWorldBuilderMission& Mission)
	{
		Mission.TriggerFolders.Swap(From, To);
	});
	return true;
}

// ------------------------------------------------------------------------------------------------------- Clipboard

bool FWorldBuilderTriggerEditor::Copy()
{
	const FWorldBuilderTrigger* const Trigger = GetTrigger();
	const TArray<FWorldBuilderStatement> Lines = ListChosenLines();
	if (not Trigger || (GetStatement() && Lines.IsEmpty()))
	{
		return false;
	}
	M_CopiedLines = Lines;
	M_CopiedTrigger.Reset();
	M_CopiedObjectives = M_Document->Mission.Objectives;
	if (not Lines.IsEmpty())
	{
		return true;
	}
	M_CopiedTrigger = *Trigger;
	return true;
}

bool FWorldBuilderTriggerEditor::Cut()
{
	return Copy() && DeleteSelected();
}

bool FWorldBuilderTriggerEditor::GetCanPaste() const
{
	return M_CopiedTrigger.IsSet() || GetCanInsert(M_CopiedLines);
}

void FWorldBuilderTriggerEditor::FollowObjectives()
{
	const bool bHasCopy = M_CopiedTrigger.IsSet() || not M_CopiedLines.IsEmpty();
	if (not M_Document || not bHasCopy)
	{
		return;
	}
	ForgetCopiedVariables();
	const TArray<FWorldBuilderObjective> Before = MoveTemp(M_CopiedObjectives);
	const TArray<FWorldBuilderObjective>& Now = M_Document->Mission.Objectives;
	M_CopiedObjectives = Now;
	if (Before.Num() == Now.Num())
	{
		return;
	}
	const bool bIsGone = Now.Num() < Before.Num();
	const int32 Changed = bIsGone ? WorldBuilderTriggerEditorPrivate::FindExtra(Before, Now)
	                              : WorldBuilderTriggerEditorPrivate::FindExtra(Now, Before);
	const auto Follow = [bIsGone, Changed](int32& Objective)
	{
		// An empty value is better than another objective.
		const bool bIsLost = Changed == INDEX_NONE || (bIsGone && Objective == Changed);
		const int32 Step = Objective >= Changed ? (bIsGone ? -1 : 1) : 0;
		Objective = Objective == INDEX_NONE || bIsLost ? INDEX_NONE : Objective + Step;
	};
	for (FWorldBuilderStatement& Line : M_CopiedLines)
	{
		Follow(Line.Objective);
	}
	if (M_CopiedTrigger.IsSet())
	{
		M_CopiedTrigger->ForEachStatement([&Follow](FWorldBuilderStatement& Statement) { Follow(Statement.Objective); });
		Follow(M_CopiedTrigger->Objective);
	}
}

void FWorldBuilderTriggerEditor::ForgetCopiedVariables()
{
	const TArray<FWorldBuilderVariable>& Variables = M_Document->Mission.Variables;
	const auto Forget = [&Variables](FWorldBuilderStatement& Line)
	{
		Line.VariableId = WorldBuilderVariables::Find(Variables, Line.VariableId) ? Line.VariableId : INDEX_NONE;
		WorldBuilderVariableTexts::ForgetMissing(Line.Text, Variables);
	};
	for (FWorldBuilderStatement& Line : M_CopiedLines)
	{
		Forget(Line);
	}
	if (M_CopiedTrigger.IsSet())
	{
		M_CopiedTrigger->ForEachStatement(Forget);
	}
}

bool FWorldBuilderTriggerEditor::Paste()
{
	if (not M_CopiedLines.IsEmpty())
	{
		return InsertStatements(LOCTEXT("PasteStatement", "Paste a line of a trigger"), M_CopiedLines);
	}
	if (not M_CopiedTrigger.IsSet())
	{
		return false;
	}
	FWorldBuilderTrigger Trigger = M_CopiedTrigger.GetValue();
	const FString Name = FText::Format(LOCTEXT("CopyName", "{0} (copy)"), FText::FromString(Trigger.Name)).ToString();
	Trigger.Name = Name.Left(WorldBuilderTriggerLimits::MaxNameLength);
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
	return InsertTriggers(LOCTEXT("PasteTrigger", "Paste trigger"), {Trigger});
}

#undef LOCTEXT_NAMESPACE
