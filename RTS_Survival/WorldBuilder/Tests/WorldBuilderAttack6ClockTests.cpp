// Copyright (C) Bas Blokzijl - All rights reserved.

// Attack round 6: the clock of the trigger runner. A match does not look at its triggers at exact times, and the same seconds may not
// give another result when they come in other pieces.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderTriggerRunner.h"
#include "WorldBuilderBranchTestParts.h"

namespace WorldBuilderAttack6ClockPrivate
{
	using namespace WorldBuilderTriggerTestParts;
	using namespace WorldBuilderBranchTestParts;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 Seed = 1945;
	constexpr int32 CountId = 1;
	constexpr double LookSeconds = 0.5;

	/** A match in which the test decides how many units are lost before the next look. */
	class FQuietWorld final : public IWorldBuilderTriggerWorld
	{
	public:
		int32 Lost = 0;

		virtual int32 CountUnitsIn(int32, EWorldBuilderTriggerSide) const override { return 0; }
		virtual int32 CountArrivals(int32) const override { return 0; }
		virtual int32 CountLiving(int32) const override { return 1; }
		virtual int32 GetObjectiveLeft(int32) const override { return 1; }
		virtual int32 GetResource(EWorldBuilderTriggerResource, EWorldBuilderTriggerSide) const override { return 0; }
		virtual ERTSGameDifficulty GetDifficulty() const override { return ERTSGameDifficulty::Normal; }
		virtual bool GetIsBaseAttacked(uint8) const override { return false; }
		virtual int32 Execute(int32, int32, const FWorldBuilderStatement&) override { return INDEX_NONE; }
		virtual void Report(const FString&) override {}

		virtual TArray<int32> ListHappened(const FWorldBuilderStatement&, bool) override
		{
			TArray<int32> Numbers;
			Numbers.Init(INDEX_NONE, Lost);
			return Numbers;
		}
	};

	TArray<FWorldBuilderVariable> MakeVariables()
	{
		return {{CountId, TEXT("Count"), EWorldBuilderVariableType::Number, 0}};
	}

	FWorldBuilderTrigger MakeEndless(const int32 Id, const FStatements& Events, const FStatements& Actions)
	{
		FWorldBuilderTrigger Trigger = MakeTrigger(Id, Events, Actions);
		Trigger.MaxRuns = WorldBuilderTriggerLimits::NoMaxRuns;
		return Trigger;
	}

	/**
	 * @brief The looks of a real match: each comes with the first frame after a half second is over, so none is exactly on time.
	 * @return The seconds between them.
	 */
	TArray<float> MakeLooksOfMatch(const double TotalSeconds, const double FrameSeconds)
	{
		TArray<float> Looks;
		double Before = 0.0;
		for (int32 Look = 1; Look * LookSeconds <= TotalSeconds; ++Look)
		{
			const double Now = FMath::CeilToDouble(Look * LookSeconds / FrameSeconds) * FrameSeconds;
			Looks.Add(static_cast<float>(Now - Before));
			Before = Now;
		}
		return Looks;
	}

