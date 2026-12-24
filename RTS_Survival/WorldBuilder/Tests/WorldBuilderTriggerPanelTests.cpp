// Copyright (C) Bas Blokzijl - All rights reserved.

// Typed numbers, long times, the bases of single players and the list of problems.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderTriggerFile.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderStatementTexts.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerCheck.h"
#include "RTS_Survival/WorldBuilder/UI/WorldBuilderNumberTexts.h"
#include "RTS_Survival/WorldBuilder/UI/WorldBuilderTimeTexts.h"
#include "RTS_Survival/WorldBuilder/UI/WorldBuilderUnitFilter.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "WorldBuilderTriggerTestParts.h"

namespace WorldBuilderTriggerPanelTestsPrivate
{
	using namespace WorldBuilderTriggerTestParts;
	using EKind = EWorldBuilderStatementKind;
	using ERole = EWorldBuilderStatementRole;
	using EOwner = EWorldBuilderOwner;

	TSharedRef<FWorldBuilderDocument> MakeMap(const EWorldBuilderMapType Type)
	{
		const TSharedRef<FWorldBuilderDocument> Document =
			FWorldBuilderDocument::MakeNew(TEXT("Unit test"), TEXT("Test"), WorldBuilderLimits::SmallMapComponents);
		Document->Header.Type = Type;
		return Document;
	}

	TArray<uint8> Write(FWorldBuilderMission& Mission)
	{
		TArray<uint8> Bytes;
		FMemoryWriter Writer(Bytes);
		WorldBuilderTriggerFile::Serialize(Writer, Mission);
		return Bytes;
	}

	/** @return The one trigger of a mission after a way through a file; empty when the file is refused. */
	TOptional<FWorldBuilderTrigger> SendThroughFile(const FWorldBuilderTrigger& Trigger)
	{
		FWorldBuilderMission Mission;
		Mission.Triggers = {Trigger};
		const TArray<uint8> Bytes = Write(Mission);
		FWorldBuilderMission Loaded;
		FMemoryReader Reader(Bytes);
		WorldBuilderTriggerFile::Serialize(Reader, Loaded);
		const bool bIsRead = not Reader.IsError() && Reader.AtEnd() && Loaded.Triggers.Num() == 1;
		return bIsRead ? Loaded.Triggers[0] : TOptional<FWorldBuilderTrigger>();
	}

