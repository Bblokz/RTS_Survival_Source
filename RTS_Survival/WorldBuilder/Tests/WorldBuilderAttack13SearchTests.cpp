// Copyright (C) Bas Blokzijl - All rights reserved.

// Attacks on the search of the trigger list: what the player reads on the screen must be found when it is typed.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatementTable.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderStatementTexts.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerChoices.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerSearch.h"
#include "WorldBuilderTriggerTestParts.h"

namespace WorldBuilderAttack13SearchPrivate
{
	using EField = EWorldBuilderField;
	using EKind = EWorldBuilderStatementKind;
	using ERole = EWorldBuilderStatementRole;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	/** A mission without anything but the triggers of a test. */
	struct FSearch
	{
		TSharedRef<FWorldBuilderDocument> Map;
		const UWorldBuilderCatalog& Catalog;

		FSearch()
			: Map(FWorldBuilderDocument::MakeNew(TEXT("WBAttack13"), TEXT("Test"), WorldBuilderLimits::SmallMapComponents))
			, Catalog(*NewObject<UWorldBuilderCatalog>(GetTransientPackage()))
		{
			Map->Header.Type = EWorldBuilderMapType::Mission;
		}

		bool Finds(const FWorldBuilderTrigger& Trigger, const FString& Words) const
		{
			return WorldBuilderTriggerSearch::GetHasWords(*Map, Catalog, Trigger, Words);
		}
	};

	/** @return A trigger with this line as its only one. */
	FWorldBuilderTrigger MakeWith(const ERole Role, const FWorldBuilderStatement& Line)
	{
		FWorldBuilderTrigger Trigger = WorldBuilderTriggerTestParts::MakeTrigger(1, {}, {});
		Trigger.GetStatements(Role).Add(Line);
		return Trigger;
	}

	/** @return Each number, not a time, of an event, condition or action that can be this high; and that a search does not find. */
	TArray<FString> ListLostNumbers(const FSearch& Search, const int32 Number, int32& OutTried)
	{
		TArray<FString> Lost;
		for (const FWorldBuilderStatementInfo& Kind : WorldBuilderStatements::GetAll())
		{
			for (const FWorldBuilderFieldInfo& Info : Kind.Fields)
			{
				const bool bIsAmount = Info.Field == EField::Amount || Info.Field == EField::Value;
				if (Kind.Role == ERole::Number || not bIsAmount || Info.Max < Number)
				{
					continue;
				}
				FWorldBuilderStatement Line = Kind.Default;
				Line.SetNumber(Info.Field, static_cast<float>(Number));
				const FWorldBuilderTrigger Trigger = MakeWith(Kind.Role, Line);
				++OutTried;
				if (not Search.Finds(Trigger, FString::FromInt(Number)))
				{
					Lost.Add(WorldBuilderStatementTexts::GetSentence(*Search.Map, Search.Catalog, Line, &Trigger).ToString());
				}
			}
		}
		return Lost;
	}
}

/**
 * The player empties the box with the name of a trigger. The list then calls it "Trigger 7", and so do the check and the lines
 * that name it. "Trigger 7" in the search box finds nothing.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack13UnnamedTest, "RTS.WorldBuilder.Attack13.ATriggerWithoutANameIsFoundByWhatTheListCallsIt",
	WorldBuilderAttack13SearchPrivate::Flags)

bool FWorldBuilderAttack13UnnamedTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack13SearchPrivate;
	constexpr int32 Id = 7;
	const FSearch Search;
	for (const TCHAR* const Name : {TEXT("Ambush"), TEXT(""), TEXT("  ")})
	{
		FWorldBuilderTrigger Trigger = WorldBuilderTriggerTestParts::MakeTrigger(Id, {}, {});
		Trigger.Name = Name;
		const FString Shown = WorldBuilderTriggerChoices::GetTriggerName(Trigger).ToString();
		TestTrue(FString::Printf(TEXT("The list calls the trigger with the name \"%s\" \"%s\", and the search finds that"), Name, *Shown),
		         not Shown.TrimStartAndEnd().IsEmpty() && Search.Finds(Trigger, Shown));
	}
	return true;
}

/**
 * "Give 1500 radixite": the player types 1500 beside the slider and later looks for it. The line in the list says "1,500", and
 * the search box finds only that. Amounts below a thousand are found.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack13AmountTest, "RTS.WorldBuilder.Attack13.AnAmountIsFoundAsItWasTyped",
	WorldBuilderAttack13SearchPrivate::Flags)

bool FWorldBuilderAttack13AmountTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack13SearchPrivate;
	const FSearch Search;
	for (const int32 Number : {750, 1500})
	{
		int32 Tried = 0;
		const TArray<FString> Lost = ListLostNumbers(Search, Number, Tried);
		TestTrue(FString::Printf(TEXT("There are lines with a number up to %d"), Number), Tried > 0);
		TestTrue(FString::Printf(TEXT("The search for \"%d\" misses %d of %d lines, such as \"%s\""), Number, Lost.Num(), Tried,
		                         Lost.IsEmpty() ? TEXT("") : *Lost[0]), Lost.IsEmpty());
	}
	return true;
}

/**
 * The player looks for words with a line break between them. In the first 48 letters of a message they are found, further on
 * they are not. The list shows a comment on one line, with a space for the break, but the search does not find that line.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack13LineBreakTest, "RTS.WorldBuilder.Attack13.WordsAreFoundAcrossALineBreak",
	WorldBuilderAttack13SearchPrivate::Flags)

bool FWorldBuilderAttack13LineBreakTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack13SearchPrivate;
	const FSearch Search;
	const FString Words = TEXT("the old mill");
	const FString Broken = TEXT("the old\nmill");
	const FString Long = TEXT("Command to all units on the eastern bank of the river: fall back to ");
	const auto Finds = [&](const FString& Text)
	{
		return Search.Finds(MakeWith(ERole::Action, WorldBuilderTriggerTestParts::MakeMessage(*Text)), Words);
	};
	TestTrue(TEXT("Late in a message, on one line"), Finds(Long + Words));
	TestTrue(TEXT("Early in a message, on two lines"), Finds(Broken));
	TestTrue(TEXT("Late in a message, on two lines"), Finds(Long + Broken));
	FWorldBuilderTrigger Trigger = WorldBuilderTriggerTestParts::MakeTrigger(1, {}, {});
	Trigger.Comment = Words;
	TestTrue(TEXT("In a comment, on one line"), Search.Finds(Trigger, Words));
	Trigger.Comment = Broken;
	TestTrue(TEXT("In a comment, on two lines that the list shows as one"), Search.Finds(Trigger, Words));
	return true;
}

#endif
