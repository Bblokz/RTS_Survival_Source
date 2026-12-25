// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/WorldBuilder/Document/WorldBuilderObjectiveProgress.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderShownActions.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderTriggerEffects.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderTriggerRunner.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderWaitingAttack.h"
#include "WorldBuilderTriggerTestParts.h"

namespace WorldBuilderTriggerRunTestsPrivate
{
	using namespace WorldBuilderTriggerTestParts;
	using EKind = EWorldBuilderStatementKind;

	constexpr int32 RegionKey = 11;
	constexpr int32 ForceKey = 12;
	constexpr int32 Seed = 1945;
	constexpr float MinuteSeconds = 60.f;

	/** A match of which the test decides everything. */
	class FTestWorld final : public IWorldBuilderTriggerWorld
	{
	public:
		int32 Units = 0;
		int32 Arrivals = 0;
		int32 Living = 0;
		int32 ObjectiveLeft = 1;
		int32 Resource = 0;
		ERTSGameDifficulty Difficulty = ERTSGameDifficulty::Normal;
		// Whose bases are under attack, as FWorldBuilderStatement::Bases.
		uint8 Attacked = 0;
		TArray<EKind> Done;
		// By place in the list of triggers.
		TArray<int32> DoneBy;
		// What each action was about.
		TArray<int32> Targets;
		// What came of the last action that brought units; counts down, as in a match.
		int32 LastSent = INDEX_NONE;
		TArray<FString> Reports;

		virtual int32 CountUnitsIn(int32, EWorldBuilderTriggerSide) const override { return Units; }
		virtual int32 CountArrivals(int32) const override { return Arrivals; }
		virtual int32 CountLiving(int32) const override { return Living; }
		virtual int32 GetObjectiveLeft(int32) const override { return ObjectiveLeft; }
		virtual int32 GetResource(EWorldBuilderTriggerResource, EWorldBuilderTriggerSide) const override { return Resource; }
		virtual ERTSGameDifficulty GetDifficulty() const override { return Difficulty; }
		virtual bool GetIsBaseAttacked(const uint8 Owners) const override { return (Owners & Attacked) != 0; }
		virtual void Report(const FString& Text) override { Reports.Add(Text); }
		virtual int32 Execute(const int32 Trigger, int32, const FWorldBuilderStatement& Statement) override
		{
			Done.Add(Statement.Kind);
			DoneBy.Add(Trigger);
			Targets.Add(Statement.TargetKey);
			const bool bBringsUnits = Statement.Kind == EKind::CreateUnits || Statement.Kind == EKind::SendForce;
			return bBringsUnits ? --LastSent : INDEX_NONE;
		}
	};

	FWorldBuilderStatement MakeTimed(const EKind Kind, const float Minutes)
	{
		FWorldBuilderStatement Statement = MakeStatement(Kind);
		Statement.Minutes = Minutes;
		return Statement;
	}

