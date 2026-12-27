// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "HAL/PlatformTime.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderVariableText.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderMissionEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerCheck.h"
#include "WorldBuilderTriggerTestParts.h"

namespace WorldBuilderAttack30TriggersPrivate
{
	using namespace WorldBuilderTriggerTestParts;
	using EKind = EWorldBuilderStatementKind;
	using ERole = EWorldBuilderStatementRole;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 FirstId = 1;
	constexpr int32 FirstLine = 0;
	constexpr double InteractiveSeconds = 0.1;
	constexpr TCHAR VariableName[] = TEXT("Clearance");

	TSharedRef<FWorldBuilderDocument> MakeMap()
	{
		const TSharedRef<FWorldBuilderDocument> Map =
			FWorldBuilderDocument::MakeNew(TEXT("Trigger tests"), TEXT("Tester"), WorldBuilderLimits::SmallMapComponents);
		Map->Header.Type = EWorldBuilderMapType::Mission;
		return Map;
	}

	struct FBuilder
	{
		const TSharedRef<FWorldBuilderDocument> Map = MakeMap();
		const UWorldBuilderCatalog& Catalog = *NewObject<UWorldBuilderCatalog>(GetTransientPackage());
		FWorldBuilderMissionEditor MissionEditor;

		explicit FBuilder(const TSharedRef<FWorldBuilderTriggerClipboard>& Clipboard = MakeShared<FWorldBuilderTriggerClipboard>())
		{
			MissionEditor.Begin(*Map, Catalog, [](FWorldBuilderEdit&&) {});
			Triggers().UseClipboard(Clipboard, Map);
		}

		FWorldBuilderTriggerEditor& Triggers() { return MissionEditor.GetTriggers(); }
	};

	void FillVariables(FWorldBuilderMission& Mission)
	{
		for (int32 Id = FirstId; Id <= WorldBuilderVariableLimits::MaxVariables; ++Id)
		{
			Mission.Variables.Add({Id, FString::Printf(TEXT("Local %d"), Id), EWorldBuilderVariableType::Number, 0});
		}
	}

	bool CopyMessage(FBuilder& Source, const FString& Message)
	{
		Source.Map->Mission.Variables.Add({FirstId, VariableName, EWorldBuilderVariableType::Number, 0});
		Source.Map->Mission.Triggers.Add(MakeTrigger(FirstId, {MakeStatement(EKind::MatchStarts)}, {MakeMessage(*Message)}));
		Source.Triggers().SelectTrigger(FirstId);
		Source.Triggers().SelectStatement({ERole::Action, FirstLine});
		return Source.Triggers().Copy();
	}

	void MakeCallRing(FWorldBuilderMission& Mission)
	{
		constexpr int32 TriggerCount = WorldBuilderTriggerLimits::MaxTriggers;
		constexpr float Pause = WorldBuilderTriggerLimits::MinPauseSeconds;
		for (int32 Id = FirstId; Id <= TriggerCount; ++Id)
		{
			const int32 Next = Id == TriggerCount ? FirstId : Id + 1;
			FWorldBuilderTrigger Caller = MakeTrigger(Id, {}, {MakeWait(Pause), MakeStatement(EKind::RunTrigger, Next)});
			Caller.MaxRuns = WorldBuilderTriggerLimits::NoMaxRuns;
			Caller.PauseSeconds = Pause;
			Mission.Triggers.Add(MoveTemp(Caller));
		}
		Mission.Triggers[FirstLine].Events.Add(MakeStatement(EKind::MatchStarts));
	}

	void FillWithMessages(FWorldBuilderMission& Mission, const FString& Words)
	{
		constexpr int32 TriggerCount = WorldBuilderTriggerLimits::MaxTriggers / 4;
		constexpr int32 ActionsEach = WorldBuilderTriggerLimits::MaxActions / 2;
		TArray<FWorldBuilderStatement> Actions;
		Actions.Init(MakeMessage(*Words), ActionsEach);
		for (int32 Id = FirstId; Id <= TriggerCount; ++Id)
		{
			Mission.Triggers.Add(MakeTrigger(Id, {MakeStatement(EKind::MatchStarts)}, Actions));
		}
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack30TriggersBrokenTextMarkKeepsWordsTest,
	"RTS.WorldBuilder.Attack30.TriggersBrokenTextMarkKeepsWords", WorldBuilderAttack30TriggersPrivate::Flags)

bool FWorldBuilderAttack30TriggersBrokenTextMarkKeepsWordsTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack30TriggersPrivate;
	const FString OpenMark = WorldBuilderVariableTexts::MakeMark(FirstId).Left(1);
	const FString GoodWords = TEXT("Stay on the ridge until dawn.");
	constexpr int32 Limit = WorldBuilderTriggerLimits::MaxMessageLength;
	const FString Pasted = FString(TEXT("Orders ")) + OpenMark + GoodWords + FString::ChrN(Limit, TEXT('.'));
	FString Stored = WorldBuilderVariableTexts::ReadNames(Pasted, {}, nullptr);
	WorldBuilderVariableTexts::Shorten(Stored, Limit);
	return TestTrue(TEXT("The readable orders within the length limit survive one broken variable marker in pasted text"),
	                Stored.Contains(GoodWords, ESearchCase::CaseSensitive));
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack30TriggersPasteAtVariableLimitTest,
	"RTS.WorldBuilder.Attack30.TriggersPasteAtVariableLimit", WorldBuilderAttack30TriggersPrivate::Flags)

