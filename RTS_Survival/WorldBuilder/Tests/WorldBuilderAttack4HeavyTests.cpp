// Copyright (C) Bas Blokzijl - All rights reserved.

// Attacks with the largest maps: what one edit costs, what the history thinks it costs, and how long the map check takes.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "HAL/PlatformTime.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderNumbers.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatementTable.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderHistory.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderMissionEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerCheck.h"
#include "WorldBuilderTriggerTestParts.h"

namespace WorldBuilderAttack4HeavyPrivate
{
	using namespace WorldBuilderTriggerTestParts;
	using EKind = EWorldBuilderStatementKind;
	using EField = EWorldBuilderField;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr double BytesPerMegabyte = 1024.0 * 1024.0;

	/** @return As many triggers as fit on a map, that all do the same. */
	TArray<FWorldBuilderTrigger> MakeMany(const FWorldBuilderStatement& Action, const int32 ActionsEach)
	{
		TArray<FWorldBuilderStatement> Actions;
		Actions.Init(Action, ActionsEach);
		TArray<FWorldBuilderTrigger> Triggers;
		for (int32 Id = 1; Id <= WorldBuilderTriggerLimits::MaxTriggers; ++Id)
		{
			Triggers.Add(MakeTrigger(Id, {WorldBuilderStatements::Make(EKind::MatchStarts)}, Actions));
		}
		return Triggers;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack4MemoryTest, "RTS.WorldBuilder.Attack4.UndoCountsCalculatedNumbers",
	WorldBuilderAttack4HeavyPrivate::Flags)

/** The history keeps itself below a limit of memory, so it has to know what a step with calculated numbers takes. */
bool FWorldBuilderAttack4MemoryTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack4HeavyPrivate;
	constexpr int32 Triggers = 200;
	constexpr int32 ActionsEach = 10;
	FWorldBuilderStatement Wait = MakeWait(1.f);
	for (int32 Index = 0; Index < WorldBuilderNumbers::MaxSteps; ++Index)
	{
		FWorldBuilderNumberStep Step;
		Step.Source = WorldBuilderStatements::Make(EKind::FixedNumber);
		(void)WorldBuilderNumbers::Add(Wait, EField::Seconds, Step);
	}
	TArray<FWorldBuilderStatement> Actions;
	Actions.Init(Wait, ActionsEach);
	FWorldBuilderMission Mission;
	int64 InNumbers = 0;
	for (int32 Id = 1; Id <= Triggers; ++Id)
	{
		Mission.Triggers.Add(MakeTrigger(Id, {}, Actions));
		for (const FWorldBuilderStatement& Action : Mission.Triggers.Last().Actions)
		{
			InNumbers += static_cast<int64>(Action.Numbers.GetAllocatedSize());
		}
	}
	const int64 Told = WorldBuilderTriggers::GetMemoryBytes(Mission);
	TestTrue(TEXT("The numbers take memory"), InNumbers > 0);
	TestTrue(FString::Printf(TEXT("The triggers are said to take %.1f MB, but their calculated numbers alone take %.1f MB"),
	                         static_cast<double>(Told) / BytesPerMegabyte, static_cast<double>(InNumbers) / BytesPerMegabyte),
	         Told >= InNumbers);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack4LargeEditTest, "RTS.WorldBuilder.Attack4.OneEditOnTheLargestMission",
	WorldBuilderAttack4HeavyPrivate::Flags)

