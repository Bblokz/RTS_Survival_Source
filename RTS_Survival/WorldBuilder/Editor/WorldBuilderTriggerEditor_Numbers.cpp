// Copyright (C) Bas Blokzijl - All rights reserved.

// The commands for the numbers of a line that the match works out.

#include "WorldBuilderTriggerEditor.h"

#include "RTS_Survival/WorldBuilder/Document/WorldBuilderNumbers.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatementTable.h"

#define LOCTEXT_NAMESPACE "WorldBuilderTriggerEditorNumbers"

namespace WorldBuilderTriggerEditorNumbersPrivate
{
	bool GetIsSource(const EWorldBuilderStatementKind Kind)
	{
		return WorldBuilderStatements::Get(Kind).Role == EWorldBuilderStatementRole::Number;
	}

	bool GetAsksForSomething(const EWorldBuilderStatementKind Source)
	{
		return not WorldBuilderStatements::Get(Source).Fields.IsEmpty();
	}
}

void FWorldBuilderTriggerEditor::SelectStep(const int32 Step)
{
	FinishEdit();
	M_Step = Step;
}

int32 FWorldBuilderTriggerEditor::GetStep() const
{
	const FWorldBuilderStatement* const Line = GetLine();
	return Line && Line->Numbers.IsValidIndex(M_Step) ? M_Step : INDEX_NONE;
}

bool FWorldBuilderTriggerEditor::GetCanAddStep(const EWorldBuilderField Field) const
{
	const FWorldBuilderStatement* const Line = GetLine();
	return Line && WorldBuilderNumbers::GetCanCalculate(Line->Kind, Field)
		&& WorldBuilderNumbers::ListSteps(*Line, Field).Num() < WorldBuilderNumbers::MaxSteps;
}

FWorldBuilderStatement FWorldBuilderTriggerEditor::MakeSource(const EWorldBuilderStatementKind Kind) const
{
	FWorldBuilderStatement Source = MakeStatement(Kind);
	if (Kind == EWorldBuilderStatementKind::NumberOfRuns)
	{
		Source.TriggerId = M_TriggerId;
	}
	return Source;
}

bool FWorldBuilderTriggerEditor::AddStep(const EWorldBuilderField Field, const EWorldBuilderStatementKind Source)
{
	using namespace WorldBuilderTriggerEditorNumbersPrivate;
	if (not GetCanAddStep(Field) || not GetIsSource(Source))
	{
		return false;
	}
	FinishEdit();
	FWorldBuilderNumberStep Step;
	Step.Source = MakeSource(Source);
	const bool bIsWritten = not WorldBuilderNumbers::GetIsCalculated(*GetLine(), Field);
	if (bIsWritten && Source == EWorldBuilderStatementKind::FixedNumber)
	{
		// The calculation begins with what stood there.
		Step.Source.SetNumber(EWorldBuilderField::Value, GetLine()->GetNumber(Field));
	}
	int32 Added = INDEX_NONE;
	EditLine(LOCTEXT("AddStep", "Calculate a number"), [&Added, &Step, Field](FWorldBuilderStatement& Line)
	{
		Added = WorldBuilderNumbers::Add(Line, Field, Step);
	});
	SelectStep(GetAsksForSomething(Source) ? Added : INDEX_NONE);
	return Added != INDEX_NONE;
}

bool FWorldBuilderTriggerEditor::ChangeSource(const EWorldBuilderStatementKind Source)
{
	using namespace WorldBuilderTriggerEditorNumbersPrivate;
	const int32 Step = GetStep();
	if (Step == INDEX_NONE || not GetIsSource(Source))
	{
		return false;
	}
	FinishEdit();
	EditLine(LOCTEXT("ChangeSource", "Choose where a number comes from"), [Step, New = MakeSource(Source)](FWorldBuilderStatement& Line)
	{
		Line.Numbers[Step].Source = New;
	});
	SelectStep(GetAsksForSomething(Source) ? Step : INDEX_NONE);
	return true;
}

void FWorldBuilderTriggerEditor::SetOperation(const int32 Step, const EWorldBuilderOperation Operation)
{
	if (not GetLine() || not GetLine()->Numbers.IsValidIndex(Step))
	{
		return;
	}
	EditLine(LOCTEXT("SetOperation", "Change a calculated number"), [Step, Operation](FWorldBuilderStatement& Line)
	{
		Line.Numbers[Step].Operation = Operation;
	});
}

bool FWorldBuilderTriggerEditor::RemoveStep(const int32 Step)
{
	if (not GetLine() || not GetLine()->Numbers.IsValidIndex(Step))
	{
		return false;
	}
	SelectStep(INDEX_NONE);
	EditLine(LOCTEXT("RemoveStep", "Remove a part of a number"), [Step](FWorldBuilderStatement& Line) { Line.Numbers.RemoveAt(Step); });
	return true;
}

void FWorldBuilderTriggerEditor::WriteNumber(const EWorldBuilderField Field)
{
	SelectStep(INDEX_NONE);
	EditLine(LOCTEXT("WriteNumber", "Write a number down"), [Field](FWorldBuilderStatement& Line) { WorldBuilderNumbers::Forget(Line, Field); });
}

#undef LOCTEXT_NAMESPACE
