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

	/**
	 * @brief Begins a calculation with the number that is written down. A fixed number is a whole one, so half minutes become 5 / 2.
	 * @return The last of the steps, or INDEX_NONE when there is no room.
	 */
	int32 AddWritten(FWorldBuilderStatement& Line, const EWorldBuilderField Field, const FWorldBuilderNumberStep& Fixed)
	{
		constexpr int32 MostParts = 60;
		const float Written = Line.GetNumber(Field);
		int32 Parts = 1;
		while (Parts < MostParts && not FMath::IsNearlyEqual(Written * Parts, FMath::RoundToFloat(Written * Parts), UE_KINDA_SMALL_NUMBER))
		{
			++Parts;
		}
		FWorldBuilderNumberStep Step = Fixed;
		Step.Source.SetNumber(EWorldBuilderField::Value, Written * Parts);
		const int32 First = WorldBuilderNumbers::Add(Line, Field, Step);
		if (Parts == 1 || First == INDEX_NONE)
		{
			return First;
		}
		Step.Operation = EWorldBuilderOperation::Divide;
		Step.Source.SetNumber(EWorldBuilderField::Value, static_cast<float>(Parts));
		return WorldBuilderNumbers::Add(Line, Field, Step);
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
	const bool bIsWritten = not WorldBuilderNumbers::GetIsCalculated(*GetLine(), Field)
		&& Source == EWorldBuilderStatementKind::FixedNumber;
	int32 Added = INDEX_NONE;
	EditLine(LOCTEXT("AddStep", "Calculate a number"), [&Added, &Step, Field, bIsWritten](FWorldBuilderStatement& Line)
	{
		Added = bIsWritten ? AddWritten(Line, Field, Step) : WorldBuilderNumbers::Add(Line, Field, Step);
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