	FWorldBuilderStatement MakeAttacked(const uint8 Bases)
	{
		FWorldBuilderStatement Event = MakeStatement(EKind::BaseAttacked);
		Event.Bases = Bases;
		return Event;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderNumberTextTest, "RTS.WorldBuilder.NumberTexts",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderNumberTextTest::RunTest(const FString&)
{
	using namespace WorldBuilderNumberTexts;
	TestEqual(TEXT("A number"), ParseWhole(TEXT("250")).Get(INDEX_NONE), 250);
	TestEqual(TEXT("Spaces around it"), ParseWhole(TEXT(" 7 ")).Get(INDEX_NONE), 7);
	TestTrue(TEXT("A huge one stays positive"), ParseWhole(TEXT("99999999999999999999")).Get(INDEX_NONE) > 0);
	for (const TCHAR* const Bad : {TEXT(""), TEXT("abc"), TEXT("12a"), TEXT("-5"), TEXT("1.5"), TEXT("1 2")})
	{
		TestFalse(FString::Printf(TEXT("No number: \"%s\""), Bad), ParseWhole(Bad).IsSet());
	}
	constexpr int32 FiveAndHalf = 330;
	TestEqual(TEXT("5 : 30"), ParseTime(TEXT("5"), TEXT("30")).Get(INDEX_NONE), FiveAndHalf);
	TestEqual(TEXT("No seconds"), ParseTime(TEXT("5"), TEXT("")).Get(INDEX_NONE), 300);
	TestEqual(TEXT("No minutes"), ParseTime(TEXT(""), TEXT("5")).Get(INDEX_NONE), 5);
	TestFalse(TEXT("Nothing at all"), ParseTime(TEXT(""), TEXT("")).IsSet());
	TestFalse(TEXT("Letters"), ParseTime(TEXT("5"), TEXT("x")).IsSet());
	TestEqual(TEXT("Too much in both"), ParseTime(TEXT("200"), TEXT("75")).Get(INDEX_NONE), WorldBuilderTimeLimits::LongestSeconds);
	TestTrue(TEXT("Back into the boxes"), GetMinutesPart(FiveAndHalf) == 5 && GetSecondsPart(FiveAndHalf) == 30);
	TestEqual(TEXT("Two digits"), FormatSecondsPart(FiveAndHalf + 35), FString(TEXT("05")));
	TestEqual(TEXT("Whole minutes"), WorldBuilderTimeTexts::FormatMinutes(5.f).ToString(), FString(TEXT("5 min")));
	TestEqual(TEXT("With seconds"), WorldBuilderTimeTexts::FormatMinutes(5.5f).ToString(), FString(TEXT("5:30 min")));
	TestEqual(TEXT("Less than a minute"), WorldBuilderTimeTexts::FormatSeconds(45).ToString(), FString(TEXT("45 s")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderLongTimeTest, "RTS.WorldBuilder.TriggerLongTimes",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderLongTimeTest::RunTest(const FString&)
{
	using namespace WorldBuilderTriggerPanelTestsPrivate;
	constexpr float Longest = static_cast<float>(WorldBuilderTimeLimits::LongestSeconds);
	constexpr float MinuteSeconds = static_cast<float>(WorldBuilderTimeLimits::SecondsPerMinute);
	TestEqual(TEXT("The boxes and the match know the same longest time"), WorldBuilderTriggerLimits::MaxSeconds, Longest);
	FWorldBuilderStatement Time = MakeStatement(EKind::TimePassed);
	Time.Minutes = Longest / MinuteSeconds;
	FWorldBuilderTrigger Trigger = MakeTrigger(1, {Time}, {MakeWait(Longest)});
	Trigger.PauseSeconds = Longest;
	const TOptional<FWorldBuilderTrigger> Loaded = SendThroughFile(Trigger);
	TestTrue(TEXT("99:59 comes back everywhere"), Loaded.IsSet() && Loaded.GetValue() == Trigger);
	Trigger.Events[0].Minutes = Longest;
	Trigger.Actions[0].Seconds = Longest * MinuteSeconds;
	Trigger.PauseSeconds = Longest * MinuteSeconds;
	const TOptional<FWorldBuilderTrigger> Cut = SendThroughFile(Trigger);
	if (TestTrue(TEXT("Longer ones are read"), Cut.IsSet()))
	{
		const bool bIsCut = FMath::IsNearlyEqual(Cut->Events[0].Minutes * MinuteSeconds, Longest, 0.1f)
			&& Cut->Actions[0].Seconds == Longest && Cut->PauseSeconds == Longest;
		TestTrue(TEXT("They are cut down to 99:59"), bIsCut);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderBaseOwnerFileTest, "RTS.WorldBuilder.TriggerBaseOwners",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderBaseOwnerFileTest::RunTest(const FString&)
{
	using namespace WorldBuilderTriggerPanelTestsPrivate;
	const uint8 Some = WorldBuilderFields::GetOwnerBit(EOwner::Player2) | WorldBuilderFields::GetOwnerBit(EOwner::Enemy);
	const FWorldBuilderStatement Words = MakeMessage(TEXT("Test"));
	const TOptional<FWorldBuilderTrigger> Loaded = SendThroughFile(MakeTrigger(1, {MakeAttacked(Some)}, {Words}));
	TestTrue(TEXT("The choice comes back"), Loaded.IsSet() && Loaded->Events[0].Bases == Some);
	constexpr uint8 Everything = 0xFF;
	const TOptional<FWorldBuilderTrigger> Damaged = SendThroughFile(MakeTrigger(1, {MakeAttacked(Everything)}, {Words}));
	TestTrue(TEXT("Owners that do not exist are dropped"), Damaged.IsSet() && Damaged->Events[0].Bases == WorldBuilderFields::EveryOwner);

	// Maps from before the choice wrote this event without any field.
	TArray<uint8> Bytes;
	FMemoryWriter Writer(Bytes);
	uint8 Kind = static_cast<uint8>(EKind::BaseAttacked);
	bool bIsEnabled = true;
	bool bIsNegated = false;
	int32 One = 1;
	int32 NoFields = 0;
	Writer << One << Kind << bIsEnabled << bIsNegated << NoFields;
	TArray<FWorldBuilderStatement> Old;
	FMemoryReader Reader(Bytes);
	WorldBuilderTriggerFile::SerializeStatements(Reader, Old, ERole::Event);
	TestTrue(TEXT("An old event still means every player, not the enemy"), not Reader.IsError() && Reader.AtEnd() && Old.Num() == 1
	         && Old[0].Bases == WorldBuilderFields::EveryPlayer);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderBaseOwnerTextTest, "RTS.WorldBuilder.TriggerBaseTexts",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderBaseOwnerTextTest::RunTest(const FString&)
{
	using namespace WorldBuilderTriggerPanelTestsPrivate;
	const UWorldBuilderCatalog& Catalog = *NewObject<UWorldBuilderCatalog>(GetTransientPackage());
	const TSharedRef<FWorldBuilderDocument> Alone = MakeMap(EWorldBuilderMapType::Mission);
	const TSharedRef<FWorldBuilderDocument> Together = MakeMap(EWorldBuilderMapType::Coop);
	const auto GetIsMissing = [&Catalog](const FWorldBuilderDocument& Document, const uint8 Bases)
	{
		return WorldBuilderStatementTexts::GetIsMissing(Document, Catalog, MakeAttacked(Bases), EWorldBuilderField::Bases);
	};
	const uint8 Second = WorldBuilderFields::GetOwnerBit(EOwner::Player2);
	const uint8 Enemy = WorldBuilderFields::GetOwnerBit(EOwner::Enemy);
	TestEqual(TEXT("Two players and the enemy on a co-op map"), WorldBuilderStatementTexts::ListBases(*Together).Num(), 3);
	TestTrue(TEXT("Nobody is chosen"), GetIsMissing(*Together, 0));
	TestFalse(TEXT("The ally has a base in co-op"), GetIsMissing(*Together, Second));
	TestTrue(TEXT("There is no ally alone"), GetIsMissing(*Alone, Second));
	TestFalse(TEXT("Old maps miss nothing"), GetIsMissing(*Alone, WorldBuilderFields::EveryPlayer));
	Alone->Mission.EnemyAI.bHasBase = false;
	TestTrue(TEXT("No enemy base to attack"), GetIsMissing(*Alone, Enemy));
	Alone->Mission.EnemyAI.bHasBase = true;
	TestFalse(TEXT("The enemy has a base"), GetIsMissing(*Alone, Enemy));
	const FString Sentence = WorldBuilderStatementTexts::GetSentence(*Together, Catalog, MakeAttacked(Second | Enemy)).ToString();
	const auto GetHasName = [&Sentence](const EOwner Owner)
	{
		return Sentence.Contains(WorldBuilderOwners::GetName(Owner, EWorldBuilderMapType::Coop).ToString());
	};
	TestTrue(TEXT("The sentence names the chosen ones only: ") + Sentence,
	         GetHasName(EOwner::Player2) && GetHasName(EOwner::Enemy) && not GetHasName(EOwner::Player1));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTriggerProblemTest, "RTS.WorldBuilder.TriggerProblems",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderTriggerProblemTest::RunTest(const FString&)
{
	using namespace WorldBuilderTriggerPanelTestsPrivate;
	const UWorldBuilderCatalog& Catalog = *NewObject<UWorldBuilderCatalog>(GetTransientPackage());
	const TSharedRef<FWorldBuilderDocument> Document = MakeMap(EWorldBuilderMapType::Mission);
	Document->Mission.EnemyAI.bHasBase = false;
	const FWorldBuilderStatement Words = MakeMessage(TEXT("Test"));
	const auto Look = [&](const FWorldBuilderTrigger& Trigger)
	{
		Document->Mission.Triggers = {Trigger};
		return WorldBuilderTriggerCheck::Find(*Document, Catalog);
	};
	TestEqual(TEXT("An old trigger for an attacked base has no new problem"),
	          Look(MakeTrigger(1, {MakeAttacked(WorldBuilderFields::EveryPlayer)}, {Words})).Num(), 0);
	const FWorldBuilderTrigger Incomplete = MakeTrigger(1, {FWorldBuilderStatement()}, {Words, MakeStatement(EKind::RevealRegion)});
	const TArray<FWorldBuilderTriggerIssue> Missing = Look(Incomplete);
	if (TestEqual(TEXT("One value is missing"), Missing.Num(), 1))
	{
		const FWorldBuilderTriggerIssue& Found = Missing[0];
		TestTrue(TEXT("It names the trigger and the line"), Found.TriggerId == 1 && Found.Place.Role == ERole::Action && Found.Place.Index == 1);
		TestTrue(TEXT("The map check names the trigger"), Found.Issue.Text.ToString().Contains(Incomplete.Name));
		TestTrue(TEXT("The panel shows the name itself"), not Found.Short.IsEmpty() && not Found.Short.ToString().Contains(Incomplete.Name));
	}
	const TArray<FWorldBuilderTriggerIssue> Nobody = Look(MakeTrigger(1, {MakeAttacked(0)}, {Words}));
	TestTrue(TEXT("A base of nobody is an error"), Nobody.Num() == 1 && Nobody[0].Issue.bIsError && Nobody[0].Place.Role == ERole::Event);
	const TArray<FWorldBuilderTriggerIssue> Enemy = Look(MakeTrigger(1, {MakeAttacked(WorldBuilderFields::EveryOwner)}, {Words}));
	TestTrue(TEXT("An enemy without a base is only advice"), Enemy.Num() == 1 && not Enemy[0].Issue.bIsError);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderUnitFilterTest, "RTS.WorldBuilder.UnitFilters",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderUnitFilterTest::RunTest(const FString&)
{
	using namespace WorldBuilderUnitFilters;
	using EFilter = EWorldBuilderUnitFilter;
	const auto GetOfSquad = [](const ESquadSubtype Squad)
	{
		FWorldBuilderUnitEntry Entry;
		Entry.Unit.Kind = EEnemyPlacementUnitKind::Squad;
		Entry.Unit.SquadSubtype = Squad;
		return GetOf(Entry);
	};
	TestTrue(TEXT("A gun with its crew"), GetOfSquad(ESquadSubtype::Squad_Ger_PaK38) == EFilter::TeamWeapons);
	TestTrue(TEXT("All shows everything"), GetShows(EFilter::All, EFilter::Tanks) && GetShows(EFilter::All, EFilter::All));
	TestTrue(TEXT("A filter shows its own kind only"), GetShows(EFilter::Tanks, EFilter::Tanks)
	         && not GetShows(EFilter::Tanks, EFilter::Infantry) && not GetShows(EFilter::Tanks, EFilter::All));
	const TArray<EFilter> Wanted = {EFilter::All, EFilter::Tanks, EFilter::Infantry};
	TestTrue(TEXT("Only filters that show something, in their order"),
	         ListUseful({EFilter::Infantry, EFilter::All, EFilter::Tanks, EFilter::Infantry}) == Wanted);
	TestEqual(TEXT("A list without units has only one"), ListUseful({EFilter::All}).Num(), 1);
	return true;
}

#endif
