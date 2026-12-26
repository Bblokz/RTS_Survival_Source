// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderUnknownValues.h"

#include "Algo/AnyOf.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderEventValues.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatementTable.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderVariableText.h"
#include "WorldBuilderStatementTexts.h"

#define LOCTEXT_NAMESPACE "WorldBuilderUnknownValues"

namespace WorldBuilderUnknownValuesPrivate
{
	using EField = EWorldBuilderField;

	constexpr EField ElseFields[] = {EField::ElsePlace, EField::ElseTarget, EField::ElseAttackers, EField::ElseText};

	/** A value that a line names, and what the line takes instead. */
	struct FNamed
	{
		int32 Key = INDEX_NONE;
		bool bIsPlace = false;
		EField Else = EField::Count;
	};

	bool GetIsOfMatch(const EField Field, const int32 Key)
	{
		return WorldBuilderFields::GetIsValue(Field, Key) || WorldBuilderFields::GetIsOfVariable(Field, Key);
	}

	TArray<FNamed> ListNamed(const FWorldBuilderStatement& Statement)
	{
		TArray<FNamed> Named;
		WorldBuilderStatements::ForEachField(Statement, [&Statement, &Named](const FWorldBuilderFieldInfo& Info)
		{
			const bool bIsKey = WorldBuilderFields::GetType(Info.Field) == EWorldBuilderFieldType::Key;
			const int32 Key = Statement.GetKey(Info.Field);
			if (bIsKey && (GetIsOfMatch(Info.Field, Key) || WorldBuilderFields::GetIsJustCreated(Info.Field, Key)))
			{
				Named.Add({Key, WorldBuilderFields::GetIsPlace(Info.Field),
					WorldBuilderStatements::GetElseField(Statement.Kind, Info.Field)});
			}
		});
		for (const int32 Id : WorldBuilderVariableTexts::ListIds(Statement.Text))
		{
			const int32 OfEvent = WorldBuilderVariableTexts::GetEventKey(Id);
			constexpr bool bIsPlace = false;
			Named.Add({OfEvent == INDEX_NONE ? WorldBuilderFields::GetKeyOfVariable(Id) : OfEvent, bIsPlace,
				WorldBuilderStatements::GetElseField(Statement.Kind, EField::Text)});
		}
		return Named;
	}

	/** Collects when a value is unknown, each case once. */
	struct FCases
	{
		const FWorldBuilderDocument& Document;
		const UWorldBuilderCatalog& Catalog;
		const FWorldBuilderTrigger& Trigger;
		const FWorldBuilderStatement& Statement;
		TArray<FString> Lines;

		/** @param ElseKey What is there instead, or INDEX_NONE; when it is known in a case, that is no case. */
		void Add(const int32 Key, const bool bIsPlace, const int32 ElseKey = INDEX_NONE)
		{
			if (not WorldBuilderEventValues::GetCanBeUnknown(Document.Mission, Trigger, Key, bIsPlace, &Statement))
			{
				return;
			}
			const bool bHasElse = ElseKey != INDEX_NONE;
			if (bHasElse && not WorldBuilderEventValues::GetCanBeUnknown(Document.Mission, Trigger, ElseKey, bIsPlace, &Statement))
			{
				return;
			}
			if (Key != WorldBuilderFields::Cause && Key != WorldBuilderFields::Attacker)
			{
				AddOther(Key, bIsPlace);
				return;
			}
			const TArray<int32> Without = WorldBuilderEventValues::ListEventsWithout(Trigger, Key, bIsPlace);
			const TArray<int32> ElseWithout = bHasElse ? WorldBuilderEventValues::ListEventsWithout(Trigger, ElseKey, bIsPlace) : Without;
			// An else of an action or variable does not depend on the event, and nobody may have attacked, so then all events count.
			const bool bElseIsOfEvent = ElseKey == WorldBuilderFields::Cause;
			for (const int32 Event : Without)
			{
				if (not bElseIsOfEvent || ElseWithout.Contains(Event))
				{
					Lines.AddUnique(WorldBuilderStatementTexts::GetSentence(Document, Catalog, Trigger.Events[Event], &Trigger).ToString());
				}
			}
			if (Key == WorldBuilderFields::Attacker && (not bElseIsOfEvent || GetHasAttackerWithout(ElseWithout)))
			{
				Lines.AddUnique(LOCTEXT("NobodyAttacked", "Nobody attacked").ToString());
			}
			if (WorldBuilderEventValues::GetIsRunByOther(Document.Mission, Trigger))
			{
				Lines.AddUnique(LOCTEXT("RunByOther", "Another trigger runs this one").ToString());
			}
		}