/** Types a name into a trigger of a full map. Every letter is an edit, so it has to be quick. */
bool FWorldBuilderAttack4LargeEditTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack4HeavyPrivate;
	constexpr int32 ActionsEach = 20;
	constexpr int32 Letters = 5;
	constexpr double MostSecondsPerLetter = 0.5;
	const UWorldBuilderCatalog* const Catalog = NewObject<UWorldBuilderCatalog>(GetTransientPackage());
	FWorldBuilderDocument Document;
	Document.Header.Type = EWorldBuilderMapType::Mission;
	Document.Mission.Triggers = MakeMany(MakeWait(1.f), ActionsEach);
	FWorldBuilderHistory History;
	FWorldBuilderMissionEditor Editor;
	Editor.Begin(Document, *Catalog, [&History](FWorldBuilderEdit&& Edit) { History.Add(MoveTemp(Edit)); });
	Editor.GetTriggers().SelectTrigger(WorldBuilderTriggerLimits::MaxTriggers);
	const double Before = FPlatformTime::Seconds();
	for (int32 Letter = 1; Letter <= Letters; ++Letter)
	{
		const bool bIsFinal = Letter == Letters;
		Editor.GetTriggers().Rename(FString::ChrN(Letter, TEXT('a')), bIsFinal);
	}
	const double PerLetter = (FPlatformTime::Seconds() - Before) / Letters;
	AddInfo(FString::Printf(TEXT("%.3f s per letter, about %.0f MB in the history"), PerLetter,
	                        static_cast<double>(WorldBuilderTriggers::GetMemoryBytes(Document.Mission)) * 2.0 / BytesPerMegabyte));
	TestEqual(TEXT("Typing one name is one step of undo"), History.GetUndoCount(), 1);
	TestEqual(TEXT("Letters in the name of the trigger"), Document.Mission.Triggers.Last().Name.Len(), Letters);
	TestTrue(FString::Printf(TEXT("One letter takes %.3f s on a map with %d triggers"), PerLetter, Document.Mission.Triggers.Num()),
	         PerLetter < MostSecondsPerLetter);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack4LargeCheckTest, "RTS.WorldBuilder.Attack4.CheckOfTheLargestMission",
	WorldBuilderAttack4HeavyPrivate::Flags)

/** The list of triggers shows their problems, so the check runs while the player works. Here every line looks for the same timer. */
bool FWorldBuilderAttack4LargeCheckTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack4HeavyPrivate;
	constexpr int32 ActionsEach = 12;
	constexpr int32 TimerId = 1;
	constexpr double MostSeconds = 1.0;
	const UWorldBuilderCatalog* const Catalog = NewObject<UWorldBuilderCatalog>(GetTransientPackage());
	FWorldBuilderDocument Document;
	Document.Header.Type = EWorldBuilderMapType::Mission;
	FWorldBuilderVariable& Timer = Document.Mission.Variables.AddDefaulted_GetRef();
	Timer.Id = TimerId;
	Timer.Name = TEXT("Clock");
	Timer.Type = EWorldBuilderVariableType::Timer;
	const auto Look = [&Document, Catalog](const FWorldBuilderStatement& Action)
	{
		Document.Mission.Triggers = MakeMany(Action, ActionsEach);
		FWorldBuilderStatement StartTimer = WorldBuilderStatements::Make(EKind::StartTimer);
		StartTimer.SetKey(EField::TimerVariable, TimerId);
		// Last, so that whoever looks for it passes all others.
		Document.Mission.Triggers.Last().Actions = {StartTimer};
		const double Before = FPlatformTime::Seconds();
		(void)WorldBuilderTriggerCheck::Find(Document, *Catalog);
		return FPlatformTime::Seconds() - Before;
	};
	const double Plain = Look(MakeWait(1.f));
	FWorldBuilderStatement ShowTimer = WorldBuilderStatements::Make(EKind::ControlTimer);
	ShowTimer.SetKey(EField::TimerVariable, TimerId);
	const double WithTimers = Look(ShowTimer);
	AddInfo(FString::Printf(TEXT("Check with waits %.3f s, with timers %.3f s"), Plain, WithTimers));
	TestTrue(FString::Printf(TEXT("The check of a full map with waits takes %.3f s"), Plain), Plain < MostSeconds);
	TestTrue(FString::Printf(TEXT("The check of a full map with %d lines about a timer takes %.3f s"),
	                         WorldBuilderTriggerLimits::MaxTriggers * ActionsEach, WithTimers), WithTimers < MostSeconds);
	return true;
}

#endif