bool FWorldBuilderAttack30TriggersPasteAtVariableLimitTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack30TriggersPrivate;
	const TSharedRef<FWorldBuilderTriggerClipboard> Clipboard = MakeShared<FWorldBuilderTriggerClipboard>();
	FBuilder Source(Clipboard);
	const FString Message = FString(TEXT("Clearance level: ")) + WorldBuilderVariableTexts::MakeMark(FirstId);
	if (not TestTrue(TEXT("The source message with its variable is copied"), CopyMessage(Source, Message)))
	{
		return false;
	}
	FBuilder Destination(Clipboard);
	FillVariables(Destination.Map->Mission);
	Destination.Map->Mission.Triggers.Add(MakeTrigger(FirstId, {MakeStatement(EKind::MatchStarts)}, {}));
	Destination.Triggers().SelectTrigger(FirstId);
	const bool bPasted = Destination.Triggers().Paste();
	const FWorldBuilderStatement* const Pasted = Destination.Triggers().GetStatement();
	const bool bNamesVariable = Pasted && Pasted->Text.Contains(VariableName, ESearchCase::CaseSensitive);
	return TestTrue(TEXT("When the other map has no room for the variable, the pasted message still shows what is missing"),
	                not bPasted || bNamesVariable);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack30TriggersCheckFullCallRingTest,
	"RTS.WorldBuilder.Attack30.TriggersCheckFullCallRing", WorldBuilderAttack30TriggersPrivate::Flags)

bool FWorldBuilderAttack30TriggersCheckFullCallRingTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack30TriggersPrivate;
	const TSharedRef<FWorldBuilderDocument> Map = MakeMap();
	MakeCallRing(Map->Mission);
	const UWorldBuilderCatalog& Catalog = *NewObject<UWorldBuilderCatalog>(GetTransientPackage());
	const double Start = FPlatformTime::Seconds();
	const TArray<FWorldBuilderTriggerIssue> Issues = WorldBuilderTriggerCheck::Find(*Map, Catalog);
	const double Seconds = FPlatformTime::Seconds() - Start;
	TestTrue(TEXT("The map check still flags a trigger that keeps starting itself through other triggers"),
	         Issues.ContainsByPredicate([](const FWorldBuilderTriggerIssue& Issue)
	         {
		         return Issue.TriggerId == FirstId && Issue.Short.ToString().Contains(TEXT("without end"));
	         }));
	return TestTrue(FString::Printf(TEXT("Checking one ring of %d triggers takes %.3f seconds, within the time budget for one edit"),
	                               Map->Mission.Triggers.Num(), Seconds), Seconds <= InteractiveSeconds);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack30TriggersRenameWithManyMessagesTest,
	"RTS.WorldBuilder.Attack30.TriggersRenameWithManyMessages", WorldBuilderAttack30TriggersPrivate::Flags)

bool FWorldBuilderAttack30TriggersRenameWithManyMessagesTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack30TriggersPrivate;
	FBuilder Builder;
	const FString Words = FString::ChrN(WorldBuilderTriggerLimits::MaxMessageLength, TEXT('m'));
	FillWithMessages(Builder.Map->Mission, Words);
	Builder.Triggers().SelectTrigger(FirstId);
	constexpr bool bIsFinal = false;
	const FString NewName = TEXT("Test 1a");
	const double Start = FPlatformTime::Seconds();
	Builder.Triggers().Rename(NewName, bIsFinal);
	const double Seconds = FPlatformTime::Seconds() - Start;
	const TArray<FWorldBuilderTrigger>& Triggers = Builder.Map->Mission.Triggers;
	TestTrue(TEXT("The typed letter is in the trigger name"), Triggers[FirstLine].Name.Equals(NewName, ESearchCase::CaseSensitive));
	TestTrue(TEXT("The unrelated messages survive the rename"), Triggers.Last().Actions.Last().Text.Equals(Words, ESearchCase::CaseSensitive));
	return TestTrue(FString::Printf(TEXT("Typing one letter with %d unrelated message lines takes %.3f seconds, within the edit time budget"),
	                               Triggers.Num() * Triggers.Last().Actions.Num(), Seconds), Seconds <= InteractiveSeconds);
}

#endif