		/** @return Whether one of these events is about an attack. */
		bool GetHasAttackerWithout(const TArray<int32>& Events) const
		{
			constexpr bool bIsPlace = false;
			return Algo::AnyOf(Events, [this](const int32 Event)
			{
				return WorldBuilderEventValues::GetGives(Trigger.Events[Event].Kind, WorldBuilderFields::Attacker, bIsPlace);
			});
		}

		void AddOther(const int32 Key, const bool bIsPlace)
		{
			if (Key == WorldBuilderFields::JustCreated)
			{
				Lines.AddUnique(LOCTEXT("NothingCreated", "The units just created: did not come").ToString());
				return;
			}
			const FWorldBuilderVariable* const Variable =
				WorldBuilderVariables::Find(Document.Mission.Variables, WorldBuilderFields::GetVariableOf(Key));
			const FText Name = Variable ? FText::FromString(Variable->Name) : WorldBuilderEventValues::Describe(&Trigger, Key, false).Name;
			Lines.AddUnique(FText::Format(Variable ? LOCTEXT("IsEmpty", "{0} is empty") : LOCTEXT("NeverCame", "{0}: did not come"), Name).ToString());
		}

		FText Write(const FText& Heading) const
		{
			return Lines.IsEmpty() ? FText() : FText::FromString(Heading.ToString() + TEXT("\n- ") + FString::Join(Lines, TEXT("\n- ")));
		}
	};
}

TArray<EWorldBuilderField> WorldBuilderUnknownValues::ListElseFields(const FWorldBuilderDocument& Document,
                                                                     const FWorldBuilderTrigger& Trigger,
                                                                     const FWorldBuilderStatement& Statement)
{
	using namespace WorldBuilderUnknownValuesPrivate;
	TArray<EField> Fields;
	for (const FNamed& Named : ListNamed(Statement))
	{
		const bool bCanBeUnknown = Named.Else != EField::Count
			&& WorldBuilderEventValues::GetCanBeUnknown(Document.Mission, Trigger, Named.Key, Named.bIsPlace, &Statement);
		if (bCanBeUnknown)
		{
			Fields.AddUnique(Named.Else);
		}
	}
	return Fields;
}

FText WorldBuilderUnknownValues::Explain(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog,
                                         const FWorldBuilderTrigger& Trigger, const FWorldBuilderStatement& Statement, const int32 Key,
                                         const bool bIsPlace)
{
	WorldBuilderUnknownValuesPrivate::FCases Cases{Document, Catalog, Trigger, Statement, {}};
	Cases.Add(Key, bIsPlace);
	return Cases.Write(LOCTEXT("NotKnown", "Not known when:"));
}

FText WorldBuilderUnknownValues::ExplainLine(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog,
                                             const FWorldBuilderTrigger& Trigger, const FWorldBuilderStatement& Statement)
{
	using namespace WorldBuilderUnknownValuesPrivate;
	FCases Cases{Document, Catalog, Trigger, Statement, {}};
	for (const FNamed& Named : ListNamed(Statement))
	{
		if (Named.Else == EField::ElseText && not Statement.ElseText.TrimStartAndEnd().IsEmpty())
		{
			continue;
		}
		const bool bHasKey = Named.Else != EField::Count && Named.Else != EField::ElseText;
		Cases.Add(Named.Key, Named.bIsPlace, bHasKey ? Statement.GetKey(Named.Else) : INDEX_NONE);
	}
	const bool bIsAction = WorldBuilderStatements::Get(Statement.Kind).Role == EWorldBuilderStatementRole::Action;
	if (bIsAction)
	{
		return Cases.Write(LOCTEXT("IsSkipped", "Skipped when:"));
	}
	return Cases.Write(Statement.bIsNegated ? LOCTEXT("IsTrue", "Also true when:") : LOCTEXT("IsFalse", "Not true when:"));
}

void WorldBuilderUnknownValues::ForgetUnused(FWorldBuilderStatement& Statement)
{
	using namespace WorldBuilderUnknownValuesPrivate;
	TSet<EField> Used;
	for (const FNamed& Named : ListNamed(Statement))
	{
		Used.Add(Named.Else);
	}
	// Both are in the same place of the statement.
	const bool bUsesTarget = Used.Contains(EField::ElseTarget) || Used.Contains(EField::ElseAttackers);
	Statement.ElsePlaceKey = Used.Contains(EField::ElsePlace) ? Statement.ElsePlaceKey : INDEX_NONE;
	Statement.ElseTargetKey = bUsesTarget ? Statement.ElseTargetKey : INDEX_NONE;
	Statement.ElseText = Used.Contains(EField::ElseText) ? Statement.ElseText : FString();
}

#undef LOCTEXT_NAMESPACE
