// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderTriggerEditor.h"

#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderRosters.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderBlocks.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderObjectiveTrigger.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderOwnedObjects.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderOwnIds.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatementTable.h"
#include "WorldBuilderFollow.h"
#include "WorldBuilderMissionEditor.h"
#include "WorldBuilderTriggerChoices.h"
#include "WorldBuilderTriggerTemplates.h"
#include "WorldBuilderUnknownValues.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderTextCut.h"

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
}

void FWorldBuilderTriggerEditor::Begin(FWorldBuilderMissionEditor& MissionEditor, FWorldBuilderDocument& Document,
                                       const UWorldBuilderCatalog& Catalog)
{
	M_MissionEditor = &MissionEditor;
	M_Document = &Document;
	M_Catalog = &Catalog;
	// What was copied names things of the other map; UseClipboard gives one that knows about that.
	M_Clipboard = MakeShared<FWorldBuilderTriggerClipboard>();
	M_Log.Reset();
	M_Use.Reset();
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
	M_Step = INDEX_NONE;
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
	M_Step = INDEX_NONE;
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
	const FWorldBuilderStatement* const Line = GetLine();
	return Line && Line->Numbers.IsValidIndex(M_Step) ? &Line->Numbers[M_Step].Source : Line;
}

const FWorldBuilderStatement* FWorldBuilderTriggerEditor::GetLine() const
{
	const FWorldBuilderTrigger* const Trigger = GetTrigger();
	const bool bIsThere = Trigger && Trigger->GetStatements(M_Place.Role, M_Place.Part).IsValidIndex(M_Place.Index);
	return bIsThere ? &Trigger->GetStatements(M_Place.Role, M_Place.Part)[M_Place.Index] : nullptr;
}

void FWorldBuilderTriggerEditor::FollowLine(const FWorldBuilderMission& Before)
{
	const FWorldBuilderTrigger* const Old = WorldBuilderTriggers::Find(Before, M_TriggerId);
	const FWorldBuilderTrigger* const Now = GetTrigger();
	if (not Old || not Now || M_Place.Index == INDEX_NONE)
	{
		return;
	}
	const TArray<FWorldBuilderStatement>& OldLines = Old->GetStatements(M_Place.Role, M_Place.Part);
	const TArray<FWorldBuilderStatement>& Lines = Now->GetStatements(M_Place.Role, M_Place.Part);
	const int32 Line = WorldBuilderFollow::Find(OldLines, Lines, M_Place.Index);
	const bool bHasBoth = OldLines.IsValidIndex(M_Place.Index) && Lines.IsValidIndex(Line);
	M_Step = bHasBoth ? WorldBuilderFollow::Find(OldLines[M_Place.Index].Numbers, Lines[Line].Numbers, M_Step) : INDEX_NONE;
	M_Place.Index = Line;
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
	EditLine(Label, [Step = GetStep(), &Change](FWorldBuilderStatement& Line)
	{
		Change(Line.Numbers.IsValidIndex(Step) ? Line.Numbers[Step].Source : Line);
	}, bIsFinal);
}

