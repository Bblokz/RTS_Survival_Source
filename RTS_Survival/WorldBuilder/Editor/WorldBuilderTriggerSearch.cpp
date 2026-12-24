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
	bool GetIsInLine(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog, const FWorldBuilderStatement& Line,
	                 const FString& Words)
	{
		if (WorldBuilderBlocks::GetIsInnerMark(Line.Kind))
		{
			return false;
		}
		// The sentence cuts a long message off.
		return WorldBuilderStatementTexts::GetSentence(Document, Catalog, Line).ToString().Contains(Words)
			|| WorldBuilderVariableTexts::FillNames(Line.Text, Document.Mission.Variables).Contains(Words) || Line.DateText.Contains(Words);
	}
}

bool WorldBuilderTriggerSearch::GetHasWords(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog,
                                            const FWorldBuilderTrigger& Trigger, const FString& Words)
{
	if (Words.IsEmpty() || Trigger.Name.Contains(Words) || Trigger.Comment.Contains(Words))
	{
		return true;
	}
	const bool bIsInObjective = Trigger.bIsForObjective
		&& WorldBuilderTriggerChoices::Get(Document, Catalog, EWorldBuilderField::Objective, Trigger.Objective).Name.ToString().Contains(Words);
	return bIsInObjective || Algo::AnyOf(FWorldBuilderTrigger::GetLists(), [&](const FWorldBuilderStatementList& List)
	{
		return Trigger.GetStatements(List.Role, List.Part).ContainsByPredicate([&](const FWorldBuilderStatement& Line)
		{
			return WorldBuilderTriggerSearchPrivate::GetIsInLine(Document, Catalog, Line, Words);
		});
	});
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
