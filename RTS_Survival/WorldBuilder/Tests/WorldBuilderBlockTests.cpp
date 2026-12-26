// Copyright (C) Bas Blokzijl - All rights reserved.

// If/Then/Else and variables on the map: the flat list, the texts and the file.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/WorldBuilder/Document/WorldBuilderBlocks.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderTriggerFile.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderVariableText.h"
#include "WorldBuilderBranchTestParts.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "WorldBuilderOldFiles.h"

namespace WorldBuilderBlockTestsPrivate
{
	using namespace WorldBuilderTriggerTestParts;
	using namespace WorldBuilderBranchTestParts;
	using ERole = EWorldBuilderStatementRole;
	using WorldBuilderBlocks::EArea;

	constexpr int32 BunkersId = 3;
	constexpr int32 OldVersion = 4;
	constexpr int32 NewVersion = 5;

	FWorldBuilderStatement MakeAsk() { return MakeVariableLine(EKind::VariableIs, BunkersId, 1); }
	FWorldBuilderStatement MakeWin() { return MakeStatement(EKind::WinMatch); }

	/** If, condition, Then, action, inner If with all its marks, Else, End, action. */
	FStatements MakeNested()
	{
		FStatements Then = {MakeMessage(TEXT("Yes"))};
		Then.Append(MakeBranch({}, {}));
		FStatements Lines = MakeBranch({MakeAsk()}, Then);
		Lines.Add(MakeWin());
		return Lines;
	}

	TSharedRef<FWorldBuilderDocument> MakeMap(const FStatements& Actions)
	{
		const TSharedRef<FWorldBuilderDocument> Document =
			FWorldBuilderDocument::MakeNew(TEXT("Unit test"), TEXT("Test"), WorldBuilderLimits::SmallMapComponents);
		Document->Header.Type = EWorldBuilderMapType::Mission;
		Document->Mission.Triggers = {MakeTrigger(1, {MakeStatement(EKind::MatchStarts)}, Actions)};
		return Document;
	}

	/** @return Whether a file may hold these actions; much faster than a whole map. */
	bool GetIsAccepted(const FStatements& Actions)
	{
		TArray<uint8> Bytes;
		FMemoryWriter Writer(Bytes);
		FStatements Written = Actions;
		WorldBuilderTriggerFile::SerializeStatements(Writer, Written, ERole::Action);
		FMemoryReader Reader(Bytes);
		FStatements Read;
		WorldBuilderTriggerFile::SerializeStatements(Reader, Read, ERole::Action);
		return not Reader.IsError();
	}

	int32 ReadVersion(const TArray<uint8>& File)
	{
		// Behind the four letters of the kind of file.
		int32 Version = 0;
		FMemory::Memcpy(&Version, &File[sizeof(uint32)], sizeof(Version));
		return Version;
	}

