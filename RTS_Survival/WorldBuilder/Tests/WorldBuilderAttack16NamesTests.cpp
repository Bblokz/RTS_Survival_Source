// Copyright (C) Bas Blokzijl - All rights reserved.

// Attacks on the names and titles of a map: what the editor makes of them by itself, and names that hold signs of texts and formats.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderObjectiveTexts.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderObjectiveTrigger.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderVariable.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderHistory.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderMissionEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderStatementTexts.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerChoices.h"
#include "WorldBuilderTriggerTestParts.h"

namespace WorldBuilderAttack16NamesPrivate
{
	using namespace WorldBuilderTriggerTestParts;
	using EKind = EWorldBuilderStatementKind;
	using EObjective = EWorldBuilderObjectiveKind;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	/** A mission with the part of the editor that changes its objectives. */
	struct FBench
	{
		FBench()
			: Catalog(NewObject<UWorldBuilderCatalog>(GetTransientPackage()))
		{
			Document.Header.Type = EWorldBuilderMapType::Mission;
			Editor.Begin(Document, *Catalog, [](FWorldBuilderEdit&&) {});
		}

		FString GetTitle(const int32 Index) const { return WorldBuilderObjectiveTexts::GetTitle(Document.Mission, Index).ToString(); }

		FWorldBuilderDocument Document;
		UWorldBuilderCatalog* Catalog;
		FWorldBuilderMissionEditor Editor;
	};

	FWorldBuilderPoint MakeRegion(FWorldBuilderDocument& Document, const FString& Name)
	{
		FWorldBuilderPoint Region;
		Region.Key = Document.TakeKey();
		Region.Name = Name;
		Region.Shape = EWorldBuilderRegionShape::Circle;
		constexpr double RadiusCm = 2000.0;
		Region.HalfSize = FVector2D(RadiusCm);
		return Region;
	}
}

