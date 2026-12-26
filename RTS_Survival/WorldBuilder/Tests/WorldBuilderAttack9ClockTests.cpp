// Copyright (C) Bas Blokzijl - All rights reserved.

// Attack round 9: two things of a trigger that should take equally long, and intervals that the match works out.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Math/RandomStream.h"
#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderNumbers.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderTriggerRunner.h"
#include "WorldBuilderBranchTestParts.h"

namespace WorldBuilderAttack9ClockPrivate
{
	using namespace WorldBuilderTriggerTestParts;
	using namespace WorldBuilderBranchTestParts;
	using EField = EWorldBuilderField;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 Seed = 1945;
	constexpr int32 CountId = 1;
	constexpr int32 GapId = 2;
	constexpr int32 FuseId = 3;
	constexpr double LookSeconds = 0.5;
	// Of a PC with 30 frames per second.
	constexpr double SlowestFrame = 1.0 / 30.0;

	/** A match without anything on the map. */
	class FEmptyWorld final : public IWorldBuilderTriggerWorld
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
		return {{CountId, TEXT("Count"), EWorldBuilderVariableType::Number, 0}, {GapId, TEXT("Gap"), EWorldBuilderVariableType::Number, 0},
			{FuseId, TEXT("Fuse"), EWorldBuilderVariableType::Timer, 0}};
	}

	/** @return A trigger that runs every time, with the pause that each new one has. */
	FWorldBuilderTrigger MakeEndless(const int32 Id, const FStatements& Events, const FStatements& Actions)
	{
		FWorldBuilderTrigger Trigger = MakeTrigger(Id, Events, Actions);
		Trigger.MaxRuns = WorldBuilderTriggerLimits::NoMaxRuns;
		return Trigger;
	}

	/** @return The seconds between the looks of a match: each comes with the first frame after its half second, so never exactly on time. */
	TArray<float> MakeLooks(const double TotalSeconds, const double LongestFrame)
	{
		FRandomStream Random(Seed);
		TArray<float> Looks = {0.f};
		double Before = 0.0;
		for (int32 Look = 1; Look * LookSeconds <= TotalSeconds; ++Look)
		{
			const double Now = Look * LookSeconds + LongestFrame * Random.FRand();
			Looks.Add(static_cast<float>(Now - Before));
			Before = Now;
		}
		return Looks;
	}

	void Play(FWorldBuilderTriggerRunner& Runner, const TArray<float>& Looks)
	{
		for (const float Look : Looks)
		{
			Runner.Advance(Look);
		}
	}

	FWorldBuilderStatement MakeStart(const float Seconds, const EWorldBuilderTimerRepeat Repeat)
	{
		FWorldBuilderStatement Start = MakeStatement(EKind::StartTimer, FuseId);
		Start.Seconds = Seconds;
		Start.TimerRepeat = Repeat;
		return Start;
	}

	/** @return "Every ... minutes", with the number from this source. */
	FWorldBuilderStatement MakeEvery(const FWorldBuilderStatement& Source)
	{
		FWorldBuilderStatement Every = MakeStatement(EKind::EveryMinutes);
		WorldBuilderNumbers::Add(Every, EField::Minutes, {EField::Minutes, EWorldBuilderOperation::Plus, Source});
		return Every;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack9CallTest, "RTS.WorldBuilder.Attack9.WaveEveryTenSeconds",
	WorldBuilderAttack9ClockPrivate::Flags)

/**
 * "Repeat without end: run Spawn wave, wait 10 s". Spawn wave has the pause of 10 s that every new trigger has, and the map check has no
 * remark. A look that comes a hundredth of a second sooner after its half second than the one before may not cost a wave.
 */
