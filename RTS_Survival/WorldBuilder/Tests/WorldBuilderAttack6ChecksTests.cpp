// Copyright (C) Bas Blokzijl - All rights reserved.

// Attack round 6: advice of the trigger screen about events of variables against what a match does, and the list of uses.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderNumbers.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderTriggerIndex.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderHistory.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderLineCheck.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderMissionEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerSearch.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderTriggerRunner.h"
#include "WorldBuilderBranchTestParts.h"

namespace WorldBuilderAttack6ChecksPrivate
{
	using namespace WorldBuilderTriggerTestParts;
	using namespace WorldBuilderBranchTestParts;
	using EField = EWorldBuilderField;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 Seed = 1945;
	constexpr int32 CountId = 1;
	constexpr int32 GoalId = 2;
	constexpr int32 AlarmId = 3;
	constexpr float LookSeconds = 0.5f;

	/** A match in which nothing happens but what the triggers do. */
	class FStillWorld final : public IWorldBuilderTriggerWorld
	{
	public:
		virtual int32 CountUnitsIn(int32, EWorldBuilderTriggerSide) const override { return 0; }
		virtual int32 CountArrivals(int32) const override { return 0; }
		virtual int32 CountLiving(int32) const override { return 1; }
		virtual int32 GetObjectiveLeft(int32) const override { return 1; }
		virtual int32 GetResource(EWorldBuilderTriggerResource, EWorldBuilderTriggerSide) const override { return 0; }
		virtual ERTSGameDifficulty GetDifficulty() const override { return ERTSGameDifficulty::Normal; }
		virtual bool GetIsBaseAttacked(uint8) const override { return false; }
		virtual int32 Execute(int32, int32, const FWorldBuilderStatement&) override { return INDEX_NONE; }
		virtual void Report(const FString&) override {}
	};

	TArray<FWorldBuilderVariable> MakeVariables()
	{
		using EHolds = EWorldBuilderVariableType;
		return {{CountId, TEXT("Count"), EHolds::Number, 3}, {GoalId, TEXT("Goal"), EHolds::Number, 10},
			{AlarmId, TEXT("Alarm"), EHolds::YesNo, 1}};
	}

	/** @return What the screen says about the only event of the first trigger; empty when nothing is wrong. */
	FString GetAdvice(const TArray<FWorldBuilderTrigger>& Triggers)
	{
		FWorldBuilderMission Mission;
		Mission.Variables = MakeVariables();
		Mission.Triggers = Triggers;
		const FWorldBuilderTriggerIndex Index(Mission);
		FWorldBuilderStatementPlace Place;
		Place.Index = 0;
		return FString::JoinBy(WorldBuilderLineCheck::Find(Mission, Index, Mission.Triggers[0], Place), TEXT(" "),
		                       [](const FWorldBuilderLineProblem& Problem) { return Problem.Text.ToString(); });
	}

	/** @return How often the first trigger runs in the first ten seconds of a match. */
	int32 CountRuns(const TArray<FWorldBuilderTrigger>& Triggers)
	{
		constexpr int32 Looks = 20;
		FStillWorld World;
		FWorldBuilderTriggerRunner Runner(Triggers, World, Seed, MakeVariables());
		for (int32 Look = 0; Look < Looks; ++Look)
		{
			Runner.Advance(LookSeconds);
		}
		return Runner.GetRuns(0);
	}

	FWorldBuilderTrigger MakeLater(const int32 Id, const float Minutes, const FWorldBuilderStatement& Action)
	{
		FWorldBuilderStatement Event = MakeStatement(EKind::TimePassed);
		Event.Minutes = Minutes;
		return MakeTrigger(Id, {Event}, {Action});
	}

	constexpr float SoonMinutes = 0.05f;
	constexpr float MuchLaterMinutes = 50.f;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack6TurnedOnTest, "RTS.WorldBuilder.Attack6.AdviceForATriggerThatIsTurnedOn",
	WorldBuilderAttack6ChecksPrivate::Flags)

/**
 * A trigger that is off waits until a number is at least 1, which it is all the time. Once another trigger turns it on it happens at
 * once, although the number does not change for a long time. The screen may not say that it needs another number first.
 */
bool FWorldBuilderAttack6TurnedOnTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack6ChecksPrivate;
	for (const bool bIsOnAtStart : {true, false})
	{
		FWorldBuilderTrigger Waiting =
			MakeTrigger(1, {MakeVariableLine(EKind::VariableReaches, CountId, 1)}, {MakeStatement(EKind::WinMatch)});
		Waiting.bIsInitiallyOn = bIsOnAtStart;
		const TArray<FWorldBuilderTrigger> Triggers = {Waiting, MakeLater(2, SoonMinutes, MakeStatement(EKind::TurnTriggerOn, 1)),
			MakeLater(3, MuchLaterMinutes, MakeVariableLine(EKind::ChangeVariable, CountId, 1))};
		const int32 Runs = CountRuns(Triggers);
		const FString Advice = GetAdvice(Triggers);
		const TCHAR* const What = bIsOnAtStart ? TEXT("On from the start") : TEXT("Turned on after 3 s");
		TestTrue(FString::Printf(TEXT("%s, the trigger runs %d times before the number changes, and the screen says \"%s\""), What, Runs, *Advice),
		         (Runs > 0) == Advice.IsEmpty());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack6TurnedOnSwitchTest, "RTS.WorldBuilder.Attack6.AdviceForASwitchThatIsYesAlready",
	WorldBuilderAttack6ChecksPrivate::Flags)

