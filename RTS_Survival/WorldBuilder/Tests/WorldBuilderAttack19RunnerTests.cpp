// Copyright (C) Bas Blokzijl - All rights reserved.

// Attack round 19: what the triggers cost in the match: one look on a full map, loops without a wait, and the log of the game.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "HAL/PlatformTime.h"
#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderTriggerRunner.h"
#include "WorldBuilderBranchTestParts.h"

namespace WorldBuilderAttack19RunnerPrivate
{
	using namespace WorldBuilderTriggerTestParts;
	using namespace WorldBuilderBranchTestParts;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 Seed = 1919;
	constexpr int32 CountId = 1;
	constexpr float LookSeconds = 0.5f;

	/** A match without anything on the map, which counts what the triggers ask and write. */
	class FCountingWorld final : public IWorldBuilderTriggerWorld
	{
	public:
		virtual int32 CountUnitsIn(int32, EWorldBuilderTriggerSide) const override
		{
			++Questions;
			return 0;
		}

		virtual int32 CountArrivals(int32) const override { return 0; }
		virtual int32 CountLiving(int32) const override { return 1; }
		virtual int32 GetObjectiveLeft(int32) const override { return 1; }
		virtual int32 GetResource(EWorldBuilderTriggerResource, EWorldBuilderTriggerSide) const override { return 0; }
		virtual ERTSGameDifficulty GetDifficulty() const override { return ERTSGameDifficulty::Normal; }
		virtual bool GetIsBaseAttacked(uint8) const override { return false; }
		virtual int32 Execute(int32, int32, const FWorldBuilderStatement&) override { return INDEX_NONE; }

		virtual void Report(const FString& Text) override
		{
			++Lines;
			Letters += Text.Len();
		}

		mutable int64 Questions = 0;
		int64 Lines = 0;
		int64 Letters = 0;
	};

	/** @return The seconds of one look, the shortest of a few, while so many loops without a wait run a trigger that is still busy. */
	double LookAtLoops(const int32 Loops)
	{
		constexpr float LongWait = 3000.f;
		constexpr int32 BusyId = 1;
		constexpr int32 Looks = 3;
		TArray<FWorldBuilderTrigger> Triggers = {MakeTrigger(BusyId, {MakeStatement(EKind::MatchStarts)}, {MakeWait(LongWait)})};
		// The loop itself takes two lines.
		FStatements Calls;
		Calls.Init(MakeStatement(EKind::RunTrigger, BusyId), WorldBuilderTriggerLimits::MaxActions - 2);
		const FStatements Actions = MakeBlock(WorldBuilderStatements::Make(EKind::RepeatForever), Calls);
		for (int32 Index = 0; Index < Loops; ++Index)
		{
			Triggers.Add(MakeTrigger(BusyId + 1 + Index, {MakeStatement(EKind::MatchStarts)}, Actions));
		}
		FCountingWorld World;
		FWorldBuilderTriggerRunner Runner(Triggers, World, Seed);
		double Shortest = TNumericLimits<double>::Max();
		for (int32 Look = 0; Look < Looks; ++Look)
		{
			const double Before = FPlatformTime::Seconds();
			Runner.Advance(LookSeconds);
			Shortest = FMath::Min(Shortest, FPlatformTime::Seconds() - Before);
		}
		return Shortest;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack19LookTest, "RTS.WorldBuilder.Attack19.OneLookOnAFullMap",
	WorldBuilderAttack19RunnerPrivate::Flags)

/** The match looks at all triggers twice a second. With as many triggers and events as a map can hold it must still run smoothly. */
bool FWorldBuilderAttack19LookTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack19RunnerPrivate;
	constexpr int32 Regions = 60;
	constexpr int32 FirstRegion = 1000;
	constexpr int32 Looks = 5;
	constexpr double MostSeconds = 0.25;
	TArray<FWorldBuilderTrigger> Triggers;
	for (int32 Id = 1; Id <= WorldBuilderTriggerLimits::MaxTriggers; ++Id)
	{
		FStatements Events;
		for (int32 Index = 0; Index < WorldBuilderTriggerLimits::MaxEvents; ++Index)
		{
			Events.Add(MakeStatement(EKind::UnitsEnter, FirstRegion + (Id + Index) % Regions));
		}
		Triggers.Add(MakeTrigger(Id, Events, {MakeMessage(TEXT("Seen"))}));
	}
	FCountingWorld World;
	FWorldBuilderTriggerRunner Runner(Triggers, World, Seed);
	double Shortest = TNumericLimits<double>::Max();
	for (int32 Look = 0; Look < Looks; ++Look)
	{
		const double Before = FPlatformTime::Seconds();
		Runner.Advance(LookSeconds);
		Shortest = FMath::Min(Shortest, FPlatformTime::Seconds() - Before);
	}
	TestTrue(FString::Printf(TEXT("%d looks ask the map %lld times for the units in %d regions"), Looks, World.Questions, Regions),
	         World.Questions <= static_cast<int64>(Looks) * Regions);
	TestTrue(FString::Printf(TEXT("One look at %d triggers with %d events each takes %.3f s"), Triggers.Num(),
	                         WorldBuilderTriggerLimits::MaxEvents, Shortest), Shortest < MostSeconds);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack19CallsTest, "RTS.WorldBuilder.Attack19.LoopsThatRunABusyTrigger",
	WorldBuilderAttack19RunnerPrivate::Flags)

