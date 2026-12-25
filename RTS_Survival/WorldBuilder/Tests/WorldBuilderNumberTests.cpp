// Copyright (C) Bas Blokzijl - All rights reserved.

// Numbers that the match works out, timers, waits for conditions and loops, in a match without a level.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderNumbers.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderFormulaTexts.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderTriggerRunner.h"
#include "WorldBuilderBranchTestParts.h"

namespace WorldBuilderNumberTestsPrivate
{
	using namespace WorldBuilderTriggerTestParts;
	using namespace WorldBuilderBranchTestParts;
	using EField = EWorldBuilderField;
	using EOperation = EWorldBuilderOperation;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 Seed = 1945;
	constexpr int32 Wave = 1;
	constexpr int32 Fuse = 2;
	constexpr float Look = 0.5f;

	/** A match in which the test decides what there is; it remembers every action. */
	class FNumberWorld final : public IWorldBuilderTriggerWorld
	{
	public:
		int32 Matching = 0;
		TArray<int32> Lost;
		ERTSGameDifficulty Difficulty = ERTSGameDifficulty::Normal;
		TArray<FWorldBuilderStatement> Done;

		virtual int32 CountUnitsIn(int32, EWorldBuilderTriggerSide) const override { return 0; }
		virtual int32 CountArrivals(int32) const override { return 1; }
		virtual int32 CountLiving(const int32 Key) const override { return Lost.Contains(Key) ? 0 : 1; }
		virtual int32 GetObjectiveLeft(int32) const override { return 1; }
		virtual int32 GetResource(EWorldBuilderTriggerResource, EWorldBuilderTriggerSide) const override { return 70; }
		virtual ERTSGameDifficulty GetDifficulty() const override { return Difficulty; }
		virtual bool GetIsBaseAttacked(uint8) const override { return false; }
		virtual int32 CountMatching(int32, const FWorldBuilderPlace&) const override { return Matching; }
		virtual TArray<int32> HoldMatching(int32, const FWorldBuilderPlace&) override
		{
			constexpr int32 First = -500;
			TArray<int32> Units;
			for (int32 Index = 0; Index < Matching; ++Index)
			{
				Units.Add(First - Index);
			}
			return Units;
		}
		virtual void Report(const FString&) override {}
		virtual int32 Execute(int32, int32, const FWorldBuilderStatement& Statement) override
		{
			Done.Add(Statement);
			return INDEX_NONE;
		}
		/** @return The amount of each gift so far. */
		TArray<int32> ListGifts() const
		{
			TArray<int32> Gifts;
			for (const FWorldBuilderStatement& Each : Done)
			{
				Gifts.Add(Each.Amount);
			}
			return Gifts;
		}
	};

	TArray<FWorldBuilderVariable> MakeVariables(const int32 WaveStart)
	{
		return {{Wave, TEXT("Wave"), EWorldBuilderVariableType::Number, WaveStart}, {Fuse, TEXT("Fuse"), EWorldBuilderVariableType::Timer, 0}};
	}

	FWorldBuilderStatement MakeFixed(const int32 Value)
	{
		FWorldBuilderStatement Source = MakeStatement(EKind::FixedNumber);
		Source.Value = Value;
		return Source;
	}

	FWorldBuilderStatement MakeWave()
	{
		return MakeStatement(EKind::NumberInVariable, Wave);
	}

	struct FStep
	{
		EOperation Operation = EOperation::Plus;
		FWorldBuilderStatement Source;
	};

	void Calculate(FWorldBuilderStatement& Statement, const EField Field, const TArray<FStep>& Steps)
	{
		for (const FStep& Step : Steps)
		{
			WorldBuilderNumbers::Add(Statement, Field, {Field, Step.Operation, Step.Source});
		}
	}

	/** @return A gift whose amount the match works out. */
	FWorldBuilderStatement MakeGift(const TArray<FStep>& Steps)
	{
		FWorldBuilderStatement Gift = MakeStatement(EKind::GiveResource);
		Calculate(Gift, EField::Amount, Steps);
		return Gift;
	}

	FWorldBuilderStatement MakeTimed(const EKind Kind, const float Seconds)
	{
		FWorldBuilderStatement Line = MakeStatement(Kind, Fuse);
		Line.Seconds = Seconds;
		return Line;
	}