/** The same with a variable that is yes all the time, and that nothing changes: turning the trigger on is enough. */
bool FWorldBuilderAttack6TurnedOnSwitchTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack6ChecksPrivate;
	for (const bool bIsOnAtStart : {true, false})
	{
		FWorldBuilderStatement IsYes = MakeStatement(EKind::SwitchVariableChanges, AlarmId);
		IsYes.Switch = EWorldBuilderSwitch::On;
		FWorldBuilderTrigger Waiting = MakeTrigger(1, {IsYes}, {MakeStatement(EKind::WinMatch)});
		Waiting.bIsInitiallyOn = bIsOnAtStart;
		const TArray<FWorldBuilderTrigger> Triggers = {Waiting, MakeLater(2, SoonMinutes, MakeStatement(EKind::TurnTriggerOn, 1))};
		const int32 Runs = CountRuns(Triggers);
		const FString Advice = GetAdvice(Triggers);
		const TCHAR* const What = bIsOnAtStart ? TEXT("On from the start") : TEXT("Turned on after 3 s");
		TestTrue(FString::Printf(TEXT("%s, the trigger runs %d times without any change of the variable, and the screen says \"%s\""), What, Runs,
		                         *Advice), (Runs > 0) == Advice.IsEmpty());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack6MovingGoalTest, "RTS.WorldBuilder.Attack6.AdviceForACalculatedGoal",
	WorldBuilderAttack6ChecksPrivate::Flags)

/** "Count reaches Goal", where another trigger brings the goal down to the count: that happens, so it needs no advice. */
bool FWorldBuilderAttack6MovingGoalTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack6ChecksPrivate;
	FWorldBuilderStatement Reaches = MakeVariableLine(EKind::VariableReaches, CountId, 1);
	WorldBuilderNumbers::Add(Reaches, EField::Value,
	                         {EField::Value, EWorldBuilderOperation::Plus, MakeStatement(EKind::NumberInVariable, GoalId)});
	const FWorldBuilderTrigger Waiting = MakeTrigger(1, {Reaches}, {MakeStatement(EKind::WinMatch)});
	for (const int32 Changed : {CountId, GoalId})
	{
		const int32 NewValue = Changed == CountId ? 20 : 2;
		const TArray<FWorldBuilderTrigger> Triggers = {Waiting,
			MakeLater(2, SoonMinutes, MakeVariableLine(EKind::SetVariable, Changed, NewValue))};
		const int32 Runs = CountRuns(Triggers);
		const FString Advice = GetAdvice(Triggers);
		TestEqual(FString::Printf(TEXT("Another trigger sets %s to %d, and the event happens so many times"),
		                          Changed == CountId ? TEXT("Count") : TEXT("Goal"), NewValue), Runs, 1);
		TestTrue(FString::Printf(TEXT("The trigger runs %d times, but the screen warns: \"%s\""), Runs, *Advice), Advice.IsEmpty());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack6UsesTest, "RTS.WorldBuilder.Attack6.UsesOfADeletedObjective",
	WorldBuilderAttack6ChecksPrivate::Flags)

/** Shows the triggers of one objective, deletes that objective and adds a new one: the list may not go on with another objective. */
bool FWorldBuilderAttack6UsesTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack6ChecksPrivate;
	FWorldBuilderDocument Document;
	Document.Header.Type = EWorldBuilderMapType::Mission;
	const UWorldBuilderCatalog* const Catalog = NewObject<UWorldBuilderCatalog>(GetTransientPackage());
	FWorldBuilderMissionEditor Editor;
	Editor.Begin(Document, *Catalog, [](FWorldBuilderEdit&&) {});
	Editor.AddObjective();
	Editor.AddObjective();
	const FString Shown = Document.Mission.Objectives[0].Title;
	const FString Other = Document.Mission.Objectives[1].Title;
	FWorldBuilderTriggerEditor& Triggers = Editor.GetTriggers();
	Triggers.ShowUses({EField::Objective, 0});
	TestTrue(TEXT("The list shows the triggers of the first objective"), Triggers.GetUse().IsSet());
	Editor.RemoveObjective(0);
	TestFalse(TEXT("The list still shows them after the objective is gone"), Triggers.GetUse().IsSet());
	Editor.AddObjective();
	const bool bIsNarrowed = Triggers.GetUse().IsSet();
	TestFalse(FString::Printf(TEXT("After adding a new objective the list is narrowed again by itself, to the triggers of \"%s\"; the player had ")
	                          TEXT("asked for those of \"%s\", which is deleted"), *Other, *Shown), bIsNarrowed);
	return true;
}

#endif