/**
 * Loops without a wait run a trigger that is still in its own wait. The match limits the rounds of each look, so that it never stands
 * still; what those rounds leave behind must not cost more than the rounds themselves.
 */
bool FWorldBuilderAttack19CallsTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack19RunnerPrivate;
	constexpr int32 FewLoops = 4;
	constexpr int32 ManyLoops = 20;
	constexpr double LeastSeconds = 0.25;
	constexpr double MostTimes = 8.0;
	const double Few = LookAtLoops(FewLoops);
	const double Many = LookAtLoops(ManyLoops);
	TestTrue(FString::Printf(TEXT("One look takes %.3f s with %d loops and %.3f s with %d"), Few, FewLoops, Many, ManyLoops),
	         Many < LeastSeconds || Many < Few * MostTimes);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack19LogTest, "RTS.WorldBuilder.Attack19.LoopFillsTheLogOfTheGame",
	WorldBuilderAttack19RunnerPrivate::Flags)

/** "Repeat forever: add 1 to Count, set Last to 5" without a wait: the editor allows it, and it must not fill the disk of the player. */
bool FWorldBuilderAttack19LogTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack19RunnerPrivate;
	constexpr int32 LastId = 2;
	constexpr int32 LooksPerMinute = 120;
	constexpr int32 MinutesPerHour = 60;
	constexpr double BytesPerMegabyte = 1024.0 * 1024.0;
	constexpr double MostMegabytes = 20.0;
	const FStatements Actions = MakeBlock(WorldBuilderStatements::Make(EKind::RepeatForever),
	                                      {MakeVariableLine(EKind::ChangeVariable, CountId, 1), MakeVariableLine(EKind::SetVariable, LastId, 5)});
	FCountingWorld World;
	FWorldBuilderTriggerRunner Runner({MakeTrigger(1, {MakeStatement(EKind::MatchStarts)}, Actions)}, World, Seed,
	                                  {{CountId, TEXT("Count"), EWorldBuilderVariableType::Number, 0},
		                                  {LastId, TEXT("Last"), EWorldBuilderVariableType::Number, 0}});
	for (int32 Look = 0; Look < LooksPerMinute; ++Look)
	{
		Runner.Advance(LookSeconds);
	}
	TestTrue(TEXT("The loop counts"), Runner.GetVariable(CountId) > 0);
	// What the log of the game writes before each line: the time, the kind of the line and the name of the mission log.
	const int64 LettersBefore = FString(TEXT("[2026.12.26-12.00.00:000][  0]LogWorldBuilderTriggers: Display: RTS_CUSTOM_MISSION ")).Len();
	const double Megabytes = static_cast<double>((World.Letters + World.Lines * LettersBefore) * MinutesPerHour) / BytesPerMegabyte;
	TestTrue(FString::Printf(TEXT("One minute of the match writes %lld lines to the log, which is %.0f MB in an hour"), World.Lines, Megabytes),
	         Megabytes < MostMegabytes);
	return true;
}

#endif