bool FWorldBuilderAttack9CallTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack9ClockPrivate;
	constexpr double TotalSeconds = 295.0;
	constexpr int32 Waves = 30;
	constexpr int32 WavePlace = 1;
	const FWorldBuilderTrigger Wave = MakeEndless(2, {}, {MakeStatement(EKind::WinMatch)});
	const FStatements Round = {MakeStatement(EKind::RunTrigger, 2), MakeWait(Wave.PauseSeconds)};
	TestEqual(TEXT("The pause of a new trigger"), Wave.PauseSeconds, 10.f);
	const auto CountWaves = [&](const double LongestFrame)
	{
		FEmptyWorld World;
		FWorldBuilderTriggerRunner Runner(
			{MakeTrigger(1, {MakeStatement(EKind::MatchStarts)}, MakeBlock(MakeStatement(EKind::RepeatForever), Round)), Wave}, World, Seed,
			MakeVariables());
		Play(Runner, MakeLooks(TotalSeconds, LongestFrame));
		return Runner.GetRuns(WavePlace);
	};
	TestEqual(TEXT("Waves in 295 s with looks at exact half seconds"), CountWaves(0.0), Waves);
	TestEqual(TEXT("Waves in 295 s with looks as in a match (seed 1945): one is lost each time that the pause counts as a hair too short"),
	          CountWaves(SlowestFrame), Waves);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack9FollowerTest, "RTS.WorldBuilder.Attack9.FollowerOfAClock",
	WorldBuilderAttack9ClockPrivate::Flags)

/**
 * A timer of 10 s sets off "Spawn wave" again and again, and "Warn the player" waits for "Spawn wave has run", with the usual pause of 10 s.
 * Each wave gets its warning.
 */
bool FWorldBuilderAttack9FollowerTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack9ClockPrivate;
	constexpr double TotalSeconds = 305.0;
	constexpr float TimerSeconds = 10.f;
	constexpr int32 Waves = 30;
	constexpr int32 WavePlace = 1;
	constexpr int32 WarningPlace = 2;
	FEmptyWorld World;
	FWorldBuilderTriggerRunner Runner(
		{MakeTrigger(1, {MakeStatement(EKind::MatchStarts)}, {MakeStart(TimerSeconds, EWorldBuilderTimerRepeat::Again)}),
			MakeEndless(2, {MakeStatement(EKind::TimerEnds, FuseId)}, {MakeStatement(EKind::WinMatch)}),
			MakeEndless(3, {MakeStatement(EKind::TriggerRan, 2)}, {MakeStatement(EKind::WinMatch)})}, World, Seed, MakeVariables());
	Play(Runner, MakeLooks(TotalSeconds, SlowestFrame));
	TestEqual(TEXT("Waves in 305 s"), Runner.GetRuns(WavePlace), Waves);
	TestEqual(TEXT("Warnings for them, with looks as in a match (seed 1945)"), Runner.GetRuns(WarningPlace), Waves);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack9FuseTest, "RTS.WorldBuilder.Attack9.TimerAndWaitAgree",
	WorldBuilderAttack9ClockPrivate::Flags)

/**
 * "Wait 1 s, start Fuse: 5 s, wait 5 s, if Fuse is stopped the bomb goes off." The wait and the timer begin together and take equally
 * long, so the bomb goes off every time and not in half of the matches.
 */
bool FWorldBuilderAttack9FuseTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack9ClockPrivate;
	constexpr int32 Bombs = 40;
	constexpr double TotalSeconds = 260.0;
	constexpr float FuseSeconds = 5.f;
	FWorldBuilderStatement IsOut = MakeStatement(EKind::TimerIs, FuseId);
	IsOut.TimerState = EWorldBuilderTimerState::Stopped;
	FStatements Round = {MakeWait(1.f), MakeStart(FuseSeconds, EWorldBuilderTimerRepeat::Once), MakeWait(FuseSeconds)};
	Round.Append(MakeBranch({IsOut}, {MakeVariableLine(EKind::ChangeVariable, CountId, 1)}));
	FWorldBuilderStatement Repeat = MakeStatement(EKind::RepeatTimes);
	Repeat.Number = Bombs;
	const auto CountBombs = [&](const double LongestFrame)
	{
		FEmptyWorld World;
		FWorldBuilderTriggerRunner Runner({MakeTrigger(1, {MakeStatement(EKind::MatchStarts)}, MakeBlock(Repeat, Round))}, World, Seed,
		                                  MakeVariables());
		Play(Runner, MakeLooks(TotalSeconds, LongestFrame));
		return Runner.GetVariable(CountId);
	};
	TestEqual(TEXT("Bombs that go off with looks at exact half seconds"), CountBombs(0.0), Bombs);
	TestEqual(TEXT("Bombs that go off with looks as in a match (seed 1945); for the others the timer still has a bit left after the wait"),
	          CountBombs(SlowestFrame), Bombs);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack9LuckTest, "RTS.WorldBuilder.Attack9.EachIntervalIsDrawnAnew",
	WorldBuilderAttack9ClockPrivate::Flags)