	TSharedPtr<FWorldBuilderDocument> SaveAndLoad(const FWorldBuilderDocument& Document)
	{
		FText Error;
		return FWorldBuilderDocument::FromBytes(Document.ToBytes(), Error);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderBlockListTest, "RTS.WorldBuilder.Blocks",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderBlockListTest::RunTest(const FString&)
{
	using namespace WorldBuilderBlockTestsPrivate;
	const FStatements Lines = MakeNested();
	TestTrue(TEXT("Nested ones are right"), WorldBuilderBlocks::GetIsRight(Lines));
	const WorldBuilderBlocks::FBlock Outer = WorldBuilderBlocks::Find(Lines, 0);
	TestTrue(TEXT("The outer marks"), Outer.Then == 2 && Outer.Else == 8 && Outer.End == 9);
	const TArray<WorldBuilderBlocks::FLinePlace> Places = WorldBuilderBlocks::ListPlaces(Lines);
	TestTrue(TEXT("The condition"), Places[1].Area == EArea::Conditions && Places[1].Block == 0 && Places[1].Depth == 1);
	TestTrue(TEXT("An action in Then"), Places[3].Area == EArea::Then && Places[3].Depth == 1);
	TestTrue(TEXT("Behind it"), Places[10].Area == EArea::Top && Places[10].Depth == 0);
	TestTrue(TEXT("Only what stands in no If is sure"), WorldBuilderBlocks::GetIsSure(Lines, 10) && not WorldBuilderBlocks::GetIsSure(Lines, 3));
	FStatements Off = Lines;
	Off[0].bIsEnabled = false;
	TestTrue(TEXT("An If that is off turns off what is in it"), WorldBuilderBlocks::GetIsLive(Lines, 3)
	         && not WorldBuilderBlocks::GetIsLive(Off, 3) && WorldBuilderBlocks::GetIsLive(Off, 10));

	TestFalse(TEXT("A condition alone"), WorldBuilderBlocks::GetIsRight({MakeAsk()}));
	TestFalse(TEXT("An action among the conditions"), WorldBuilderBlocks::GetIsRight(MakeBranch({MakeWin()}, {})));
	TestFalse(TEXT("A condition in Then"), WorldBuilderBlocks::GetIsRight(MakeBranch({}, {MakeAsk()})));
	FStatements Deep;
	for (int32 Depth = 1; Depth <= WorldBuilderBlocks::MaxDepth + 1; ++Depth)
	{
		Deep = MakeBranch({}, Deep);
		TestEqual(FString::Printf(TEXT("Depth %d"), Depth), WorldBuilderBlocks::GetIsRight(Deep), Depth <= WorldBuilderBlocks::MaxDepth);
	}
	constexpr int32 LongList = 6;
	int32 RightCount = 0;
	for (const FStatements& List : ListEveryOrder(LongList))
	{
		RightCount += WorldBuilderBlocks::GetIsRight(List) ? 1 : 0;
		// A wrong list never gets into a map, but nothing may run out of it either.
		for (int32 Line = 0; Line < List.Num(); ++Line)
		{
			(void)WorldBuilderBlocks::FindLineForNew(List, Line, ERole::Action);
			(void)WorldBuilderBlocks::GetIsLive(List, Line);
			const WorldBuilderBlocks::FLines Together = WorldBuilderBlocks::ListTogether(List, Line);
			TestTrue(TEXT("Lines stay in the list"), Together.Num == 0 || Together.First + Together.Num <= List.Num());
		}
	}
	TestEqual(TEXT("Six marks never fit"), RightCount, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderBlockMoveTest, "RTS.WorldBuilder.BlockMoves",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderBlockMoveTest::RunTest(const FString&)
{
	using namespace WorldBuilderBlockTestsPrivate;
	const auto MoveLine = [](FStatements& Lines, const int32 Line, const int32 Step)
	{
		return WorldBuilderBlocks::Move(Lines, WorldBuilderBlocks::ListTogether(Lines, Line), Step);
	};
	// Win, If, condition, Then, Else, End.
	FStatements Lines = {MakeWin()};
	Lines.Append(MakeBranch({MakeAsk()}, {}));
	const FStatements Before = Lines;
	TestEqual(TEXT("Down into Then"), MoveLine(Lines, 0, 1), 3);
	TestTrue(TEXT("It is there"), Lines[3].Kind == EKind::WinMatch && WorldBuilderBlocks::GetIsRight(Lines));
	TestEqual(TEXT("Into Else"), MoveLine(Lines, 3, 1), 4);
	TestEqual(TEXT("Out of it"), MoveLine(Lines, 4, 1), 5);
	TestEqual(TEXT("And no further"), MoveLine(Lines, 5, 1), static_cast<int32>(INDEX_NONE));
	TestTrue(TEXT("All the way back"), MoveLine(Lines, 5, -1) == 4 && MoveLine(Lines, 4, -1) == 3 && MoveLine(Lines, 3, -1) == 0
	         && Lines == Before);
	TestEqual(TEXT("A whole If moves at once"), MoveLine(Lines, 1, -1), 0);
	TestTrue(TEXT("With all its lines"), Lines.Last().Kind == EKind::WinMatch && Lines[1].Kind == EKind::VariableIs);
	TestEqual(TEXT("Then does not move"), MoveLine(Lines, 2, 1), static_cast<int32>(INDEX_NONE));
	TestEqual(TEXT("A condition stays in its If"), MoveLine(Lines, 1, 1), static_cast<int32>(INDEX_NONE));

	TestEqual(TEXT("A new action behind the If"), WorldBuilderBlocks::FindLineForNew(Lines, 0, ERole::Action), 5);
	TestEqual(TEXT("At the end of Then"), WorldBuilderBlocks::FindLineForNew(Lines, 2, ERole::Action), 3);
	TestEqual(TEXT("At the end of Else"), WorldBuilderBlocks::FindLineForNew(Lines, 3, ERole::Action), 4);
	TestEqual(TEXT("A new condition of the If"), WorldBuilderBlocks::FindLineForNew(Lines, 0, ERole::Condition), 2);
	TestEqual(TEXT("From an action it is one of the trigger"), WorldBuilderBlocks::FindLineForNew(Lines, 5, ERole::Condition),
	          static_cast<int32>(INDEX_NONE));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderVariableTextTest, "RTS.WorldBuilder.VariableTexts",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderVariableTextTest::RunTest(const FString&)
{
	using namespace WorldBuilderVariableTexts;
	using namespace WorldBuilderBlockTestsPrivate;
	const TArray<FWorldBuilderVariable> Variables = {{1, TEXT("Left"), EWorldBuilderVariableType::Number, 4}, {BunkersId, TEXT("Bunkers"), EWorldBuilderVariableType::Number, -2}};
	const FString Text = ReadNames(TEXT("[Bunkers] of [Left], not [Tanks]"), Variables);
	TestTrue(TEXT("Names become marks"), ListIds(Text) == TArray<int32>{BunkersId, 1});
	TestEqual(TEXT("The editor shows the names"), FillNames(Text, Variables), FString(TEXT("[Bunkers] of [Left], not [Tanks]")));
	TestEqual(TEXT("The match shows the numbers"), Fill(Text, {TEXT("7"), TEXT("-8")}), FString(TEXT("7 of -8, not [Tanks]")));
	TestEqual(TEXT("A word that is missing"), Fill(Text, {TEXT("7")}), FString(TEXT("7 of , not [Tanks]")));
	TestEqual(TEXT("The first numbers"), FillStart(Text, Variables), FString(TEXT("-2 of 4, not [Tanks]")));
	TArray<FWorldBuilderVariable> Renamed = Variables;
	Renamed[1].Name = TEXT("Pits");
	TestEqual(TEXT("Another name"), FillNames(Text, Renamed), FString(TEXT("[Pits] of [Left], not [Tanks]")));
	FString Less = Text;
	ForgetMissing(Less, {Variables[0]});
	TestEqual(TEXT("A variable that is gone leaves nothing"), FillNames(Less, Variables), FString(TEXT(" of [Left], not [Tanks]")));
	TestEqual(TEXT("An old text stays as it is"), Fill(TEXT("{0} [Left] 5"), {TEXT("1")}), FString(TEXT("{0} [Left] 5")));
	FString Cut = TEXT("ab") + MakeMark(BunkersId);
	Shorten(Cut, Cut.Len() - 1);
	TestEqual(TEXT("No half marks"), Cut, FString(TEXT("ab")));

	TestEqual(TEXT("A name that is taken"), WorldBuilderVariables::MakeName(Variables, TEXT("Left"), INDEX_NONE), FString(TEXT("Left 2")));
	TestEqual(TEXT("Its own name"), WorldBuilderVariables::MakeName(Variables, TEXT(" [Left] "), 1), FString(TEXT("Left")));
	TestFalse(TEXT("Never without a name"), WorldBuilderVariables::MakeName(Variables, TEXT("[]"), 1).IsEmpty());
	TestEqual(TEXT("The first free id"), WorldBuilderVariables::GetFreeId(Variables), 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderBranchFileTest, "RTS.WorldBuilder.BranchFile",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderBranchFileTest::RunTest(const FString&)
{
	using namespace WorldBuilderBlockTestsPrivate;
	const TSharedRef<FWorldBuilderDocument> Plain = MakeMap({MakeMessage(TEXT("Test"))});
	TestEqual(TEXT("A map without the new things is for older games too"), ReadVersion(Plain->ToBytes()), OldVersion);

	FStatements Actions = MakeNested();
	Actions[3].Text = TEXT("Left: ") + WorldBuilderVariableTexts::MakeMark(BunkersId);
	Actions[0].Needs = EWorldBuilderNeeds::AnyCondition;
	Actions.Add(MakeVariableLine(EKind::ChangeVariable, BunkersId, -5));
	FWorldBuilderStatement Destroy = MakeStatement(EKind::DestroyTarget, WorldBuilderFields::Cause);
	FWorldBuilderStatement Ping = MakeStatement(EKind::PingPlace, WorldBuilderFields::Cause);
	Actions.Append({Destroy, Ping});
	const TSharedRef<FWorldBuilderDocument> Map = MakeMap(Actions);
	Map->Mission.Variables = {{BunkersId, TEXT("Bunkers"), EWorldBuilderVariableType::Number, -7}, {1, TEXT("Other"), EWorldBuilderVariableType::Number, 0}};
	const TArray<uint8> File = Map->ToBytes();
	TestEqual(TEXT("Older games refuse this one"), ReadVersion(File), NewVersion);
	const TSharedPtr<FWorldBuilderDocument> Loaded = SaveAndLoad(*Map);
	if (not TestTrue(TEXT("It is read again"), Loaded.IsValid()))
	{
		return false;
	}
	TestTrue(TEXT("The variables come back"), Loaded->Mission.Variables == Map->Mission.Variables);
	TestTrue(TEXT("The lines come back"), Loaded->Mission.Triggers == Map->Mission.Triggers);
	FWorldBuilderMapHeader Header;
	TestTrue(TEXT("The list of maps can read it"), FWorldBuilderDocument::ReadHeader(File, Header));

	constexpr uint8 VariableSection = 20;
	FText Error;
	const TSharedPtr<FWorldBuilderDocument> Without =
		FWorldBuilderDocument::FromBytes(FWorldBuilderOldFile::Make(File, {VariableSection}), Error);
	if (TestTrue(TEXT("Without its variables it is read"), Without.IsValid()))
	{
		const FStatements& Read = Without->Mission.Triggers[0].Actions;
		TestTrue(TEXT("What named them is empty"), Read[1].VariableId == INDEX_NONE && Read[3].Text == TEXT("Left: "));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderBranchDamageTest, "RTS.WorldBuilder.BranchDamage",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderBranchDamageTest::RunTest(const FString&)
{
	using namespace WorldBuilderBlockTestsPrivate;
	int32 Accepted = 0;
	const int32 OneBlock = WorldBuilderBlocks::MakeEmpty().Num();
	for (const FStatements& List : ListEveryOrder(OneBlock))
	{
		Accepted += GetIsAccepted(List) ? 1 : 0;
	}
	TestEqual(TEXT("Only If, Then, Else, End in this order"), Accepted, 1);
	TestFalse(TEXT("A condition among the actions"), GetIsAccepted({MakeAsk()}));
	TestFalse(TEXT("A whole map with an If alone"), SaveAndLoad(*MakeMap({MakeStatement(EKind::IfBlock)})).IsValid());
	FStatements TooDeep;
	for (int32 Depth = 0; Depth <= WorldBuilderBlocks::MaxDepth; ++Depth)
	{
		TooDeep = MakeBranch({}, TooDeep);
	}
	TestFalse(TEXT("Too deep"), SaveAndLoad(*MakeMap(TooDeep)).IsValid());
	FStatements TooLong;
	TooLong.Init(MakeWin(), WorldBuilderTriggerLimits::MaxActions + 1);
	TestFalse(TEXT("Too long"), SaveAndLoad(*MakeMap(TooLong)).IsValid());

	const TSharedRef<FWorldBuilderDocument> Map = MakeMap({MakeWin()});
	TArray<FWorldBuilderVariable>& Variables = Map->Mission.Variables;
	Variables = {{1, TEXT("One"), EWorldBuilderVariableType::Number, MAX_int32}, {2, TEXT("[One]"), EWorldBuilderVariableType::Number, 0}, {3, TEXT(""), EWorldBuilderVariableType::Number, 0}};
	const TSharedPtr<FWorldBuilderDocument> Odd = SaveAndLoad(*Map);
	if (TestTrue(TEXT("Odd variables are no reason to refuse a map"), Odd.IsValid()) && Odd->Mission.Variables.Num() == 3)
	{
		const TArray<FWorldBuilderVariable>& Read = Odd->Mission.Variables;
		TestEqual(TEXT("Too much is cut down"), Read[0].Start, WorldBuilderVariableLimits::MaxValue);
		TestTrue(TEXT("Each has a name of its own"), Read[0].Name != Read[1].Name && not Read[2].Name.IsEmpty());
	}
	Variables = {{1, TEXT("One"), EWorldBuilderVariableType::Number, 0}, {1, TEXT("Two"), EWorldBuilderVariableType::Number, 0}};
	TestFalse(TEXT("Two with one id"), SaveAndLoad(*Map).IsValid());
	Variables = {{0, TEXT("One"), EWorldBuilderVariableType::Number, 0}};
	TestFalse(TEXT("An impossible id"), SaveAndLoad(*Map).IsValid());
	Variables.Reset();
	for (int32 Id = 1; Id <= WorldBuilderVariableLimits::MaxVariables + 1; ++Id)
	{
		Variables.Add({Id, FString::FromInt(Id), EWorldBuilderVariableType::Number, 0});
	}
	TestFalse(TEXT("Too many"), SaveAndLoad(*Map).IsValid());
	return true;
}

#endif