	/** @return A trigger that repeats without holding anything back for longer than it must. */
	FWorldBuilderTrigger MakeRepeating(const int32 Id, const TArray<FWorldBuilderStatement>& Events,
	                                   const TArray<FWorldBuilderStatement>& Actions)
	{
		FWorldBuilderTrigger Trigger = MakeTrigger(Id, Events, Actions);
		Trigger.MaxRuns = WorldBuilderTriggerLimits::NoMaxRuns;
		Trigger.PauseSeconds = WorldBuilderTriggerLimits::MinPauseSeconds;
		return Trigger;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTriggerEventTest, "RTS.WorldBuilder.TriggerEvents",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderTriggerEventTest::RunTest(const FString&)
{
	using namespace WorldBuilderTriggerRunTestsPrivate;
	const FWorldBuilderStatement Win = MakeStatement(EKind::WinMatch);
	/** Counts how often the event of a trigger happens before and after the world changes, and changes a second time. */
	const auto Watch = [&Win](const FWorldBuilderStatement& Event, const TFunctionRef<void(FTestWorld&, bool)> Change)
	{
		FTestWorld World;
		constexpr bool bHappens = true;
		constexpr float Step = 2.f;
		Change(World, not bHappens);
		FWorldBuilderTriggerRunner Runner({MakeRepeating(1, {Event}, {Win})}, World, Seed);
		TArray<int32> Runs;
		for (const bool bNow : {not bHappens, bHappens, bHappens, not bHappens, bHappens})
		{
			Change(World, bNow);
			Runner.Advance(Step);
			Runs.Add(Runner.GetRuns(0));
		}
		return Runs;
	};
	const TArray<int32> OnEachChange = {0, 1, 1, 1, 2};
	TestTrue(TEXT("Units enter"), OnEachChange == Watch(MakeStatement(EKind::UnitsEnter, RegionKey),
	         [](FTestWorld& World, const bool bNow) { World.Units = bNow ? 3 : 0; }));
	const TArray<int32> OnEachLeaving = {0, 0, 0, 1, 1};
	TestTrue(TEXT("Units leave"), OnEachLeaving == Watch(MakeStatement(EKind::UnitsLeave, RegionKey),
	         [](FTestWorld& World, const bool bNow) { World.Units = bNow ? 3 : 0; }));
	TestTrue(TEXT("Something is destroyed"), OnEachChange == Watch(MakeStatement(EKind::TargetDestroyed, ForceKey),
	         [](FTestWorld& World, const bool bNow) { World.Arrivals = 1; World.Living = bNow ? 0 : 2; }));
	TestTrue(TEXT("What never came is not destroyed"), Watch(MakeStatement(EKind::TargetDestroyed, ForceKey),
	         [](FTestWorld&, bool) {}).Last() == 0);
	TestTrue(TEXT("A force arrives each time"), OnEachChange == Watch(MakeStatement(EKind::ForceArrived, ForceKey),
	         [](FTestWorld& World, const bool bNow) { World.Arrivals += bNow && World.Living == 0 ? 1 : 0; World.Living = bNow ? 1 : 0; }));
	TestTrue(TEXT("The base is attacked"), OnEachChange == Watch(MakeStatement(EKind::BaseAttacked),
	         [](FTestWorld& World, const bool bNow) { World.Attacked = bNow ? WorldBuilderFields::GetOwnerBit(EWorldBuilderOwner::Player1) : 0; }));
	TestTrue(TEXT("A resource is reached"), OnEachChange == Watch(MakeStatement(EKind::ResourceReached),
	         [](FTestWorld& World, const bool bNow) { World.Resource = bNow ? 1000 : 999; }));
	TestTrue(TEXT("An objective is completed"), OnEachChange == Watch(MakeStatement(EKind::ObjectiveCompleted, 0),
	         [](FTestWorld& World, const bool bNow) { World.ObjectiveLeft = bNow ? FWorldBuilderObjectiveProgress::Done : 1; }));
	TestTrue(TEXT("An objective fails"), OnEachChange == Watch(MakeStatement(EKind::ObjectiveFailed, 0),
	         [](FTestWorld& World, const bool bNow) { World.ObjectiveLeft = bNow ? FWorldBuilderObjectiveProgress::Lost : 1; }));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTriggerBaseTest, "RTS.WorldBuilder.TriggerBases",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderTriggerBaseTest::RunTest(const FString&)
{
	using namespace WorldBuilderTriggerRunTestsPrivate;
	const auto GetBit = [](const EWorldBuilderOwner Owner) { return WorldBuilderFields::GetOwnerBit(Owner); };
	const auto GetRuns = [](const uint8 Asked, const uint8 Attacked)
	{
		FTestWorld World;
		FWorldBuilderStatement Event = MakeStatement(EKind::BaseAttacked);
		Event.Bases = Asked;
		FWorldBuilderTriggerRunner Runner({MakeTrigger(1, {Event}, {MakeStatement(EKind::WinMatch)})}, World, Seed);
		constexpr float Step = 2.f;
		Runner.Advance(Step);
		World.Attacked = Attacked;
		Runner.Advance(Step);
		return Runner.GetRuns(0);
	};
	const uint8 First = GetBit(EWorldBuilderOwner::Player1);
	const uint8 Second = GetBit(EWorldBuilderOwner::Player2);
	const uint8 Enemy = GetBit(EWorldBuilderOwner::Enemy);
	TestEqual(TEXT("The base of the second player"), GetRuns(Second, Second), 1);
	TestEqual(TEXT("The base of another player"), GetRuns(Second, First), 0);
	TestEqual(TEXT("One of two is enough"), GetRuns(First | Enemy, Enemy), 1);
	TestEqual(TEXT("Every player is not the enemy"), GetRuns(WorldBuilderFields::EveryPlayer, Enemy), 0);
	TestEqual(TEXT("Nobody's base is never attacked"), GetRuns(0, WorldBuilderFields::EveryOwner), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTriggerTimeTest, "RTS.WorldBuilder.TriggerTime",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderTriggerTimeTest::RunTest(const FString&)
{
	using namespace WorldBuilderTriggerRunTestsPrivate;
	FTestWorld World;
	const TArray<FWorldBuilderTrigger> Triggers = {
		MakeTrigger(1, {MakeStatement(EKind::MatchStarts)}, {MakeMessage(TEXT("One")), MakeWait(10.f), MakeStatement(EKind::WinMatch)}),
		MakeTrigger(2, {MakeTimed(EKind::TimePassed, 1.f)}, {MakeMessage(TEXT("Two"))}),
		MakeRepeating(3, {MakeTimed(EKind::EveryMinutes, 1.f)}, {MakeStatement(EKind::GiveResource)}),
		MakeTrigger(4, {MakeTimed(EKind::EveryMinutes, 1.f)}, {MakeStatement(EKind::TakeResource)})
	};
	FWorldBuilderTriggerRunner Runner(Triggers, World, Seed);
	TestEqual(TEXT("Nothing happens before the match"), Runner.CountHappened(), 0);
	Runner.Advance(0.f);
	TestTrue(TEXT("The first actions come at once"), World.Done.Num() == 1 && World.Done[0] == EKind::ShowMessage && Runner.GetIsWaiting(0));
	for (int32 Look = 0; Look < 100; ++Look)
	{
		Runner.Advance(0.f);
	}
	TestTrue(TEXT("Without time nothing goes on"), Runner.GetIsWaiting(0) && World.Done.Num() == 1);
	Runner.Advance(9.f);
	TestTrue(TEXT("The wait is not over"), Runner.GetIsWaiting(0));
	Runner.Advance(2.f);
	TestTrue(TEXT("The rest comes after the wait"), not Runner.GetIsWaiting(0) && World.Done.Last() == EKind::WinMatch);
	Runner.Advance(MinuteSeconds);
	TestEqual(TEXT("A time passes"), Runner.GetRuns(1), 1);
	Runner.Advance(MinuteSeconds);
	Runner.Advance(MinuteSeconds);
	TestEqual(TEXT("One that repeats comes again"), Runner.GetRuns(2), 3);
	TestTrue(TEXT("The others run once"), Runner.GetRuns(0) == 1 && Runner.GetRuns(1) == 1 && Runner.GetRuns(3) == 1);
	TestEqual(TEXT("All of them have happened"), Runner.CountHappened(), Triggers.Num());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTriggerConditionTest, "RTS.WorldBuilder.TriggerConditions",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderTriggerConditionTest::RunTest(const FString&)
{
	using namespace WorldBuilderTriggerRunTestsPrivate;
	/** @return Whether a trigger with these conditions runs in a world like this one. */
	const auto GetRuns = [](const TArray<FWorldBuilderStatement>& Conditions, FTestWorld World, const bool bNeedsAll = true)
	{
		FWorldBuilderTrigger Trigger = MakeTrigger(1, {MakeStatement(EKind::MatchStarts)}, {MakeStatement(EKind::WinMatch)});
		Trigger.Conditions = Conditions;
		Trigger.bNeedsAllConditions = bNeedsAll;
		FWorldBuilderTriggerRunner Runner({Trigger}, World, Seed);
		Runner.Advance(MinuteSeconds);
		return Runner.GetRuns(0) == 1;
	};
	FTestWorld World;
	World.Units = 5;
	World.Difficulty = ERTSGameDifficulty::Hard;
	World.Resource = 500;
	FWorldBuilderStatement Units = MakeStatement(EKind::UnitsInRegion, RegionKey);
	Units.Number = 5;
	FWorldBuilderStatement Few = Units;
	Few.Compare = EWorldBuilderCompare::AtMost;
	Few.Number = 4;
	TestTrue(TEXT("Enough units"), GetRuns({Units}, World));
	TestFalse(TEXT("Too many units"), GetRuns({Few}, World));
	Few.bIsNegated = true;
	TestTrue(TEXT("The opposite is true"), GetRuns({Few}, World));
	FWorldBuilderStatement Hard = MakeStatement(EKind::DifficultyIsAtLeast);
	TestTrue(TEXT("Hard is hard enough"), GetRuns({Hard}, World));
	Hard.Difficulty = ERTSGameDifficulty::Brutal;
	TestFalse(TEXT("Hard is not brutal"), GetRuns({Hard}, World));
	TestTrue(TEXT("One of two is enough"), GetRuns({Hard, Units}, World, false));
	TestFalse(TEXT("Or both are needed"), GetRuns({Hard, Units}, World));
	Hard.bIsEnabled = false;
	TestTrue(TEXT("One that is off does not count"), GetRuns({Hard}, World));
	TestTrue(TEXT("The time"), GetRuns({MakeTimed(EKind::TimeIsAfter, 1.f)}, World));
	TestFalse(TEXT("The time is over"), GetRuns({MakeTimed(EKind::TimeIsBefore, 1.f)}, World));
	TestTrue(TEXT("The storage"), GetRuns({MakeStatement(EKind::HasResource)}, World));
	TestTrue(TEXT("An open objective"), GetRuns({MakeStatement(EKind::ObjectiveIsOpen, 0)}, World));
	TestFalse(TEXT("It is not done"), GetRuns({MakeStatement(EKind::ObjectiveIsDone, 0)}, World));
	TestFalse(TEXT("One that misses its region is never true"), GetRuns({MakeStatement(EKind::UnitsInRegion)}, World));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTriggerCallTest, "RTS.WorldBuilder.TriggerCalls",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderTriggerCallTest::RunTest(const FString&)
{
	using namespace WorldBuilderTriggerRunTestsPrivate;
	FTestWorld World;
	FWorldBuilderTrigger Sleeper = MakeTrigger(2, {MakeTimed(EKind::TimePassed, 0.f)}, {MakeStatement(EKind::WinMatch)});
	Sleeper.bIsInitiallyOn = false;
	FWorldBuilderTrigger CalledSleeper = Sleeper;
	CalledSleeper.Id = 7;
	FWorldBuilderTrigger Unused = MakeTrigger(9, {}, {MakeStatement(EKind::WinMatch)});
	Unused.bIsEnabled = false;
	const TArray<FWorldBuilderTrigger> Triggers = {
		MakeTrigger(1, {MakeTimed(EKind::TimePassed, 1.f)}, {MakeStatement(EKind::TurnTriggerOn, 2), MakeStatement(EKind::RunTrigger, 3)}),
		Sleeper,
		MakeTrigger(3, {}, {MakeStatement(EKind::EndQuietTime)}),
		MakeTrigger(4, {MakeStatement(EKind::TriggerRan, 3)}, {MakeStatement(EKind::LoseMatch)}),
		MakeTrigger(5, {MakeTimed(EKind::TimePassed, 0.f)}, {MakeStatement(EKind::TurnTriggerOff, 6)}),
		MakeTrigger(6, {MakeTimed(EKind::TimePassed, 0.5f)}, {MakeStatement(EKind::WinMatch)}),
		CalledSleeper,
		MakeTrigger(8, {MakeTimed(EKind::TimePassed, 1.f)}, {MakeStatement(EKind::RunTrigger, 7), MakeStatement(EKind::RunTrigger, 9)}),
		Unused
	};
	FWorldBuilderTriggerRunner Runner(Triggers, World, Seed);
	Runner.Advance(1.f);
	TestTrue(TEXT("One that is off waits"), Runner.CountHappened() == 1 && Runner.GetRuns(4) == 1);
	Runner.Advance(MinuteSeconds);
	Runner.Advance(1.f);
	TestEqual(TEXT("It is turned on"), Runner.GetRuns(1), 1);
	TestEqual(TEXT("One is run by another"), Runner.GetRuns(2), 1);
	TestEqual(TEXT("One waits for another"), Runner.GetRuns(3), 1);
	TestEqual(TEXT("One is turned off in time"), Runner.GetRuns(5), 0);
	TestEqual(TEXT("One that is off still runs for another"), Runner.GetRuns(6), 1);
	TestEqual(TEXT("One that is not used in the match never runs"), Runner.GetRuns(8), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTriggerJustCreatedTest, "RTS.WorldBuilder.TriggerJustCreated",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderTriggerJustCreatedTest::RunTest(const FString&)
{
	using namespace WorldBuilderTriggerRunTestsPrivate;
	constexpr float Pause = 5.f;
	FWorldBuilderStatement Create = MakeStatement(EKind::CreateUnits, RegionKey);
	Create.UnitId = TEXT("test_unit");
	const FWorldBuilderStatement Send = MakeStatement(EKind::SendForce, ForceKey);
	FWorldBuilderStatement Attack = MakeStatement(EKind::OrderAttack, RegionKey);
	Attack.TargetKey = WorldBuilderFields::JustCreated;
	FWorldBuilderStatement Named = Attack;
	Named.TargetKey = ForceKey;
	FTestWorld World;
	FWorldBuilderTriggerRunner Runner({
		MakeTrigger(1, {MakeStatement(EKind::MatchStarts)}, {Attack, Create, Attack, Named, Send, MakeWait(Pause), Attack}),
		MakeTrigger(2, {MakeTimed(EKind::TimePassed, 0.f)}, {Attack})
	}, World, Seed);
	Runner.Advance(1.f);
	const TArray<EKind> First = {EKind::CreateUnits, EKind::OrderAttack, EKind::OrderAttack, EKind::SendForce};
	TestTrue(TEXT("Nobody attacks before units are created, nor in another trigger"), World.Done == First);
	TestEqual(TEXT("Both are reported"), World.Reports.FilterByPredicate([](const FString& Report)
	{
		return Report.Contains(TEXT("a value is unknown"));
	}).Num(), 2);
	if (World.Targets.Num() == First.Num())
	{
		TestEqual(TEXT("The created units attack"), World.Targets[1], -2);
		TestEqual(TEXT("A force of the map keeps its own key"), World.Targets[2], ForceKey);
	}
	Runner.Advance(Pause + 1.f);
	TestTrue(TEXT("After a wait the last that were sent attack"), World.Done.Last() == EKind::OrderAttack && World.Targets.Last() == -3);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderWaitingAttackTest, "RTS.WorldBuilder.TriggerWaitingAttack",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderWaitingAttackTest::RunTest(const FString&)
{
	constexpr double GiveUp = 60.0;
	constexpr double Late = 1000.0;
	FWorldBuilderSentUnits Units;
	FWorldBuilderWaitingAttack Force(Units, FWorldBuilderGivenOrder());
	TestTrue(TEXT("A force may take long to come"), Force.Look({}, Late).IsEmpty() && not Force.GetIsOver());
	TArray<int32> Ordered;
	for (int32 Look = 0; Look < FWorldBuilderWaitingAttack::LooksUntilOrder; ++Look)
	{
		TestTrue(TEXT("The first unit waits a moment"), Ordered.IsEmpty());
		Ordered = Force.Look({true, false}, Late + Look);
	}
	const TArray<int32> First = {0};
	TestTrue(TEXT("Then it attacks, and the one that still loads does not"), Ordered == First);
	TestTrue(TEXT("Nobody gets the order twice"), Force.Look({true, false, true}, Late + 5.0).IsEmpty() && not Force.GetIsOver());
	Ordered = Force.Look({true, false, true}, Late + FWorldBuilderWaitingAttack::LastUnitSeconds);
	const TArray<int32> Others = {1, 2};
	TestTrue(TEXT("At the end all others get it"), Ordered == Others && Force.GetIsOver());

	Units.GiveUpSeconds = GiveUp;
	FWorldBuilderWaitingAttack Nobody(Units, FWorldBuilderGivenOrder());
	(void)Nobody.Look({}, 1.0);
	TestFalse(TEXT("Created units may take a moment"), Nobody.GetIsOver());
	(void)Nobody.Look({}, GiveUp);
	TestTrue(TEXT("The order ends when they never come"), Nobody.GetIsOver());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderShownActionTest, "RTS.WorldBuilder.TriggerShownActions",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderShownActionTest::RunTest(const FString&)
{
	constexpr bool bStays = true;
	constexpr bool bFromHost = true;
	constexpr int32 MarkTrigger = 1;
	constexpr int32 MessageTrigger = 2;
	/** Which triggers a PC shows after one look at the list: a message only when it is not old. */
	const auto Show = [](FWorldBuilderShownReader& Reader, const FWorldBuilderShownActions& Host, const bool bHasArrived)
	{
		TArray<int32> Shown;
		const TArray<FWorldBuilderShownAction> Nothing;
		Reader.Read(bHasArrived ? Host.GetAll() : Nothing, bHasArrived, [&Shown](const FWorldBuilderShownAction& Each, const bool bIsOld)
		{
			if (Each.Trigger == MarkTrigger || not bIsOld)
			{
				Shown.Add(Each.Trigger);
			}
		});
		return Shown;
	};
	FWorldBuilderShownActions Host;
	FWorldBuilderShownReader Player;
	TestTrue(TEXT("Nothing at the start"), Show(Player, Host, bFromHost).IsEmpty());
	Host.Add(MarkTrigger, 0, bStays, 1.0);
	Host.Add(MessageTrigger, 0, not bStays, 1.0);
	const TArray<int32> Both = {MarkTrigger, MessageTrigger};
	TestTrue(TEXT("Who is there from the start sees everything once"), Show(Player, Host, bFromHost) == Both);
	TestTrue(TEXT("And not again"), Show(Player, Host, bFromHost).IsEmpty());

	const TArray<int32> OnlyMark = {MarkTrigger};
	FWorldBuilderShownReader Early;
	TestTrue(TEXT("Who comes back before the list sees nothing yet"), Show(Early, Host, not bFromHost).IsEmpty());
	TestTrue(TEXT("The late list brings only the mark"), Show(Early, Host, bFromHost) == OnlyMark);
	FWorldBuilderShownReader Late;
	TestTrue(TEXT("So does a list that was there first"), Show(Late, Host, bFromHost) == OnlyMark);
	Host.Add(MessageTrigger, 0, not bStays, 2.0);
	const TArray<int32> OnlyMessage = {MessageTrigger};
	TestTrue(TEXT("New messages come in both cases"), Show(Early, Host, bFromHost) == OnlyMessage && Show(Late, Host, bFromHost) == OnlyMessage);

	for (int32 Index = 0; Index < FWorldBuilderShownActions::MaxPassing * 2; ++Index)
	{
		Host.Add(MessageTrigger, Index, not bStays, 3.0);
	}
	TestEqual(TEXT("Many messages do not push out the mark"), Host.GetAll()[0].Trigger, MarkTrigger);
	TestEqual(TEXT("There is a limit for messages"), Host.GetAll().Num(), FWorldBuilderShownActions::MaxPassing + 1);
	Host.ForgetOld(3.0 + FWorldBuilderShownActions::KeepSeconds + 1.0);
	TestTrue(TEXT("Old messages go, the mark stays"), Host.GetAll().Num() == 1 && Host.GetAll()[0].Trigger == MarkTrigger);
	Host.Add(MarkTrigger, 0, bStays, 20.0);
	TestEqual(TEXT("The same mark is there once"), Host.GetAll().Num(), 1);
	TestTrue(TEXT("Its new time counts"), Show(Player, Host, bFromHost).Num() == 1);

	using namespace WorldBuilderTriggerEffects;
	using EKind = EWorldBuilderStatementKind;
	TestTrue(TEXT("An objective that starts is news"), GetIsNews(EKind::StartObjective, FWorldBuilderObjectiveProgress::Waiting));
	TestFalse(TEXT("One that is over is not"), GetIsNews(EKind::StartObjective, FWorldBuilderObjectiveProgress::Done));
	TestFalse(TEXT("Nor is one that is open"), GetIsNews(EKind::StartObjective, 1));
	TestTrue(TEXT("A message always is"), GetIsNews(EKind::ShowMessage, FWorldBuilderObjectiveProgress::Done));
	TestFalse(TEXT("Units are not shown"), GetIsNews(EKind::CreateUnits, FWorldBuilderObjectiveProgress::Waiting));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTriggerLoopTest, "RTS.WorldBuilder.TriggerLoops",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderTriggerLoopTest::RunTest(const FString&)
{
	using namespace WorldBuilderTriggerRunTestsPrivate;
	FTestWorld World;
	const TArray<FWorldBuilderTrigger> Circle = {
		MakeRepeating(1, {MakeStatement(EKind::MatchStarts)}, {MakeStatement(EKind::RunTrigger, 2)}),
		MakeRepeating(2, {}, {MakeStatement(EKind::RunTrigger, 1), MakeStatement(EKind::RunTrigger, 2)})
	};
	FWorldBuilderTriggerRunner Runner(Circle, World, Seed);
	Runner.Advance(1.f);
	TestTrue(TEXT("A circle runs each only once in a look"), Runner.GetRuns(0) == 1 && Runner.GetRuns(1) == 1);
	Runner.Advance(1.f);
	TestTrue(TEXT("And comes to rest"), Runner.GetRuns(0) == 1 && Runner.GetRuns(1) == 1);

	// No map can hold a trigger without a pause; the runner must still come to an end with one.
	TArray<FWorldBuilderTrigger> Endless = Circle;
	Endless[0].PauseSeconds = 0.f;
	Endless[1].PauseSeconds = 0.f;
	Endless[0].Events = {MakeTimed(EKind::EveryMinutes, 0.f)};
	FTestWorld EndlessWorld;
	FWorldBuilderTriggerRunner EndlessRunner(Endless, EndlessWorld, Seed);
	EndlessRunner.Advance(1.f);
	EndlessRunner.Advance(1.f);
	const int32 Warnings = EndlessWorld.Reports.FilterByPredicate([](const FString& Report)
	{
		return Report.Contains(TEXT("without end"));
	}).Num();
	TestEqual(TEXT("An endless circle is reported once"), Warnings, 1);
	TestTrue(TEXT("It ends"), EndlessRunner.GetRuns(0) + EndlessRunner.GetRuns(1) <= WorldBuilderTriggerLimits::MaxTriggers * 4);

	// As many as one trigger can run: the first runs all others, and each of those runs all others too.
	constexpr int32 CrowdSize = 30;
	TArray<FWorldBuilderTrigger> Crowd;
	for (int32 Id = 1; Id <= CrowdSize; ++Id)
	{
		FWorldBuilderTrigger& Trigger = Crowd.Add_GetRef(MakeRepeating(Id, {MakeTimed(EKind::EveryMinutes, 0.f)}, {}));
		for (int32 Other = 1; Other <= CrowdSize; ++Other)
		{
			Trigger.Actions.Add(MakeStatement(EKind::RunTrigger, Other));
		}
	}
	FWorldBuilderTriggerRunner CrowdRunner(Crowd, World, Seed);
	constexpr int32 Looks = 20;
	for (int32 Look = 0; Look < Looks; ++Look)
	{
		CrowdRunner.Advance(1.f);
	}
	int32 Most = 0;
	for (int32 Index = 0; Index < Crowd.Num(); ++Index)
	{
		Most = FMath::Max(Most, CrowdRunner.GetRuns(Index));
	}
	TestTrue(TEXT("None runs more than once in a look"), Most > 1 && Most <= Looks);
	return true;
}

#endif
