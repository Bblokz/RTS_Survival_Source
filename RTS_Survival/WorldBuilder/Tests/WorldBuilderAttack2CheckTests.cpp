// Copyright (C) Bas Blokzijl - All rights reserved.

// Attack round 2: what the map check says about a trigger must be what the match does with it.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatementTable.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderNumbers.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerCheck.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderTriggerRunner.h"
#include "WorldBuilderBranchTestParts.h"

namespace WorldBuilderAttack2CheckPrivate
{
	using namespace WorldBuilderTriggerTestParts;
	using namespace WorldBuilderBranchTestParts;
	using EField = EWorldBuilderField;
	using FTriggers = TArray<FWorldBuilderTrigger>;

	constexpr int32 Seed = 1945;
	constexpr int32 CountId = 1;
	constexpr int32 FuseId = 2;
	constexpr int32 SwitchId = 3;
	constexpr int32 UnitId = 4;
	constexpr float LookSeconds = 0.5f;
	constexpr int32 LooksOfTwoMinutes = 240;

	/** A match in which nothing happens but what the triggers do. */
	class FQuietWorld final : public IWorldBuilderTriggerWorld
	{
	public:
		TArray<EKind> Done;

		virtual int32 CountUnitsIn(int32, EWorldBuilderTriggerSide) const override { return 0; }
		virtual int32 CountArrivals(int32) const override { return 1; }
		virtual int32 CountLiving(int32) const override { return 1; }
		virtual int32 GetObjectiveLeft(int32) const override { return 1; }
		virtual int32 GetResource(EWorldBuilderTriggerResource, EWorldBuilderTriggerSide) const override { return 0; }
		virtual ERTSGameDifficulty GetDifficulty() const override { return ERTSGameDifficulty::Normal; }
		virtual bool GetIsBaseAttacked(uint8) const override { return false; }
		virtual void Report(const FString&) override {}
		virtual int32 Execute(int32, int32, const FWorldBuilderStatement& Statement) override
		{
			Done.Add(Statement.Kind);
			return INDEX_NONE;
		}
	};

	/** What the check says about the first trigger, and what a match does with it. */
	struct FVerdict
	{
		int32 Runs = 0;
		int32 Gifts = 0;
		int32 GiftsInOneLook = 0;
		TArray<FWorldBuilderTriggerIssue> Issues;

		int32 CountAt(const int32 Line) const
		{
			return Issues.FilterByPredicate([Line](const FWorldBuilderTriggerIssue& Each) { return Each.Place.Index == Line; }).Num();
		}

		FString ToString() const
		{
			FString Text = Issues.IsEmpty() ? FString(TEXT("nothing")) : FString();
			for (const FWorldBuilderTriggerIssue& Each : Issues)
			{
				Text += Each.Short.ToString() + TEXT(" ");
			}
			return Text;
		}
	};

	TArray<FWorldBuilderVariable> MakeVariables()
	{
		using EHolds = EWorldBuilderVariableType;
		return {{CountId, TEXT("Count"), EHolds::Number, 0}, {FuseId, TEXT("Fuse"), EHolds::Timer, 0},
			{SwitchId, TEXT("Alarm"), EHolds::YesNo, 1}, {UnitId, TEXT("Hero"), EHolds::Unit}};
	}