/** "Every random 1 to 9 minutes: an attack". The hint of a random number says "a new one each time", so the second gap is not the first again. */
bool FWorldBuilderAttack9LuckTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack9ClockPrivate;
	constexpr int32 Matches = 40;
	constexpr int32 LongestMinutes = 9;
	constexpr float HalfMinute = 30.f;
	constexpr int32 LooksPerMinute = 2;
	FWorldBuilderStatement Random = MakeStatement(EKind::RandomNumber);
	Random.Value = 1;
	Random.SecondValue = LongestMinutes;
	const TArray<FWorldBuilderTrigger> Triggers = {MakeEndless(1, {MakeEvery(Random)}, {MakeStatement(EKind::WinMatch)})};
	int32 Same = 0;
	int32 Complete = 0;
	for (int32 Match = 0; Match < Matches; ++Match)
	{
		FEmptyWorld World;
		FWorldBuilderTriggerRunner Runner(Triggers, World, Seed + Match);
		Runner.Advance(0.f);
		TArray<int32> Moments;
		for (int32 Look = 1; Look <= 2 * LongestMinutes * LooksPerMinute; ++Look)
		{
			Runner.Advance(HalfMinute);
			if (Runner.GetRuns(0) > Moments.Num())
			{
				Moments.Add(Look);
			}
		}
		Complete += Moments.Num() >= 2 ? 1 : 0;
		Same += Moments.Num() >= 2 && Moments[1] == 2 * Moments[0] ? 1 : 0;
	}
	TestEqual(TEXT("Matches with at least two attacks within 18 minutes"), Complete, Matches);
	TestTrue(FString::Printf(TEXT("In %d of %d matches the second gap is as long as the first; by chance that is about 1 in 9"), Same, Matches),
	         Same < Matches / 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack9GapTest, "RTS.WorldBuilder.Attack9.IntervalFromTheStartTrigger",
	WorldBuilderAttack9ClockPrivate::Flags)

/**
 * One trigger sets Gap to 3 when the match starts, another one attacks every [Gap] minutes. Which of the two stands higher in the list of the
 * screen may not decide when the first attack comes.
 */
bool FWorldBuilderAttack9GapTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack9ClockPrivate;
	constexpr int32 GapMinutes = 3;
	constexpr float HalfMinute = 30.f;
	constexpr int32 LooksPerMinute = 2;
	constexpr int32 ClockId = 2;
	const FWorldBuilderTrigger Start = MakeTrigger(1, {MakeStatement(EKind::MatchStarts)}, {MakeVariableLine(EKind::SetVariable, GapId, GapMinutes)});
	const FWorldBuilderTrigger Clock =
		MakeEndless(ClockId, {MakeEvery(MakeStatement(EKind::NumberInVariable, GapId))}, {MakeStatement(EKind::WinMatch)});
	const auto FindFirst = [](const TArray<FWorldBuilderTrigger>& Triggers)
	{
		const int32 Place = Triggers[0].Id == ClockId ? 0 : 1;
		FEmptyWorld World;
		FWorldBuilderTriggerRunner Runner(Triggers, World, Seed, MakeVariables());
		Runner.Advance(0.f);
		int32 Looks = 0;
		while (Runner.GetRuns(Place) == 0 && Looks < 2 * GapMinutes * LooksPerMinute)
		{
			++Looks;
			Runner.Advance(HalfMinute);
		}
		return Looks;
	};
	TestEqual(TEXT("Half minutes until the first attack, with the start trigger on top"), FindFirst({Start, Clock}), GapMinutes * LooksPerMinute);
	TestEqual(TEXT("Half minutes until the first attack, with the attack on top"), FindFirst({Clock, Start}), GapMinutes * LooksPerMinute);
	return true;
}

#endif