	FWorldBuilderStatement MakeOrder(const EWorldBuilderTimerOrder Order)
	{
		FWorldBuilderStatement Line = MakeStatement(EKind::ControlTimer, Fuse);
		Line.TimerOrder = Order;
		return Line;
	}

	FStatements Join(const TArray<FStatements>& Parts)
	{
		FStatements All;
		for (const FStatements& Part : Parts)
		{
			All.Append(Part);
		}
		return All;
	}

	/** @return The gifts of a match in which these actions run at the start. */
	TArray<int32> RunOnce(FNumberWorld& World, const FStatements& Actions, const int32 WaveStart = 0, const int32 Looks = 1)
	{
		FWorldBuilderTriggerRunner Runner({MakeTrigger(1, {MakeStatement(EKind::MatchStarts)}, Actions)}, World, Seed, MakeVariables(WaveStart));
		for (int32 Index = 0; Index < Looks; ++Index)
		{
			Runner.Advance(Look);
		}
		return World.ListGifts();
	}

	void Pass(FWorldBuilderTriggerRunner& Runner, const float Seconds)
	{
		for (float Passed = 0.f; Passed < Seconds; Passed += Look)
		{
			Runner.Advance(Look);
		}
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderNumberTest, "RTS.WorldBuilder.Numbers", WorldBuilderNumberTestsPrivate::Flags)

bool FWorldBuilderNumberTest::RunTest(const FString&)
{
	using namespace WorldBuilderNumberTestsPrivate;
	const auto Work = [](const TArray<FStep>& Steps, const int32 WaveStart)
	{
		FNumberWorld World;
		const TArray<int32> Gifts = RunOnce(World, {MakeGift(Steps)}, WaveStart);
		return Gifts.Num() == 1 ? Gifts[0] : INDEX_NONE;
	};
	constexpr EOperation First = EOperation::Plus;
	TestEqual(TEXT("Wave x 20 + 10"), Work({{First, MakeWave()}, {EOperation::Times, MakeFixed(20)}, {EOperation::Plus, MakeFixed(10)}}, 4), 90);
	TestEqual(TEXT("From left to right"), Work({{First, MakeWave()}, {EOperation::Plus, MakeFixed(1)}, {EOperation::Times, MakeFixed(20)}}, 4), 100);
	TestEqual(TEXT("Dividing"), Work({{First, MakeFixed(400)}, {EOperation::Divide, MakeWave()}}, 4), 100);
	TestEqual(TEXT("Dividing by nothing changes nothing"), Work({{First, MakeFixed(400)}, {EOperation::Divide, MakeWave()}}, 0), 400);
	TestEqual(TEXT("At most"), Work({{First, MakeWave()}, {EOperation::Times, MakeFixed(100)}, {EOperation::AtMost, MakeFixed(250)}}, 4), 250);
	TestEqual(TEXT("At least"), Work({{First, MakeWave()}, {EOperation::AtLeast, MakeFixed(50)}}, 4), 50);
	TestEqual(TEXT("The rest of a division"), WorldBuilderNumbers::Work(11.0, EOperation::Remainder, 4.0), 3.0);
	TestEqual(TEXT("Never more than the field takes"), Work({{First, MakeFixed(99999)}, {EOperation::Times, MakeFixed(99999)}}, 0),
	          WorldBuilderTriggerLimits::MaxResource);
	TestEqual(TEXT("What the storage holds"), Work({{First, MakeStatement(EKind::NumberInStorage)}}, 0), 70);

	FWorldBuilderStatement ByDifficulty = MakeStatement(EKind::NumberByDifficulty);
	ByDifficulty.SetNumber(EField::ValueNormal, 100.f);
	ByDifficulty.SetNumber(EField::ValueBrutal, 300.f);
	for (const TPair<ERTSGameDifficulty, int32>& Each : {TPair<ERTSGameDifficulty, int32>(ERTSGameDifficulty::Normal, 100),
	                                                     TPair<ERTSGameDifficulty, int32>(ERTSGameDifficulty::Brutal, 300)})
	{
		FNumberWorld World;
		World.Difficulty = Each.Key;
		TestTrue(TEXT("Each difficulty has its number"), RunOnce(World, {MakeGift({{First, ByDifficulty}})}) == TArray<int32>({Each.Value}));
	}

	FWorldBuilderStatement Random = MakeStatement(EKind::RandomNumber);
	Random.Value = 13;
	Random.SecondValue = 11;
	FStatements Draws;
	constexpr int32 DrawCount = 40;
	for (int32 Index = 0; Index < DrawCount; ++Index)
	{
		Draws.Add(MakeGift({{First, Random}, {EOperation::Times, MakeFixed(10)}}));
	}
	FNumberWorld Luck;
	const TSet<int32> Drawn(RunOnce(Luck, Draws));
	TestTrue(TEXT("Every number between both comes, and no other"), Drawn.Num() == 3 && Drawn.Contains(110) && Drawn.Contains(120) && Drawn.Contains(130));

	const FWorldBuilderStatement Written = MakeStatement(EKind::GiveResource);
	FWorldBuilderStatement Gift = MakeGift({{First, MakeWave()}});
	const FWorldBuilderStatement Filled = WorldBuilderNumbers::Fill(Gift, [](const FWorldBuilderStatement&) { return 80.0; });
	const TArray<float> Results = WorldBuilderNumbers::ListResults(Gift, Filled);
	TestTrue(TEXT("Another PC gets the same number"), WorldBuilderNumbers::FillResults(Gift, Results).Amount == 80);
	WorldBuilderNumbers::Forget(Gift, EField::Amount);
	TestTrue(TEXT("Nothing is left of the steps"), Gift == Written);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFormulaTextTest, "RTS.WorldBuilder.FormulaTexts", WorldBuilderNumberTestsPrivate::Flags)

bool FWorldBuilderFormulaTextTest::RunTest(const FString&)
{
	using namespace WorldBuilderNumberTestsPrivate;
	const TSharedRef<FWorldBuilderDocument> Document =
		FWorldBuilderDocument::MakeNew(TEXT("Unit test"), TEXT("Test"), WorldBuilderLimits::SmallMapComponents);
	Document->Mission.Variables = MakeVariables(0);
	const UWorldBuilderCatalog& Catalog = *NewObject<UWorldBuilderCatalog>(GetTransientPackage());
	const auto Say = [&Document, &Catalog](const TArray<FStep>& Steps)
	{
		return WorldBuilderFormulaTexts::Get(*Document, Catalog, MakeGift(Steps), EField::Amount, nullptr).ToString();
	};
	const FString Name = Say({{EOperation::Plus, MakeWave()}});
	TestTrue(TEXT("A variable has its name"), Name.Contains(TEXT("Wave")));
	TestEqual(TEXT("Times goes first anyway"), Say({{EOperation::Plus, MakeWave()}, {EOperation::Times, MakeFixed(2)}, {EOperation::Plus, MakeFixed(1)}}),
	          Name + TEXT(" \u00D7 2 + 1"));
	TestEqual(TEXT("Brackets show what goes first"),
	          Say({{EOperation::Plus, MakeWave()}, {EOperation::Plus, MakeFixed(1)}, {EOperation::Times, MakeFixed(2)}}),
	          TEXT("(") + Name + TEXT(" + 1) \u00D7 2"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderTimerTest, "RTS.WorldBuilder.Timers", WorldBuilderNumberTestsPrivate::Flags)

bool FWorldBuilderTimerTest::RunTest(const FString&)
{
	using namespace WorldBuilderNumberTestsPrivate;
	using EOrder = EWorldBuilderTimerOrder;
	const auto Watch = [](const FStatements& Actions, const float Seconds, const bool bRepeats)
	{
		FNumberWorld World;
		FWorldBuilderStatement Start = MakeTimed(EKind::StartTimer, 10.f);
		Start.TimerRepeat = bRepeats ? EWorldBuilderTimerRepeat::Again : EWorldBuilderTimerRepeat::Once;
		FWorldBuilderTrigger Ends = MakeTrigger(2, {MakeStatement(EKind::TimerEnds, Fuse)}, {MakeStatement(EKind::WinMatch)});
		Ends.MaxRuns = WorldBuilderTriggerLimits::NoMaxRuns;
		Ends.PauseSeconds = WorldBuilderTriggerLimits::MinPauseSeconds;
		FWorldBuilderTriggerRunner Runner({MakeTrigger(1, {MakeStatement(EKind::MatchStarts)}, Join({{Start}, Actions})), Ends}, World, Seed,
		                                  MakeVariables(0));
		Pass(Runner, Seconds);
		return Runner.GetRuns(1);
	};
	constexpr bool bRepeats = true;
	TestEqual(TEXT("Not before its time"), Watch({}, 9.f, not bRepeats), 0);
	TestEqual(TEXT("Once"), Watch({}, 45.f, not bRepeats), 1);
	TestEqual(TEXT("Again and again"), Watch({}, 45.f, bRepeats), 4);
	TestEqual(TEXT("A paused one stands still"), Watch({MakeOrder(EOrder::Pause)}, 45.f, bRepeats), 0);
	TestEqual(TEXT("It goes on"), Watch({MakeOrder(EOrder::Pause), MakeWait(5.f), MakeOrder(EOrder::Resume)}, 12.f, not bRepeats), 0);
	TestEqual(TEXT("It ends as much later"), Watch({MakeOrder(EOrder::Pause), MakeWait(5.f), MakeOrder(EOrder::Resume)}, 17.f, not bRepeats), 1);
	TestEqual(TEXT("A stopped one does not end"), Watch({MakeWait(5.f), MakeOrder(EOrder::Stop)}, 45.f, bRepeats), 0);
	TestEqual(TEXT("One that begins again takes its whole time"), Watch({MakeWait(5.f), MakeOrder(EOrder::Restart)}, 12.f, not bRepeats), 0);
	FWorldBuilderStatement More = MakeStatement(EKind::AddTimerTime, Fuse);
	More.Value = 20;
	TestEqual(TEXT("With more time it ends later"), Watch({More}, 28.f, not bRepeats), 0);
	TestEqual(TEXT("But it ends"), Watch({More}, 32.f, not bRepeats), 1);
	More.Value = -8;
	TestEqual(TEXT("Less time ends it sooner"), Watch({More}, 4.f, not bRepeats), 1);

	FNumberWorld World;
	FWorldBuilderStatement Show = MakeStatement(EKind::ShowTimer, Fuse);
	Show.Text = TEXT("The bomb");
	const FStatements Actions = {MakeTimed(EKind::StartTimer, 10.f), Show, MakeWait(4.f), MakeStatement(EKind::HideTimer, Fuse)};
	FWorldBuilderTriggerRunner Runner({MakeTrigger(1, {MakeStatement(EKind::MatchStarts)}, Actions)}, World, Seed, MakeVariables(0));
	Pass(Runner, 2.f);
	const TArray<FWorldBuilderShownTimer> Shown = Runner.ListShownTimers();
	if (TestEqual(TEXT("One clock"), Shown.Num(), 1))
	{
		TestTrue(TEXT("It has its words and its time"), Shown[0].Title == TEXT("The bomb") && Shown[0].Seconds >= 7 && Shown[0].Seconds <= 9);
	}
	Pass(Runner, 4.f);
	TestEqual(TEXT("It is taken away"), Runner.ListShownTimers().Num(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderWaitUntilTest, "RTS.WorldBuilder.WaitUntil", WorldBuilderNumberTestsPrivate::Flags)

bool FWorldBuilderWaitUntilTest::RunTest(const FString&)
{
	using namespace WorldBuilderNumberTestsPrivate;
	const auto Watch = [](const float Longest, const float ReachedAfter, const float Seconds)
	{
		FNumberWorld World;
		FWorldBuilderStatement Until = MakeStatement(EKind::WaitUntil);
		Until.Seconds = Longest;
		const FStatements Scene = Join({MakeBlock(Until, {}, {MakeVariableLine(EKind::VariableIs, Wave, 1)}),
			MakeBranch({MakeStatement(EKind::WaitRanOut)}, {MakeStatement(EKind::LoseMatch)}, {MakeStatement(EKind::WinMatch)})});
		const FStatements Later = {MakeWait(ReachedAfter), MakeVariableLine(EKind::SetVariable, Wave, 1)};
		FWorldBuilderTriggerRunner Runner({MakeTrigger(1, {MakeStatement(EKind::MatchStarts)}, Scene),
			MakeTrigger(2, {MakeStatement(EKind::MatchStarts)}, Later)}, World, Seed, MakeVariables(0));
		Pass(Runner, Seconds);
		return World.Done.IsEmpty() ? EKind::Count : World.Done[0].Kind;
	};
	TestTrue(TEXT("It waits"), Watch(0.f, 20.f, 15.f) == EKind::Count);
	TestTrue(TEXT("It goes on once it is true"), Watch(0.f, 20.f, 25.f) == EKind::WinMatch);
	TestTrue(TEXT("It goes on after its longest time"), Watch(10.f, 20.f, 15.f) == EKind::LoseMatch);
	TestTrue(TEXT("In time it did not take too long"), Watch(10.f, 5.f, 15.f) == EKind::WinMatch);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderLoopTest, "RTS.WorldBuilder.Loops", WorldBuilderNumberTestsPrivate::Flags)

bool FWorldBuilderLoopTest::RunTest(const FString&)
{
	using namespace WorldBuilderNumberTestsPrivate;
	constexpr EOperation First = EOperation::Plus;
	const FWorldBuilderStatement Round = MakeStatement(EKind::NumberOfRound);
	const FWorldBuilderStatement GiveRound = MakeGift({{First, Round}, {EOperation::Times, MakeFixed(50)}});
	const FWorldBuilderStatement GiveMuch = MakeGift({{First, MakeFixed(1000)}});
	const FWorldBuilderStatement AddOne = MakeVariableLine(EKind::ChangeVariable, Wave, 1);
	FWorldBuilderStatement Times = MakeStatement(EKind::RepeatTimes);
	Times.Number = 3;
	const FWorldBuilderStatement Forever = MakeStatement(EKind::RepeatForever);
	const auto Run = [](const FStatements& Actions, const int32 Looks = 1)
	{
		FNumberWorld World;
		return RunOnce(World, Actions, 0, Looks);
	};
	TestTrue(TEXT("Three rounds, and on below"), Run(Join({MakeBlock(Times, {GiveRound}), {GiveMuch}})) == TArray<int32>({50, 100, 150, 1000}));
	FWorldBuilderStatement None = Times;
	None.Number = 0;
	TestTrue(TEXT("No round at all"), Run(Join({MakeBlock(None, {GiveRound}), {GiveMuch}})) == TArray<int32>({1000}));
	TestTrue(TEXT("The inner loop has its own rounds"), Run(MakeBlock(Times, Join({MakeBlock(Times, {GiveRound}), {GiveRound}})))
	         == TArray<int32>({50, 100, 150, 50, 50, 100, 150, 100, 50, 100, 150, 150}));
	const FStatements LeaveAtTwo = MakeBranch({MakeVariableLine(EKind::VariableIs, Wave, 2)}, {MakeStatement(EKind::LeaveLoop)});
	TestTrue(TEXT("It can be left"), Run(Join({MakeBlock(Forever, Join({{AddOne}, LeaveAtTwo, {GiveRound}})), {GiveMuch}})) == TArray<int32>({50, 1000}));
	FWorldBuilderStatement IsTwo = MakeVariableLine(EKind::VariableIs, Wave, 2, EWorldBuilderCompare::Exactly);
	const FStatements SkipTwo = MakeBranch({IsTwo}, {MakeStatement(EKind::NextRound)});
	TestTrue(TEXT("A round can be left"), Run(MakeBlock(Times, Join({{AddOne}, SkipTwo, {GiveRound}}))) == TArray<int32>({50, 150}));
	FWorldBuilderStatement IsLow = MakeVariableLine(EKind::VariableIs, Wave, 3);
	IsLow.bIsNegated = true;
	TestTrue(TEXT("While something is true"), Run(MakeBlock(MakeStatement(EKind::RepeatWhile), {AddOne, GiveRound}, {IsLow})) == TArray<int32>({50, 100, 150}));
	TestEqual(TEXT("With a wait each round takes its time"), Run(MakeBlock(Forever, {GiveMuch, MakeWait(2.f)}), 9).Num(), 3);

	constexpr int32 MostRounds = 100;
	const int32 OneLook = Run(MakeBlock(Forever, {GiveMuch})).Num();
	TestTrue(TEXT("Without a wait the match goes on"), OneLook > 0 && OneLook <= MostRounds);
	TestTrue(TEXT("So does the loop"), Run(MakeBlock(Forever, {GiveMuch}), 3).Num() > OneLook);

	FWorldBuilderStatement Ping = MakeStatement(EKind::PingPlace, INDEX_NONE);
	Ping.SetKey(EField::Place, WorldBuilderFields::Picked);
	FNumberWorld World;
	World.Matching = 4;
	World.Lost = {-501};
	(void)RunOnce(World, MakeBlock(MakeStatement(EKind::RepeatForUnits), {Ping}));
	TArray<int32> Places;
	for (const FWorldBuilderStatement& Each : World.Done)
	{
		Places.Add(Each.PointKey);
	}
	TestTrue(TEXT("One round for each unit that lives"), Places == TArray<int32>({-500, -502, -503}));
	return true;
}

#endif
