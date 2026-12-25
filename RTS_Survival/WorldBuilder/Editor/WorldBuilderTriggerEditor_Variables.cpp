// Copyright (C) Bas Blokzijl - All rights reserved.

// The commands for the variables of the map, which stand in the list of the trigger screen.

#include "WorldBuilderTriggerEditor.h"

#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatementTable.h"
#include "WorldBuilderMissionEditor.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderTextCut.h"

#define LOCTEXT_NAMESPACE "WorldBuilderTriggerEditorVariables"

namespace WorldBuilderTriggerVariablesPrivate
{
	int32 FindIndex(const TArray<FWorldBuilderVariable>& Variables, const int32 Id)
	{
		return Variables.IndexOfByPredicate([Id](const FWorldBuilderVariable& Variable) { return Variable.Id == Id; });
	}

	FWorldBuilderVariable MakeNew(const TArray<FWorldBuilderVariable>& Variables, const EWorldBuilderVariableType Type)
	{
		FWorldBuilderVariable Variable;
		Variable.Type = Type;
		Variable.Id = WorldBuilderVariables::GetFreeId(Variables);
		const FText Pattern = Type == EWorldBuilderVariableType::Timer ? LOCTEXT("NewTimer", "Timer {0}") : LOCTEXT("NewVariable", "Variable {0}");
		const FText Name = FText::Format(Pattern, Variable.Id);
		Variable.Name = WorldBuilderVariables::MakeName(Variables, Name.ToString(), Variable.Id);
		return Variable;
	}
}

void FWorldBuilderTriggerEditor::SelectVariable(const int32 Id)
{
	FinishEdit();
	SelectNothing();
	M_VariableId = Id;
}

const FWorldBuilderVariable* FWorldBuilderTriggerEditor::GetVariable() const
{
	return M_Document ? WorldBuilderVariables::Find(M_Document->Mission.Variables, M_VariableId) : nullptr;
}

bool FWorldBuilderTriggerEditor::GetCanAddVariable() const
{
	return M_Document && M_Document->Mission.Variables.Num() < WorldBuilderVariableLimits::MaxVariables;
}

bool FWorldBuilderTriggerEditor::AddVariable(const EWorldBuilderVariableType Type)
{
	if (not GetCanAddVariable())
	{
		return false;
	}
	FinishEdit();
	const FWorldBuilderVariable Variable = WorldBuilderTriggerVariablesPrivate::MakeNew(M_Document->Mission.Variables, Type);
	M_MissionEditor->Edit(LOCTEXT("AddVariable", "Add variable"), [&Variable](FWorldBuilderMission& Mission)
	{
		Mission.Variables.Add(Variable);
	});
	SelectVariable(Variable.Id);
	return true;
}

bool FWorldBuilderTriggerEditor::AddVariableForLine(const EWorldBuilderField Field)
{
	const FWorldBuilderStatement* const Statement = GetStatement();
	const bool bHasField = Statement && WorldBuilderFields::GetIsVariable(Field)
		&& WorldBuilderStatements::Get(Statement->Kind).FindField(Field);
	if (not bHasField || not GetCanAddVariable())
	{
		return false;
	}
	FinishEdit();
	const FWorldBuilderVariable Variable = WorldBuilderTriggerVariablesPrivate::MakeNew(M_Document->Mission.Variables, WorldBuilderVariables::GetTypeFor(Field));
	constexpr bool bIsFinal = false;
	// Both are one step of undo.
	M_MissionEditor->Edit(LOCTEXT("AddVariable", "Add variable"), [&Variable](FWorldBuilderMission& Mission)
	{
		Mission.Variables.Add(Variable);
	}, bIsFinal);
	EditStatement(LOCTEXT("AddVariable", "Add variable"), [&Variable, Field](FWorldBuilderStatement& Changed)
	{
		Changed.SetKey(Field, Variable.Id);
	});
	return true;
}

void FWorldBuilderTriggerEditor::EditVariable(const FText& Label, const TFunctionRef<void(FWorldBuilderVariable&)> Change,
                                              const bool bIsFinal)
{
	const int32 Id = M_VariableId;
	if (not GetVariable())
	{
		return;
	}
	M_MissionEditor->Edit(Label, [Id, &Change](FWorldBuilderMission& Mission)
	{
		Change(Mission.Variables[WorldBuilderTriggerVariablesPrivate::FindIndex(Mission.Variables, Id)]);
	}, bIsFinal);
}

void FWorldBuilderTriggerEditor::RenameVariable(const FString& Name, const bool bIsFinal)
{
	const FString Fitting = WorldBuilderVariables::MakeName(M_Document->Mission.Variables, Name, M_VariableId);
	EditVariable(LOCTEXT("RenameVariable", "Name of the variable"), [&Fitting](FWorldBuilderVariable& Variable) { Variable.Name = Fitting; },
	             bIsFinal);
}

void FWorldBuilderTriggerEditor::SetVariableStart(const int32 Start, const bool bIsFinal)
{
	EditVariable(LOCTEXT("StartOfVariable", "Start value of the variable"), [Start](FWorldBuilderVariable& Variable)
	{
		Variable.Start = WorldBuilderVariables::KeepWithinLimits(Start);
	}, bIsFinal);
}

void FWorldBuilderTriggerEditor::SetVariableStartText(const FString& Text, const bool bIsFinal)
{
	EditVariable(LOCTEXT("StartOfVariable", "Start value of the variable"), [&Text](FWorldBuilderVariable& Variable)
	{
		Variable.StartText = WorldBuilderTextCut::Left(Text, WorldBuilderVariableLimits::MaxTextLength);
	}, bIsFinal);
}

void FWorldBuilderTriggerEditor::SetVariableStartKey(const int32 Key)
{
	constexpr bool bIsFinal = true;
	EditVariable(LOCTEXT("StartOfVariable", "Start value of the variable"), [Key](FWorldBuilderVariable& Variable)
	{
		Variable.StartKey = Key;
	}, bIsFinal);
}

bool FWorldBuilderTriggerEditor::DeleteVariable()
{
	const int32 Index = WorldBuilderTriggerVariablesPrivate::FindIndex(M_Document->Mission.Variables, M_VariableId);
	// The lines that name it stay and become empty, which the check reports.
	M_MissionEditor->Edit(LOCTEXT("DeleteVariable", "Delete variable"), [Index](FWorldBuilderMission& Mission)
	{
		Mission.Variables.RemoveAt(Index);
	});
	const TArray<FWorldBuilderVariable>& Left = M_Document->Mission.Variables;
	SelectVariable(Left.IsEmpty() ? INDEX_NONE : Left[FMath::Min(Index, Left.Num() - 1)].Id);
	return true;
}

bool FWorldBuilderTriggerEditor::MoveVariable(const int32 Step)
{
	const int32 From = WorldBuilderTriggerVariablesPrivate::FindIndex(M_Document->Mission.Variables, M_VariableId);
	const int32 To = From + Step;
	if (not M_Document->Mission.Variables.IsValidIndex(To))
	{
		return false;
	}
	M_MissionEditor->Edit(LOCTEXT("MoveVariable", "Move variable"), [From, To](FWorldBuilderMission& Mission)
	{
		Mission.Variables.Swap(From, To);
	});
	return true;
}

#undef LOCTEXT_NAMESPACE
