// Copyright (C) Bas Blokzijl - All rights reserved.

// Attacks on the texts that a match shows and that the trigger screen lists: plates, clocks, messages, and names of variables in them.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Framework/Text/IRichTextMarkupParser.h"
#include "Framework/Text/RichTextMarkupProcessing.h"
#include "RTS_Survival/GameUI/Portrait/PortraitSubtitle/SubtitleTextTiming.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderVariableText.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderStatementTexts.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerSearch.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderObjectiveMission.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderShownTimer.h"
#include "WorldBuilderTriggerTestParts.h"

namespace WorldBuilderAttack16TextsPrivate
{
	using namespace WorldBuilderTriggerTestParts;
	using EKind = EWorldBuilderStatementKind;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	/** @return What a plate shows of a text: it reads marks like <b> and signs like &lt; and does not draw them. */
	FString GetDrawn(const FText& Text)
	{
		TArray<FTextLineParseResults> Lines;
		FString Output;
		FDefaultRichTextMarkupParser::Create()->Process(Lines, Text.ToString(), Output);
		FString Drawn;
		for (const FTextLineParseResults& Line : Lines)
		{
			for (const FTextRunParseResults& Run : Line.Runs)
			{
				const FTextRange& Range = Run.Name.IsEmpty() ? Run.OriginalRange : Run.ContentRange;
				Drawn += Range.BeginIndex == INDEX_NONE ? FString() : Output.Mid(Range.BeginIndex, Range.Len());
			}
		}
		return Drawn;
	}

	TArray<FWorldBuilderVariable> MakeVariables(const TArray<FString>& Names)
	{
		TArray<FWorldBuilderVariable> Variables;
		for (const FString& Name : Names)
		{
			FWorldBuilderVariable Variable;
			Variable.Id = WorldBuilderVariables::GetFreeId(Variables);
			Variable.Name = WorldBuilderVariables::MakeName(Variables, Name, Variable.Id);
			Variables.Add(Variable);
		}
		return Variables;
	}

	/** Names that look like each other, like the names of the game, or like parts of a text. */
	TArray<FWorldBuilderVariable> MakeHardVariables()
	{
		return MakeVariables({TEXT("Count"), TEXT("Count 2"), TEXT("Attacker"), TEXT("attacker (variable)"), TEXT("Units that entered"), TEXT("{0}"),
			TEXT("<b>"), TEXT("\U0001F600"), TEXT("\u0432\u043E\u043B\u043D\u0430"), TEXT("\u0412\u043E\u043B\u043D\u0430"), TEXT("100%")});
	}

	/** @return A text of words, signs and marks. It never holds a closing bracket: a player who types [Count] means the variable. */
	FString MakeMessageText(FRandomStream& Random, const TArray<FWorldBuilderVariable>& Variables)
	{
		constexpr int32 MostPieces = 14;
		constexpr int32 MarksIn = 3;
		const TArray<FString> Words = {TEXT("Hold"), TEXT(" "), TEXT("\n"), TEXT("\U0001F600"), TEXT("["), TEXT("{0}"), TEXT("Count"),
			TEXT("the bridge "), TEXT("\u05D0\u05D1"), TEXT("...")};
		FString Text = TEXT("x");
		for (int32 Left = Random.RandRange(1, MostPieces); Left > 0; --Left)
		{
			const bool bIsMark = Random.RandRange(1, MarksIn) == 1;
			const int32 Which = Random.RandRange(0, Variables.Num() + 1);
			const int32 Event = Which == Variables.Num() ? WorldBuilderFields::Cause : WorldBuilderFields::Attacker;
			const int32 Id = Variables.IsValidIndex(Which) ? Variables[Which].Id : WorldBuilderVariableTexts::GetIdOfEvent(Event);
			Text += bIsMark ? WorldBuilderVariableTexts::MakeMark(Id) : Words[Random.RandRange(0, Words.Num() - 1)];
		}
		return Text;
	}
}