	FVerdict Judge(const FTriggers& Triggers)
	{
		const TSharedRef<FWorldBuilderDocument> Map =
			FWorldBuilderDocument::MakeNew(TEXT("Attack"), TEXT("Test"), WorldBuilderLimits::SmallMapComponents);
		Map->Header.Type = EWorldBuilderMapType::Mission;
		Map->Mission.Variables = MakeVariables();
		Map->Mission.Triggers = Triggers;
		const UWorldBuilderCatalog* const Catalog = NewObject<UWorldBuilderCatalog>(GetTransientPackage());
		FVerdict Verdict;
		Verdict.Issues = WorldBuilderTriggerCheck::Find(*Map, *Catalog).FilterByPredicate([&Triggers](const FWorldBuilderTriggerIssue& Each)
		{
			return Each.TriggerId == Triggers[0].Id;
		});
		FQuietWorld World;
		const auto CountGifts = [&World]
		{
			return World.Done.FilterByPredicate([](const EKind Kind) { return Kind == EKind::GiveResource; }).Num();
		};
		FWorldBuilderTriggerRunner Runner(Triggers, World, Seed, Map->Mission.Variables);
		Runner.Advance(LookSeconds);
		Verdict.GiftsInOneLook = CountGifts();
		for (int32 Look = 1; Look < LooksOfTwoMinutes; ++Look)
		{
			Runner.Advance(LookSeconds);
		}
		Verdict.Runs = Runner.GetRuns(0);
		Verdict.Gifts = CountGifts();
		return Verdict;
	}

	FWorldBuilderTrigger MakeRepeating(const int32 Id, const FStatements& Events, const FStatements& Actions)
	{
		FWorldBuilderTrigger Trigger = MakeTrigger(Id, Events, Actions);
		Trigger.MaxRuns = WorldBuilderTriggerLimits::NoMaxRuns;
		return Trigger;
	}

	FWorldBuilderTrigger MakeAtStart(const int32 Id, const FStatements& Actions)
	{
		return MakeTrigger(Id, {MakeStatement(EKind::MatchStarts)}, Actions);
	}

	FWorldBuilderStatement MakeGift() { return MakeStatement(EKind::GiveResource); }

	FWorldBuilderStatement MakeRepeat(const int32 Rounds)
	{
		FWorldBuilderStatement Repeat = MakeStatement(EKind::RepeatTimes);
		Repeat.Number = Rounds;
		return Repeat;
	}

	FWorldBuilderStatement MakeStart()
	{
		FWorldBuilderStatement Start = MakeStatement(EKind::StartTimer, FuseId);
		Start.Seconds = 5.f;
		return Start;
	}

	FWorldBuilderStatement MakeSwitch(const EKind Kind)
	{
		FWorldBuilderStatement Line = MakeStatement(Kind, SwitchId);
		Line.Switch = EWorldBuilderSwitch::On;
		return Line;
	}
}