void FWorldBuilderTriggerEditor::EditLine(const FText& Label, const TFunctionRef<void(FWorldBuilderStatement&)> Change,
                                          const bool bIsFinal)
{
	if (not GetLine())
	{
		return;
	}
	const FWorldBuilderStatementPlace Place = M_Place;
	EditTrigger(Label, [&Place, &Change](FWorldBuilderTrigger& Trigger)
	{
		FWorldBuilderStatement& Statement = Trigger.GetStatements(Place.Role, Place.Part)[Place.Index];
		Change(Statement);
		WorldBuilderStatements::KeepWithinLimits(Statement);
		WorldBuilderUnknownValues::ForgetUnused(Statement);
		if (WorldBuilderOwnIds::GetNamesOwn(Statement))
		{
			// Until now the other line may have had no number.
			WorldBuilderOwnIds::Give(Trigger);
		}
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

bool FWorldBuilderTriggerEditor::InsertTriggers(const FText& Label, TArray<FWorldBuilderTrigger> Triggers, const bool bFindsObjectives,
                                                const TArray<FWorldBuilderVariable>& NewVariables)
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
	AddNeededVariables(Label, NewVariables);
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
	Trigger.MaxRuns = WorldBuilderTriggerLimits::NoMaxRuns;
	Trigger.Name = FText::Format(LOCTEXT("NewTrigger", "Trigger {0}"), WorldBuilderTriggers::GetFreeId(M_Document->Mission)).ToString();
	return InsertTriggers(LOCTEXT("AddTrigger", "Add trigger"), {Trigger});
}

bool FWorldBuilderTriggerEditor::AddTriggerForLine()
{
	const FWorldBuilderStatement* const Statement = GetStatement();
	const bool bHasField = Statement && WorldBuilderStatements::Get(Statement->Kind).FindField(EWorldBuilderField::Trigger);
	if (not bHasField || M_Document->Mission.Triggers.Num() >= WorldBuilderTriggerLimits::MaxTriggers)
	{
		return false;
	}
	FinishEdit();
	FWorldBuilderTrigger Trigger;
	Trigger.MaxRuns = WorldBuilderTriggerLimits::NoMaxRuns;
	Trigger.Id = WorldBuilderTriggers::GetFreeId(M_Document->Mission);
	Trigger.Name = FText::Format(LOCTEXT("NewTrigger", "Trigger {0}"), Trigger.Id).ToString();
	Trigger.FolderId = GetTrigger()->FolderId;
	const int32 Place = M_Document->Mission.Triggers.IndexOfByPredicate([this](const FWorldBuilderTrigger& Each) { return Each.Id == M_TriggerId; }) + 1;
	constexpr bool bIsFinal = false;
	// Both are one step of undo.
	M_MissionEditor->Edit(LOCTEXT("AddTrigger", "Add trigger"), [&Trigger, Place](FWorldBuilderMission& Mission)
	{
		Mission.Triggers.Insert(Trigger, Place);
	}, bIsFinal);
	EditStatement(LOCTEXT("AddTrigger", "Add trigger"), [&Trigger](FWorldBuilderStatement& Changed) { Changed.TriggerId = Trigger.Id; });
	return true;
}

bool FWorldBuilderTriggerEditor::GetHasRoomForTemplate(const EWorldBuilderTriggerTemplate Template) const
{
	const TArray<FWorldBuilderTrigger> Triggers = WorldBuilderTriggerTemplates::MakeTriggers(Template, [](const EWorldBuilderStatementKind Kind)
	{
		return WorldBuilderStatements::Make(Kind);
	});
	const bool bNeedsObjective = Triggers.ContainsByPredicate([](const FWorldBuilderTrigger& Trigger) { return Trigger.bIsForObjective; });
	const bool bFits = M_Document && M_Document->Mission.Triggers.Num() + Triggers.Num() <= WorldBuilderTriggerLimits::MaxTriggers;
	return bFits && (not bNeedsObjective || WorldBuilderObjectiveTriggers::GetHasFreeObjective(M_Document->Mission));
}

bool FWorldBuilderTriggerEditor::AddTemplate(const EWorldBuilderTriggerTemplate Template)
{
	if (not GetHasRoomForTemplate(Template))
	{
		return false;
	}
	TArray<FWorldBuilderTrigger> Triggers = WorldBuilderTriggerTemplates::MakeTriggers(Template, [this](const EWorldBuilderStatementKind Kind)
	{
		return MakeTemplateStatement(Kind);
	});
	constexpr bool bIsEnemy = true;
	const FWorldBuilderUnitEntry* const EnemyUnit =
		M_Catalog.IsValid() ? WorldBuilderRosters::FindFirst(*M_Catalog, bIsEnemy, M_Document->Mission.EnemyAI.Faction) : nullptr;
	for (FWorldBuilderTrigger& Trigger : Triggers)
	{
		Trigger.ForEachStatement([EnemyUnit](FWorldBuilderStatement& Statement)
		{
			// New lines begin with a unit of the players.
			const bool bIsOfEnemy = Statement.Kind == EWorldBuilderStatementKind::CreateUnits && Statement.Side == EWorldBuilderTriggerSide::Enemy;
			Statement.UnitId = bIsOfEnemy && EnemyUnit ? EnemyUnit->Id : Statement.UnitId;
		});
	}
	constexpr bool bFindsObjectives = true;
	return InsertTriggers(LOCTEXT("AddTemplate", "Add triggers from a template"), MoveTemp(Triggers), bFindsObjectives);
}

FWorldBuilderStatement FWorldBuilderTriggerEditor::MakeTemplateStatement(const EWorldBuilderStatementKind Kind) const
{
	FWorldBuilderStatement Statement = MakeStatementFor(Kind, nullptr);
	const bool bIsEscorted = Kind == EWorldBuilderStatementKind::TargetIsAlive;
	const bool bIsEnemy = Kind == EWorldBuilderStatementKind::SendForce || Kind == EWorldBuilderStatementKind::TargetDestroyed
		|| Kind == EWorldBuilderStatementKind::TargetIsDestroyed;
	if (not M_Document || not M_Catalog.IsValid() || (not bIsEscorted && not bIsEnemy))
	{
		return Statement;
	}
	const auto GetIsRight = [this, bIsEscorted](const int32 Key)
	{
		const FWorldBuilderGroup* const Group = M_Document->Mission.FindGroup(Key);
		// Only the enemy can also have a building there.
		return Group ? Group->GetIsOwn() == bIsEscorted : not bIsEscorted && WorldBuilderOwnedObjects::GetFitsObjective(
			*M_Document, *M_Catalog, Key, EWorldBuilderObjectiveKind::Destroy);
	};
	const auto GetIsBest = [this, Kind](const int32 Key)
	{
		const FWorldBuilderGroup* const Group = M_Document->Mission.FindGroup(Key);
		constexpr int32 Once = 1;
		// The template sends a wave each time it is needed. Others are best there from the start.
		return not Group || (Kind == EWorldBuilderStatementKind::SendForce ? Group->Repeats <= Once : Group->GetCanBeTarget());
	};
	if (GetIsRight(Statement.TargetKey) && (Kind != EWorldBuilderStatementKind::SendForce || GetIsBest(Statement.TargetKey)))
	{
		return Statement;
	}
	const EWorldBuilderField Field = Kind == EWorldBuilderStatementKind::SendForce ? EWorldBuilderField::Force : EWorldBuilderField::Target;
	TArray<FWorldBuilderTriggerChoice> Choices = WorldBuilderTriggerChoices::List(*M_Document, *M_Catalog, Field);
	Choices.RemoveAll([&GetIsRight](const FWorldBuilderTriggerChoice& Choice) { return not GetIsRight(Choice.Key); });
	const FWorldBuilderTriggerChoice* const Best = Choices.FindByPredicate([&GetIsBest](const FWorldBuilderTriggerChoice& Choice)
	{
		return GetIsBest(Choice.Key);
	});
	const FWorldBuilderTriggerChoice* const Right = Best || Choices.IsEmpty() ? Best : &Choices[0];
	Statement.TargetKey = Right ? Right->Key : INDEX_NONE;
	return Statement;
}

FWorldBuilderStatement FWorldBuilderTriggerEditor::MakeStatementFor(const EWorldBuilderStatementKind Kind,
                                                                    const FWorldBuilderTrigger* const For) const
{
	FWorldBuilderStatement Statement = WorldBuilderStatements::Make(Kind);
	if (not M_Document || not M_Catalog.IsValid())
	{
		return Statement;
	}
	WorldBuilderStatements::ForEachKey(Statement, [this, Kind, For](const EWorldBuilderField Field, int32& Key)
	{
		TArray<FWorldBuilderTriggerChoice> Choices = WorldBuilderTriggerChoices::List(*M_Document, *M_Catalog, Field, For);
		const int32 OwnObjective = For && For->bIsForObjective ? For->Objective : INDEX_NONE;
		const int32 OwnId = For ? For->Id : INDEX_NONE;
		Choices.RemoveAll([Field, OwnId, OwnObjective](const FWorldBuilderTriggerChoice& Choice)
		{
			// A trigger that waits for itself or runs itself is never what the player wants.
			return (Field == EWorldBuilderField::Trigger && Choice.Key == OwnId)
				|| (Field == EWorldBuilderField::Objective && Choice.Key == OwnObjective);
		});
		if (Choices.IsEmpty())
		{
			const EWorldBuilderStatementRole Role = WorldBuilderStatements::Get(Kind).Role;
			// The source of a number belongs to the chosen line.
			const FWorldBuilderStatementPlace Place = For && Role != EWorldBuilderStatementRole::Number ? FindPlaceForNew(Role) : M_Place;
			const TArray<FWorldBuilderTriggerChoice> OfMatch =
				For ? WorldBuilderTriggerChoices::ListOfMatch(*M_Document, *For, Place, Kind, Field) : TArray<FWorldBuilderTriggerChoice>();
			Key = OfMatch.IsEmpty() ? Key : OfMatch[0].Key;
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
		const bool bIsEnemy = Statement.Side == EWorldBuilderTriggerSide::Enemy;
		const FWorldBuilderUnitEntry* const Unit = WorldBuilderRosters::FindFirst(*M_Catalog, bIsEnemy, M_Document->Mission.EnemyAI.Faction);
		Statement.UnitId = Unit ? Unit->Id : NAME_None;
	}
	const bool bIsDescription = Kind == EWorldBuilderStatementKind::SetThisDescription
		|| Kind == EWorldBuilderStatementKind::SetObjectiveDescription;
	if (bIsDescription)
	{
		Statement.Text = WorldBuilderObjectiveTriggers::GetFirstDescription();
	}
	return Statement;
}

void FWorldBuilderTriggerEditor::FillPlace(FWorldBuilderStatement& Statement) const
{
	const FWorldBuilderTrigger* const Trigger = GetTrigger();
	if (not M_Document || not M_Catalog.IsValid() || not Trigger)
	{
		return;
	}
	const bool bNeedsRegion = Statement.Place.Kind == EWorldBuilderPlaceKind::RandomInRegion;
	if (bNeedsRegion && not M_Document->Mission.FindRegion(Statement.PointKey))
	{
		// It was a plain point, or what set the trigger off.
		Statement.PointKey = INDEX_NONE;
	}
	WorldBuilderStatements::ForEachKey(Statement, [&](const EWorldBuilderField Field, int32& Key)
	{
		if (Key != INDEX_NONE || Field == EWorldBuilderField::SearchRegion || not WorldBuilderStatements::GetCanUse(Statement.Kind, Field))
		{
			return;
		}
		TArray<FWorldBuilderTriggerChoice> Choices = WorldBuilderTriggerChoices::List(*M_Document, *M_Catalog, Field, Trigger);
		Choices.Append(WorldBuilderTriggerChoices::ListOfMatch(*M_Document, *Trigger, M_Place, Statement.Kind, Field));
		// A line from a point to itself is never what the player wants.
		const int32 Other = Field == EWorldBuilderField::SecondPoint ? Statement.PointKey : INDEX_NONE;
		const FWorldBuilderTriggerChoice* const First = Choices.FindByPredicate([Other](const FWorldBuilderTriggerChoice& Choice)
		{
			return Choice.Key != Other;
		});
		Key = First ? First->Key : INDEX_NONE;
	});
	const bool bNeedsUnit = WorldBuilderStatements::FindField(Statement, EWorldBuilderField::SearchUnit) && Statement.Place.UnitId.IsNone();
	if (bNeedsUnit)
	{
		const bool bIsEnemy = Statement.Place.Side == EWorldBuilderTriggerSide::Enemy;
		const FWorldBuilderUnitEntry* const Unit = WorldBuilderRosters::FindFirst(*M_Catalog, bIsEnemy, M_Document->Mission.EnemyAI.Faction);
		Statement.Place.UnitId = Unit ? Unit->Id : NAME_None;
	}
}

void FWorldBuilderTriggerEditor::Rename(const FString& Name, const bool bIsFinal)
{
	if (GetVariable())
	{
		RenameVariable(Name, bIsFinal);
		return;
	}
	const FString Short = WorldBuilderTextCut::Left(Name, WorldBuilderTriggerLimits::MaxNameLength);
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
		if (WorldBuilderBlocks::GetIsInnerMark(GetLine()->Kind))
		{
			return false;
		}
		EditLine(LOCTEXT("ToggleStatement", "Turn a line on or off"), [](FWorldBuilderStatement& Statement)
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
		// Those of other folders in between keep their order.
		const FWorldBuilderTrigger Moved = Mission.Triggers[From];
		Mission.Triggers.RemoveAt(From);
		Mission.Triggers.Insert(Moved, To);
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

#undef LOCTEXT_NAMESPACE