/**
 * A trigger shows a timer as "Attack in" and later as "ATTACK IN": the words of a player that differ only in capitals. In co-op the host sends
 * the clocks when they are not equal, and these count as equal, so the other PC keeps the old words until the seconds change; a paused clock
 * keeps them for good. The clock on the screen compares in the same way. Nothing that a player wrote may count as equal then.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack16CapitalsTest, "RTS.WorldBuilder.Attack16.OnlyTheCapitalsChange",
	WorldBuilderAttack16TextsPrivate::Flags)

bool FWorldBuilderAttack16CapitalsTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack16TextsPrivate;
	const auto TestText = [this](const TCHAR* const What, auto Thing, FString& (*GetText)(decltype(Thing)&))
	{
		GetText(Thing) = TEXT("Attack in");
		decltype(Thing) Other = Thing;
		TestTrue(FString::Printf(TEXT("%s: the same twice is equal"), What), Thing == Other);
		GetText(Other) = TEXT("ATTACK IN");
		TestFalse(FString::Printf(TEXT("%s: \"Attack in\" and \"ATTACK IN\" are equal, so the change is not seen"), What), Thing == Other);
	};
	TestText(TEXT("Clock of a timer"), FWorldBuilderShownTimer(), +[](FWorldBuilderShownTimer& Timer) -> FString& { return Timer.Title; });
	TestText(TEXT("Point"), FWorldBuilderPoint(), +[](FWorldBuilderPoint& Point) -> FString& { return Point.Name; });
	TestText(TEXT("Shot"), FWorldBuilderShot(), +[](FWorldBuilderShot& Shot) -> FString& { return Shot.Caption; });
	TestText(TEXT("Title"), FWorldBuilderObjective(), +[](FWorldBuilderObjective& Objective) -> FString& { return Objective.Title; });
	TestText(TEXT("Description"), FWorldBuilderObjective(), +[](FWorldBuilderObjective& Each) -> FString& { return Each.Description; });
	TestText(TEXT("Variable"), FWorldBuilderVariable(), +[](FWorldBuilderVariable& Variable) -> FString& { return Variable.Name; });
	TestText(TEXT("Start of a variable"), FWorldBuilderVariable(), +[](FWorldBuilderVariable& Each) -> FString& { return Each.StartText; });
	TestText(TEXT("Trigger"), FWorldBuilderTrigger(), +[](FWorldBuilderTrigger& Trigger) -> FString& { return Trigger.Name; });
	TestText(TEXT("Comment"), FWorldBuilderTrigger(), +[](FWorldBuilderTrigger& Trigger) -> FString& { return Trigger.Comment; });
	TestText(TEXT("Message"), FWorldBuilderStatement(), +[](FWorldBuilderStatement& Statement) -> FString& { return Statement.Text; });
	TestText(TEXT("Second line"), FWorldBuilderStatement(), +[](FWorldBuilderStatement& Statement) -> FString& { return Statement.DateText; });
	TestText(TEXT("Text if unknown"), FWorldBuilderStatement(), +[](FWorldBuilderStatement& Statement) -> FString& { return Statement.ElseText; });
	return true;
}

/**
 * "The clock reads marks like <b>; the words of a map maker have none", so clocks show them as typed. The plate of an objective reads the same
 * marks, but gets the title and the description as they are: a part of what the player typed is not there in the match.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack16PlateTest, "RTS.WorldBuilder.Attack16.PlateShowsWhatWasTyped",
	WorldBuilderAttack16TextsPrivate::Flags)

bool FWorldBuilderAttack16PlateTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack16TextsPrivate;
	const TArray<FString> Typed = {TEXT("Hold the bridge"), TEXT("Tom & Jerry <3"), TEXT("a < b > c"), TEXT("Take <Hill/> now"),
		TEXT("Hold <b>all</> bridges"), TEXT("Type &lt; here"), TEXT("R&amp;D")};
	for (const FString& Text : Typed)
	{
		UWorldBuilderObjectiveMission* const Plate = NewObject<UWorldBuilderObjectiveMission>(GetTransientPackage());
		constexpr bool bIsBonus = false;
		Plate->InitObjective(FText::FromString(Text), FText::FromString(Text), bIsBonus);
		TestEqual(TEXT("Title on the plate"), GetDrawn(Plate->MissionWidgetState.MissionTitle), Text);
		TestEqual(TEXT("Description on the plate"), GetDrawn(Plate->MissionWidgetState.MissionDescription), Text);
	}
	return true;
}

/**
 * Chinese and Japanese have no spaces. A message in them is one word for the game, so it comes as one piece of up to 240 signs in a box for 80,
 * for as long as a single word needs. The pieces must "fit the subtitle box", and nothing of the message may get lost.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack16PiecesTest, "RTS.WorldBuilder.Attack16.MessageWithoutSpaces",
	WorldBuilderAttack16TextsPrivate::Flags)

bool FWorldBuilderAttack16PiecesTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack16TextsPrivate;
	constexpr int32 LongestPiece = 80;
	constexpr int32 LongestMessage = WorldBuilderTriggerLimits::MaxMessageLength;
	FString Chinese;
	FString English;
	while (Chinese.Len() < LongestMessage)
	{
		Chinese += TEXT("\u5B88\u4F4F\u5927\u6865\u3002");
	}
	while (English.Len() < LongestMessage)
	{
		English += TEXT("Hold the bridge ");
	}
	for (const FString& Message : {English, Chinese})
	{
		int32 Longest = 0;
		FString Shown;
		for (const FCinematicTranscriptSentence& Piece : SubtitleTextTiming::MakeSentences(Message))
		{
			const FString Words = FString::JoinBy(Piece.Words, TEXT(" "), &FCinematicTranscriptWord::Text);
			Longest = FMath::Max(Longest, Words.Len());
			Shown += Words;
		}
		TestTrue(FString::Printf(TEXT("Longest piece of a message that begins with \"%s\": expected at most %d signs, got %d"),
		                         *Message.Left(5), LongestPiece, Longest), Longest <= LongestPiece);
		TestEqual(TEXT("All of the message is shown"), Shown.Replace(TEXT(" "), TEXT("")), Message.Replace(TEXT(" "), TEXT("")));
	}
	return true;
}

/**
 * The player searches the triggers for words of a message. The sentence of a trigger shows a line break as a space, and the search finds words
 * across it; behind the 48 signs of the sentence it does not, although the search looks at whole messages on purpose.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack16SearchTest, "RTS.WorldBuilder.Attack16.SearchAcrossALineBreak",
	WorldBuilderAttack16TextsPrivate::Flags)

bool FWorldBuilderAttack16SearchTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack16TextsPrivate;
	const UWorldBuilderCatalog* const Catalog = NewObject<UWorldBuilderCatalog>(GetTransientPackage());
	FWorldBuilderDocument Document;
	const FString Long = TEXT("The enemy has crossed the river in the night with many tanks. ");
	for (const FString& Before : {FString(), Long})
	{
		for (const TCHAR* const Gap : {TEXT(" "), TEXT("\n"), TEXT("\r\n")})
		{
			const FWorldBuilderTrigger Trigger = MakeTrigger(1, {}, {MakeMessage(*(Before + TEXT("Hold the") + Gap + TEXT("bridge")))});
			TestTrue(FString::Printf(TEXT("\"the bridge\" is found with %s between the words, %d signs from the start"),
			                         *FString(Gap).ReplaceCharWithEscapedChar(), Before.Len()),
			         WorldBuilderTriggerSearch::GetHasWords(Document, *Catalog, Trigger, TEXT("the bridge")));
		}
	}
	return true;
}

/**
 * The box of a message shows the names of variables between [ ]; with each letter that is typed the game reads them back. Whatever else the
 * message holds, every variable must still be the same one: otherwise typing at the end changes a number in the middle.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack16ReadBackTest, "RTS.WorldBuilder.Attack16.TypingKeepsEveryVariable",
	WorldBuilderAttack16TextsPrivate::Flags)

bool FWorldBuilderAttack16ReadBackTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack16TextsPrivate;
	constexpr int32 Seed = 1602;
	constexpr int32 Messages = 400;
	FRandomStream Random(Seed);
	const TArray<FWorldBuilderVariable> Variables = MakeHardVariables();
	const FWorldBuilderTrigger Entered = MakeTrigger(1, {MakeStatement(EKind::UnitsEnter)}, {});
	for (int32 Index = 0; Index < Messages; ++Index)
	{
		const FString Text = MakeMessageText(Random, Variables);
		const FWorldBuilderTrigger* const Trigger = Index % 2 == 0 ? &Entered : nullptr;
		const FString Shown = WorldBuilderVariableTexts::FillNames(Text, Variables, Trigger);
		const FString Read = WorldBuilderVariableTexts::ReadNames(Shown, Variables, Trigger);
		if (not Read.Equals(Text, ESearchCase::CaseSensitive))
		{
			AddError(FString::Printf(TEXT("Seed %d, message %d: \"%s\" is read as other variables; now it shows \"%s\""), Seed, Index, *Shown,
			                         *WorldBuilderVariableTexts::FillNames(Read, Variables, Trigger)));
			return true;
		}
	}
	return true;
}

/** The list of triggers shows the beginning of a message. It must be the real beginning, cut between two signs, with dots only when it is cut. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack16BeginningTest, "RTS.WorldBuilder.Attack16.BeginningOfAMessage",
	WorldBuilderAttack16TextsPrivate::Flags)

bool FWorldBuilderAttack16BeginningTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack16TextsPrivate;
	constexpr int32 Seed = 1603;
	constexpr int32 Messages = 300;
	constexpr int32 LongestBeginning = 48;
	const FString Dots = TEXT("...");
	FRandomStream Random(Seed);
	const UWorldBuilderCatalog* const Catalog = NewObject<UWorldBuilderCatalog>(GetTransientPackage());
	FWorldBuilderDocument Document;
	Document.Mission.Variables = MakeHardVariables();
	const FWorldBuilderTrigger Trigger = MakeTrigger(1, {MakeStatement(EKind::UnitsEnter)}, {});
	for (int32 Index = 0; Index < Messages; ++Index)
	{
		const FWorldBuilderStatement Message = MakeMessage(*MakeMessageText(Random, Document.Mission.Variables));
		FString Listed;
		for (const FWorldBuilderSentencePart& Part : WorldBuilderStatementTexts::GetLine(Document, *Catalog, Message, &Trigger))
		{
			Listed += Part.Field == EWorldBuilderField::Text ? Part.Text.ToString() : FString();
		}
		const FString Full = WorldBuilderVariableTexts::FillNames(Message.Text, Document.Mission.Variables, &Trigger).Replace(TEXT("\n"), TEXT(" "));
		const bool bIsCut = Full.Len() > LongestBeginning;
		const FString Beginning = bIsCut ? Listed.LeftChop(Dots.Len()) : Listed;
		// Half an emoji is left out, so one sign can be missing.
		const bool bIsRight = bIsCut ? Listed.EndsWith(Dots) && Full.StartsWith(Beginning, ESearchCase::CaseSensitive)
			&& Beginning.Len() >= LongestBeginning - 1 && Beginning.Len() <= LongestBeginning : Listed.Equals(Full, ESearchCase::CaseSensitive);
		const bool bEndsHalf = not Beginning.IsEmpty() && StringConv::IsHighSurrogate(Beginning[Beginning.Len() - 1]);
		if (not bIsRight || bEndsHalf)
		{
			AddError(FString::Printf(TEXT("Seed %d, message %d: \"%s\" is listed as \"%s\""), Seed, Index, *Full, *Listed));
			return true;
		}
	}
	return true;
}

#endif