/** @brief "Makes itself run again and again" is only true for a trigger that does. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack2CircleTest, "RTS.WorldBuilder.Attack2.CheckKnowsWhatRunsItself",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderAttack2CircleTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack2CheckPrivate;
	const auto Test = [this](const TCHAR* const What, const FStatements& Events, const FStatements& Actions)
	{
		const FVerdict Verdict = Judge({MakeRepeating(1, Events, Actions)});
		// The same with a maximum has every other remark, but not the one about running itself.
		FWorldBuilderTrigger Limited = MakeRepeating(1, Events, Actions);
		Limited.MaxRuns = WorldBuilderTriggerLimits::MostMaxRuns;
		const bool bWarns = Verdict.Issues.Num() > Judge({Limited}).Issues.Num();
		TestEqual(FString::Printf(TEXT("%s: it runs %d times in two minutes, and the check says that it %s again and again (%s)"), What, Verdict.Runs,
		                          bWarns ? TEXT("runs") : TEXT("does not run"), *Verdict.ToString()), bWarns, Verdict.Runs > 1);
	};
	constexpr float LongerThanPause = 15.f;
	const FStatements AtStart = {MakeStatement(EKind::MatchStarts)};
	Test(TEXT("A trigger that waits and then runs itself"), AtStart, {MakeGift(), MakeWait(LongerThanPause), MakeStatement(EKind::RunTrigger, 1)});
	Test(TEXT("A trigger that runs itself at once"), AtStart, {MakeGift(), MakeStatement(EKind::RunTrigger, 1)});
	Test(TEXT("A trigger whose event is that it has run"), {MakeStatement(EKind::MatchStarts), MakeStatement(EKind::TriggerRan, 1)}, {MakeGift()});
	return true;
}

/** @brief "Run a trigger" three times runs it three times, or somebody tells the mapmaker that it does not. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack2CallsTest, "RTS.WorldBuilder.Attack2.LostCallsAreNoSecret",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderAttack2CallsTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack2CheckPrivate;
	constexpr int32 Calls = 3;
	const FWorldBuilderStatement Call = MakeStatement(EKind::RunTrigger, 2);
	const FWorldBuilderTrigger Called = MakeRepeating(2, {}, {MakeGift()});
	const auto CountRemarks = [&Called](const FStatements& Actions)
	{
		return Judge({MakeAtStart(1, Actions), Called}).Issues.Num() + Judge({Called, MakeAtStart(1, Actions)}).Issues.Num();
	};
	const auto Test = [&](const TCHAR* const What, const FStatements& Actions)
	{
		const FVerdict Verdict = Judge({MakeAtStart(1, Actions), Called});
		// More than it says about a single call, which works.
		const bool bIsTold = CountRemarks(Actions) > CountRemarks({Call});
		TestTrue(FString::Printf(TEXT("%s: the other trigger runs %d times instead of %d, and the check says %s"), What, Verdict.Gifts, Calls,
		                         *Verdict.ToString()), Verdict.Gifts == Calls || bIsTold);
	};
	TestEqual(TEXT("A single call runs the other trigger once"), Judge({MakeAtStart(1, {Call}), Called}).Gifts, 1);
	Test(TEXT("Three lines \"Run a trigger\""), {Call, Call, Call});
	Test(TEXT("\"Run a trigger\" in \"Repeat 3 times\""), MakeBlock(MakeRepeat(Calls), {Call}));
	return true;
}

/** @brief "The wait took too long" is not "never true" when the wait of the round before stands below it. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack2RanOutTest, "RTS.WorldBuilder.Attack2.CheckKnowsTheWaitOfTheLastRound",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderAttack2RanOutTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack2CheckPrivate;
	constexpr int32 Never = 5;
	constexpr int32 Rounds = 3;
	// Behind the lines "Repeat" and "If".
	constexpr int32 AskLine = 2;
	FWorldBuilderStatement Until = MakeStatement(EKind::WaitUntil);
	Until.Seconds = 1.f;
	FStatements Body = MakeBranch({MakeStatement(EKind::WaitRanOut)}, {MakeGift()});
	Body.Append(MakeBlock(Until, {}, {MakeVariableLine(EKind::VariableIs, CountId, Never)}));
	const FVerdict Verdict = Judge({MakeAtStart(1, MakeBlock(MakeRepeat(Rounds), Body))});
	TestEqual(TEXT("The condition is true in the second and third round"), Verdict.Gifts, Rounds - 1);
	TestTrue(FString::Printf(TEXT("It was true %d times, so the check may not say that it never is; it says: %s"), Verdict.Gifts, *Verdict.ToString()),
	         Verdict.Gifts == 0 || Verdict.CountAt(AskLine) == 0);
	return true;
}

/** @brief The check tells about triggers that can never happen because only they themselves bring what they wait for. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack2NeverTest, "RTS.WorldBuilder.Attack2.CheckFindsWhatWaitsForItself",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderAttack2NeverTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack2CheckPrivate;
	const auto Test = [this](const TCHAR* const What, const FTriggers& Triggers)
	{
		const FVerdict Verdict = Judge(Triggers);
		TestTrue(FString::Printf(TEXT("%s: it runs %d times in two minutes, and the check says %s"), What, Verdict.Runs, *Verdict.ToString()),
		         (Verdict.Runs == 0) != Verdict.Issues.IsEmpty());
	};
	const FWorldBuilderTrigger OnTimer = MakeTrigger(1, {MakeStatement(EKind::TimerEnds, FuseId)}, {MakeStart()});
	Test(TEXT("Waits for a timer that another trigger starts"), {OnTimer, MakeAtStart(2, {MakeStart()})});
	Test(TEXT("Waits for a timer that only it starts itself"), {OnTimer});

	const FWorldBuilderTrigger OnCount =
		MakeTrigger(1, {MakeVariableLine(EKind::VariableReaches, CountId, 1)}, {MakeVariableLine(EKind::ChangeVariable, CountId, 1)});
	Test(TEXT("Waits for a number that another trigger sets"), {OnCount, MakeAtStart(2, {MakeVariableLine(EKind::SetVariable, CountId, 1)})});
	Test(TEXT("Waits for a number that only it changes itself"), {OnCount});

	const FWorldBuilderTrigger OnSwitch = MakeTrigger(1, {MakeSwitch(EKind::SwitchVariableChanges)}, {MakeGift()});
	Test(TEXT("Waits until a variable becomes yes that starts with yes and is only ever set to yes"),
	     {OnSwitch, MakeAtStart(2, {MakeSwitch(EKind::SetSwitchVariable)})});
	return true;
}

/** @brief The check sees a loop that never rests or never begins, also when another loop or a calculated number hides it. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack2RestTest, "RTS.WorldBuilder.Attack2.CheckSeesOddLoops",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderAttack2RestTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack2CheckPrivate;
	const FWorldBuilderStatement Forever = MakeStatement(EKind::RepeatForever);
	const FVerdict Plain = Judge({MakeAtStart(1, MakeBlock(Forever, {MakeGift()}))});
	TestTrue(TEXT("The check warns for a loop without end and without a wait"), Plain.CountAt(0) > 0);

	FStatements Body = MakeBlock(MakeRepeat(2), {MakeStatement(EKind::LeaveLoop)});
	Body.Add(MakeGift());
	const FVerdict Hidden = Judge({MakeAtStart(1, MakeBlock(Forever, Body))});
	TestTrue(FString::Printf(TEXT("\"Leave the loop\" of an inner loop does not end the outer one, with %d rounds in one look; the check says %s"),
	                         Hidden.GiftsInOneLook, *Hidden.ToString()), Hidden.GiftsInOneLook <= 1 || Hidden.CountAt(0) > 0);

	FWorldBuilderStatement ByRound = MakeRepeat(1);
	WorldBuilderNumbers::Add(ByRound, EField::Number, {EField::Number, EWorldBuilderOperation::Plus, MakeStatement(EKind::NumberOfRound)});
	const FVerdict Empty = Judge({MakeAtStart(1, MakeBlock(ByRound, {MakeGift()}))});
	TestTrue(FString::Printf(TEXT("\"Repeat [round of the loop] times\" in no loop has %d rounds; the check says %s"), Empty.Gifts, *Empty.ToString()),
	         Empty.Gifts > 0 || Empty.CountAt(0) > 0);
	return true;
}

/** @brief Remembering "the units just created" needs an action that creates some, just like an order to them. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack2RememberTest, "RTS.WorldBuilder.Attack2.CheckKnowsNothingWasCreated",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderAttack2RememberTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack2CheckPrivate;
	FWorldBuilderStatement Remember = WorldBuilderStatements::Make(EKind::SetUnitVariable);
	Remember.VariableId = UnitId;
	Remember.TargetKey = WorldBuilderFields::JustCreated;
	const FVerdict Order = Judge({MakeAtStart(1, {MakeStatement(EKind::OrderStop, WorldBuilderFields::JustCreated)})});
	TestTrue(TEXT("The check warns for an order to the units just created when there are none"), Order.CountAt(0) > 0);
	const FVerdict Memory = Judge({MakeAtStart(1, {Remember})});
	TestTrue(FString::Printf(TEXT("It also warns for \"Remember a unit\" with units that nothing has created; it says %s"), *Memory.ToString()),
	         Memory.CountAt(0) > 0);
	return true;
}

#endif