/**
 * The player writes a title in capitals, "DESTROY TARGET 1", and then chooses another kind of objective. "A text that the player wrote stays",
 * but the title is compared without looking at capitals, so it is taken for the title of the editor and written over.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack16OwnTitleTest, "RTS.WorldBuilder.Attack16.OwnTitleInCapitalsStays",
	WorldBuilderAttack16NamesPrivate::Flags)

bool FWorldBuilderAttack16OwnTitleTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack16NamesPrivate;
	const FString First = WorldBuilderObjectiveTexts::MakeTitle(EObjective::Destroy, 1).ToString();
	for (const FString& Own : {First.ToUpper(), First + TEXT("!")})
	{
		FBench Bench;
		Bench.Editor.AddObjective();
		Bench.Editor.Edit(FText::FromString(TEXT("Title")), [&Own](FWorldBuilderMission& Mission) { Mission.Objectives[0].Title = Own; });
		Bench.Editor.SetObjectiveKind(EObjective::Reach);
		TestTrue(FString::Printf(TEXT("Own title after choosing another kind: expected \"%s\", got \"%s\""), *Own, *Bench.GetTitle(0)),
		         Bench.GetTitle(0).Equals(Own, ESearchCase::CaseSensitive));
	}
	return true;
}

/**
 * The player adds two objectives, deletes the first and makes a "Reach" objective of the other. The title is still "Destroy target 2": the
 * editor only knows its own title with the number that the objective has now. In the match the plate asks to destroy something.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack16MovedTitleTest, "RTS.WorldBuilder.Attack16.TitleOfAnObjectiveThatMovedUp",
	WorldBuilderAttack16NamesPrivate::Flags)

bool FWorldBuilderAttack16MovedTitleTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack16NamesPrivate;
	const FString Wanted = WorldBuilderObjectiveTexts::MakeTitle(EObjective::Reach, 1).ToString();
	for (const bool bDeletesFirst : {false, true})
	{
		FBench Bench;
		if (bDeletesFirst)
		{
			Bench.Editor.AddObjective();
		}
		Bench.Editor.AddObjective();
		if (bDeletesFirst)
		{
			Bench.Editor.RemoveObjective(0);
		}
		Bench.Editor.SelectObjective(0);
		Bench.Editor.SetObjectiveKind(EObjective::Reach);
		TestEqual(FString::Printf(TEXT("Title of a Reach objective that nobody gave a title, %s"),
		                          bDeletesFirst ? TEXT("after the one before it was deleted") : TEXT("the only one")), Bench.GetTitle(0), Wanted);
	}
	return true;
}

/**
 * The player adds three objectives, deletes the first and adds another one. It gets the title of the last: in the match two plates say
 * "Destroy target 3", and nobody knows which is which.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack16SameTitleTest, "RTS.WorldBuilder.Attack16.NewObjectiveHasATitleOfItsOwn",
	WorldBuilderAttack16NamesPrivate::Flags)

bool FWorldBuilderAttack16SameTitleTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack16NamesPrivate;
	constexpr int32 Objectives = 3;
	for (int32 Deleted = 0; Deleted < Objectives; ++Deleted)
	{
		FBench Bench;
		for (int32 Index = 0; Index < Objectives; ++Index)
		{
			Bench.Editor.AddObjective();
		}
		Bench.Editor.RemoveObjective(Deleted);
		Bench.Editor.AddObjective();
		TArray<FString> Titles;
		TSet<FString> Different;
		for (int32 Index = 0; Index < Bench.Document.Mission.Objectives.Num(); ++Index)
		{
			Titles.Add(Bench.GetTitle(Index));
			Different.Add(Titles.Last());
		}
		TestTrue(FString::Printf(TEXT("Objective %d deleted and one added: expected %d different titles, got \"%s\""), Deleted + 1, Titles.Num(),
		                         *FString::Join(Titles, TEXT("\", \""))), Different.Num() == Titles.Num());
	}
	return true;
}

/**
 * Hills are called by their height. The player mirrors "Hill 102", and the copy is "Hill 2"; "Height 102.5" becomes "Height 2" as well. "Bridge
 * 2" must go on as "Bridge 3", but a number that is part of the name may not get lost.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack16PointNamesTest, "RTS.WorldBuilder.Attack16.CopyOfAPointWithANumber",
	WorldBuilderAttack16NamesPrivate::Flags)

bool FWorldBuilderAttack16PointNamesTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack16NamesPrivate;
	struct FCase
	{
		const TCHAR* Name;
		// What must be left of it, so that the player knows the copy.
		const TCHAR* Kept;
	};
	const TArray<FCase> Cases = {
		{TEXT("Bridge"), TEXT("Bridge")}, {TEXT("Bridge 2"), TEXT("Bridge 3")}, {TEXT("Hill 102"), TEXT("Hill 10")},
		{TEXT("Berlin 1945"), TEXT("Berlin 194")}, {TEXT("Height 102.5"), TEXT("Height 102")}, {TEXT("Grid -7"), TEXT("Grid -")}};
	for (const FCase& Case : Cases)
	{
		FWorldBuilderDocument Document;
		Document.Mission.Points.Add(MakeRegion(Document, Case.Name));
		const FString Copy = Document.Mission.MakePointName(Case.Name);
		TestTrue(FString::Printf(TEXT("Copy of \"%s\": expected another name that begins with \"%s\", got \"%s\""), Case.Name, Case.Kept, *Copy),
		         Copy.StartsWith(Case.Kept) && Copy != Case.Name && Copy.Len() <= WorldBuilderMissionLimits::MaxPointNameLength);
	}
	return true;
}

/**
 * The player empties the name of a region and uses it for "Reach a region" without a description. The lists of the editor say "Unnamed point";
 * the plate of the match says "Bring a squad or vehicle to ."
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack16UnnamedRegionTest, "RTS.WorldBuilder.Attack16.RuleWithAnUnnamedRegion",
	WorldBuilderAttack16NamesPrivate::Flags)

bool FWorldBuilderAttack16UnnamedRegionTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack16NamesPrivate;
	for (const EObjective Kind : {EObjective::Reach, EObjective::Hold})
	{
		for (const TCHAR* const Name : {TEXT(""), TEXT("  ")})
		{
			FWorldBuilderDocument Document;
			Document.Mission.Points.Add(MakeRegion(Document, Name));
			FWorldBuilderObjective Objective;
			Objective.Kind = Kind;
			Objective.PointKey = Document.Mission.Points[0].Key;
			const FString Rule = WorldBuilderObjectiveTexts::GetRule(Objective, Document.Mission).ToString();
			TestFalse(FString::Printf(TEXT("Region with the name \"%s\": expected words for the place, the plate says \"%s\""), Name, *Rule),
			          Rule.Contains(TEXT("  ")) || Rule.Contains(TEXT(" .")));
		}
	}
	return true;
}

/**
 * The description of an objective holds only spaces or an empty line. The plate counts that as empty, and so does the check of triggers. When
 * the player lets a trigger decide the objective, the trigger gets the spaces instead of the example text, and has an error from the start.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack16BlankTest, "RTS.WorldBuilder.Attack16.BlankDescriptionInANewTrigger",
	WorldBuilderAttack16NamesPrivate::Flags)

bool FWorldBuilderAttack16BlankTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack16NamesPrivate;
	for (const TCHAR* const Blank : {TEXT(""), TEXT("   "), TEXT("\n")})
	{
		FWorldBuilderDocument Document;
		FWorldBuilderObjective& Objective = Document.Mission.Objectives.AddDefaulted_GetRef();
		Objective.Kind = EObjective::ByTrigger;
		Objective.Title = Blank;
		Objective.Description = Blank;
		const FWorldBuilderTrigger Trigger = WorldBuilderObjectiveTriggers::Make(Document.Mission, 0);
		for (const EKind Kind : {EKind::SetThisTitle, EKind::SetThisDescription})
		{
			TestFalse(FString::Printf(TEXT("A new trigger for an objective with a text of %d blanks: line %d has an empty text"),
			                          FCString::Strlen(Blank), static_cast<int32>(Kind)),
			          WorldBuilderStatements::GetIsEmpty(FindAction(Trigger, Kind), EWorldBuilderField::Text));
		}
	}
	return true;
}

/**
 * Names can hold the signs that the game uses in its own texts: "{0}", "100%", a plural form. Whatever the player types must come back the
 * same in lists, in sentences, in the rule and in the title of an objective.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack16FormatTest, "RTS.WorldBuilder.Attack16.NamesWithSignsOfFormats",
	WorldBuilderAttack16NamesPrivate::Flags)

bool FWorldBuilderAttack16FormatTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack16NamesPrivate;
	const UWorldBuilderCatalog* const Catalog = NewObject<UWorldBuilderCatalog>(GetTransientPackage());
	const TArray<FString> Names = {
		TEXT("{0}"), TEXT("{1} {0}"), TEXT("{0}|plural(one=a)"), TEXT("100% %s %d"), TEXT("`{0}`"), TEXT("{"), TEXT("a}b{c"), TEXT("\\n \"x\""),
		TEXT("\u05D0\u05D1 {0}"), TEXT("\U0001F600 {0}")};
	for (const FString& Name : Names)
	{
		FWorldBuilderDocument Document;
		FWorldBuilderMission& Mission = Document.Mission;
		Mission.Points.Add(MakeRegion(Document, Name));
		FWorldBuilderObjective Objective;
		Objective.Kind = EObjective::Reach;
		Objective.PointKey = Mission.Points[0].Key;
		Objective.Title = Name;
		Mission.Objectives.Add(Objective);
		const FWorldBuilderStatement Enter = MakeStatement(EKind::UnitsEnter, Objective.PointKey);
		const TArray<FString> Texts = {
			WorldBuilderObjectiveTexts::GetRule(Objective, Mission).ToString(), WorldBuilderObjectiveTexts::GetTitle(Mission, 0).ToString(),
			WorldBuilderStatementTexts::GetSentence(Document, *Catalog, Enter).ToString(),
			WorldBuilderTriggerChoices::Get(Document, *Catalog, EWorldBuilderField::Objective, 0).Name.ToString()};
		for (const FString& Text : Texts)
		{
			TestTrue(FString::Printf(TEXT("The name \"%s\" must stand in \"%s\""), *Name, *Text), Text.Contains(Name, ESearchCase::CaseSensitive));
		}
	}
	return true;
}

/** Whatever name a player types for a variable, it gets one that is not taken, fits, and can stand between [ ] in a text. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack16VariableNamesTest, "RTS.WorldBuilder.Attack16.EveryVariableNameCanBeWritten",
	WorldBuilderAttack16NamesPrivate::Flags)

bool FWorldBuilderAttack16VariableNamesTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack16NamesPrivate;
	constexpr int32 Seed = 1616;
	constexpr int32 MostPieces = 12;
	FRandomStream Random(Seed);
	const TArray<FString> Pieces = {
		TEXT("a"), TEXT("A"), TEXT(" "), TEXT("[a]"), TEXT("]["), TEXT(" 2"), TEXT("Count"), TEXT("\U0001F600"), TEXT("\u00E9"), TEXT("wave wave")};
	TArray<FWorldBuilderVariable> Variables;
	while (Variables.Num() < WorldBuilderVariableLimits::MaxVariables)
	{
		FString Typed;
		for (int32 Left = Random.RandRange(0, MostPieces); Left > 0; --Left)
		{
			Typed += Pieces[Random.RandRange(0, Pieces.Num() - 1)];
		}
		FWorldBuilderVariable Variable;
		Variable.Id = WorldBuilderVariables::GetFreeId(Variables);
		Variable.Name = WorldBuilderVariables::MakeName(Variables, Typed, Variable.Id);
		const FString& Name = Variable.Name;
		const bool bIsTaken = Variables.ContainsByPredicate([&Name](const FWorldBuilderVariable& Other) { return Other.Name == Name; });
		const bool bFits = not Name.IsEmpty() && Name.Len() <= WorldBuilderVariableLimits::MaxNameLength && Name.TrimStartAndEnd() == Name;
		const bool bCanBeWritten = not Name.Contains(TEXT("[")) && not Name.Contains(TEXT("]"));
		TestTrue(FString::Printf(TEXT("Seed %d, \"%s\" typed as variable %d: \"%s\" is %s"), Seed, *Typed, Variables.Num(), *Name,
		                         bIsTaken ? TEXT("taken") : TEXT("too long, blank or not to be written")), bFits && bCanBeWritten && not bIsTaken);
		Variables.Add(Variable);
	}
	return true;
}

#endif