	/** @return What the count of the triggers is after these looks. */
	int32 CountAfter(const TArray<FWorldBuilderTrigger>& Triggers, const TArray<float>& Looks)
	{
		FQuietWorld World;
		FWorldBuilderTriggerRunner Runner(Triggers, World, Seed, MakeVariables());
		Runner.Advance(0.f);
		for (const float Look : Looks)
		{
			Runner.Advance(Look);
		}
		return Runner.GetVariable(CountId);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack6SecondsTest, "RTS.WorldBuilder.Attack6.LoopOfOneSecondKeepsTime",
	WorldBuilderAttack6ClockPrivate::Flags)

/** "Repeat without end: wait 1 s, add 1" is how a mapmaker counts seconds. In ten minutes of a match that is about 600. */
bool FWorldBuilderAttack6SecondsTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack6ClockPrivate;
	constexpr double TotalSeconds = 600.0;
	constexpr int32 Seconds = 600;
	constexpr int32 FewSeconds = 30;
	const FStatements Round = {MakeWait(1.f), MakeVariableLine(EKind::ChangeVariable, CountId, 1)};
	const FWorldBuilderTrigger Counter =
		MakeTrigger(1, {MakeStatement(EKind::MatchStarts)}, MakeBlock(MakeStatement(EKind::RepeatForever), Round));
	TArray<float> ExactLooks;
	ExactLooks.Init(static_cast<float>(LookSeconds), FMath::RoundToInt32(TotalSeconds / LookSeconds));
	TestEqual(TEXT("With looks at exact half seconds the loop has counted 600 s"), CountAfter({Counter}, ExactLooks), Seconds);
	for (const double FramesPerSecond : {33.7, 60.5, 144.3})
	{
		const int32 Counted = CountAfter({Counter}, MakeLooksOfMatch(TotalSeconds, 1.0 / FramesPerSecond));
		TestTrue(FString::Printf(TEXT("With %.0f frames per second, 600 s of a match are %d rounds of \"wait 1 s\": each wait begins where the late ")
		                         TEXT("look was, so every round loses time"), FramesPerSecond, Counted), Counted >= Seconds - FewSeconds);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack6MinutesTest, "RTS.WorldBuilder.Attack6.EveryMinutesInLargeLooks",
	WorldBuilderAttack6ClockPrivate::Flags)

/** Five minutes in looks of half a second or of 25 s: "again and again, every 30 s" happens ten times in both. */
bool FWorldBuilderAttack6MinutesTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack6ClockPrivate;
	constexpr int32 Wanted = 10;
	FWorldBuilderStatement Clock = MakeStatement(EKind::EveryMinutes);
	Clock.Minutes = 0.5f;
	const FWorldBuilderTrigger Counter = MakeEndless(1, {Clock}, {MakeVariableLine(EKind::ChangeVariable, CountId, 1)});
	const auto Count = [&Counter](const int32 Looks, const float Seconds)
	{
		TArray<float> List;
		List.Init(Seconds, Looks);
		return CountAfter({Counter}, List);
	};
	TestEqual(TEXT("Every 30 s, in 600 looks of 0.5 s"), Count(600, 0.5f), Wanted);
	TestEqual(TEXT("Every 30 s, in 10 looks of 30 s"), Count(10, 30.f), Wanted);
	TestEqual(TEXT("Every 30 s, in 12 looks of 25 s"), Count(12, 25.f), Wanted);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack6ListenerTest, "RTS.WorldBuilder.Attack6.PauseOfAListener",
	WorldBuilderAttack6ClockPrivate::Flags)

/**
 * A trigger runs for each lost unit. Another one listens to it, with 60 s as the shortest time until it runs again. Three units that
 * are lost at once and three that are lost one after the other within two seconds may not make a difference for that pause.
 */
bool FWorldBuilderAttack6ListenerTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack6ClockPrivate;
	constexpr int32 ListenerPlace = 1;
	constexpr int32 Units = 3;
	const auto CountRuns = [](const int32 AtOnce)
	{
		FWorldBuilderTrigger Listener = MakeEndless(2, {MakeStatement(EKind::TriggerRan, 1)}, {MakeStatement(EKind::WinMatch)});
		Listener.PauseSeconds = 60.f;
		FQuietWorld World;
		FWorldBuilderTriggerRunner Runner({MakeEndless(1, {MakeStatement(EKind::AnyLost)}, {MakeStatement(EKind::PingPlace, 1)}), Listener},
		                                  World, Seed, MakeVariables());
		Runner.Advance(0.f);
		for (int32 Left = Units; Left > 0; Left -= AtOnce)
		{
			World.Lost = AtOnce;
			Runner.Advance(static_cast<float>(LookSeconds));
		}
		World.Lost = 0;
		Runner.Advance(static_cast<float>(LookSeconds));
		return Runner.GetRuns(ListenerPlace);
	};
	const int32 OneByOne = CountRuns(1);
	const int32 Together = CountRuns(Units);
	TestTrue(FString::Printf(TEXT("With a pause of 60 s the listener runs %d times when three units are lost within two seconds, but %d times ")
	                         TEXT("when they are lost at once"), OneByOne, Together), OneByOne == Together);
	return true;
}

#endif
