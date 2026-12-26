// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderTriggerSearch.h"

#include "Algo/AnyOf.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderBlocks.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderVariableText.h"
#include "WorldBuilderStatementTexts.h"
#include "WorldBuilderTriggerChoices.h"

namespace WorldBuilderTriggerSearchPrivate
{
	/** The lists show a text on one line, with a space for the end of a line. */
	bool GetHasIn(const FString& Text, const FString& Words)
	{
		return Text.Replace(TEXT("\r\n"), TEXT(" ")).Replace(TEXT("\n"), TEXT(" ")).Contains(Words);
	}

	bool GetIsInLine(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog, const FWorldBuilderTrigger& Trigger,
	                 const FWorldBuilderStatement& Line, const FString& Words)
	{
		if (WorldBuilderBlocks::GetIsInnerMark(Line.Kind))
		{
			return false;
		}
		// The sentence cuts a long message off.
		return WorldBuilderStatementTexts::GetSentence(Document, Catalog, Line, &Trigger).ToString().Contains(Words)
			|| GetHasIn(WorldBuilderVariableTexts::FillNames(Line.Text, Document.Mission.Variables, &Trigger), Words)
			|| GetHasIn(Line.DateText, Words) || GetHasIn(Line.ElseText, Words);
	}
}

bool WorldBuilderTriggerSearch::GetHasWords(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog,
                                            const FWorldBuilderTrigger& Trigger, const FString& Words)
{
	if (Words.IsEmpty() || WorldBuilderTriggerChoices::GetTriggerName(Trigger).ToString().Contains(Words)
		|| WorldBuilderTriggerSearchPrivate::GetHasIn(Trigger.Comment, Words))
	{
		return true;
	}
	const bool bIsInObjective = Trigger.bIsForObjective
		&& WorldBuilderTriggerChoices::Get(Document, Catalog, EWorldBuilderField::Objective, Trigger.Objective).Name.ToString().Contains(Words);
	return bIsInObjective || Algo::AnyOf(FWorldBuilderTrigger::GetLists(), [&](const FWorldBuilderStatementList& List)
	{
		return Trigger.GetStatements(List.Role, List.Part).ContainsByPredicate([&](const FWorldBuilderStatement& Line)
		{
			return WorldBuilderTriggerSearchPrivate::GetIsInLine(Document, Catalog, Trigger, Line, Words);
		});
	});
}

FWorldBuilderTriggerChoice WorldBuilderTriggerSearch::Describe(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog,
                                                                const FWorldBuilderTriggerUse& Use)
{
	const FWorldBuilderVariable* const Variable =
		Use.Field == EWorldBuilderField::Variable ? WorldBuilderVariables::Find(Document.Mission.Variables, Use.Key) : nullptr;
	if (not Variable)
	{
		return WorldBuilderTriggerChoices::Get(Document, Catalog, Use.Field, Use.Key);
	}
	// Of any type, while the field is only for numbers.
	FWorldBuilderTriggerChoice Choice;
	Choice.Key = Variable->Id;
	Choice.Name = FText::FromString(Variable->Name);
	return Choice;
}

bool WorldBuilderTriggerSearch::GetIsUser(const FWorldBuilderTrigger& Trigger, const FWorldBuilderTriggerUse& Use)
{
	return Use.Field == EWorldBuilderField::Variable ? WorldBuilderVariables::GetIsUsedBy(Trigger, Use.Key)
	                                                 : Trigger.GetNames(Use.Field, Use.Key);
}

TArray<int32> WorldBuilderTriggerSearch::ListUsers(const FWorldBuilderMission& Mission, const FWorldBuilderTriggerUse& Use)
{
	TArray<int32> Users;
	for (const FWorldBuilderTrigger& Trigger : Mission.Triggers)
	{
		if (GetIsUser(Trigger, Use))
		{
			Users.Add(Trigger.Id);
		}
	}
	return Users;
}
