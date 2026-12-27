// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderMission.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderObjectiveProgress.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderShownActions.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderTriggerRunner.h"
#include "WorldBuilderBranchTestParts.h"

namespace WorldBuilderAttack27MatchPrivate
{
	using namespace WorldBuilderTriggerTestParts;
	using namespace WorldBuilderBranchTestParts;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 Seed = 1945;
	constexpr int32 FirstTrigger = 1;
	constexpr int32 CounterId = 1;
	constexpr float LookSeconds = 0.5f;
	constexpr float SecondsPerMinute = 60.f;
	constexpr int32 None = 0;
	constexpr int32 Once = 1;

	/** The runner gets the same arrival count and clock updates as it does from a match. */
	class FTestWorld final : public IWorldBuilderTriggerWorld
	{
	public:
		int32 Arrivals = None;

		virtual int32 CountUnitsIn(int32, EWorldBuilderTriggerSide) const override
		{
			return None;
		}

		virtual int32 CountArrivals(int32) const override
		{
			return Arrivals;
		}

		virtual int32 CountLiving(int32) const override
		{
			return None;
		}

		virtual int32 GetObjectiveLeft(int32) const override
		{
			return FWorldBuilderObjectiveProgress::Waiting;
		}

		virtual int32 GetResource(EWorldBuilderTriggerResource, EWorldBuilderTriggerSide) const override
		{
			return None;
		}

		virtual ERTSGameDifficulty GetDifficulty() const override
		{
			return ERTSGameDifficulty::Normal;
		}

		virtual bool GetIsBaseAttacked(uint8) const override
		{
			return false;
		}

		virtual void Report(const FString&) override
		{
		}

		virtual int32 Execute(int32, int32, const FWorldBuilderStatement&) override
		{
			return INDEX_NONE;
		}
	};

	TArray<FWorldBuilderVariable> MakeVariables()
	{
		return {{CounterId, TEXT("Events"), EWorldBuilderVariableType::Number, None}};
	}

	FWorldBuilderTrigger MakeCounter(const int32 Id, const FWorldBuilderStatement& Event)
	{
		FWorldBuilderTrigger Trigger = MakeTrigger(Id, {Event}, {MakeVariableLine(EKind::ChangeVariable, CounterId, Once)});
		Trigger.MaxRuns = WorldBuilderTriggerLimits::NoMaxRuns;
		Trigger.PauseSeconds = WorldBuilderTriggerLimits::MinPauseSeconds;
		return Trigger;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack27MatchTwoArrivalsInOneLookTest,
	"RTS.WorldBuilder.Attack27.MatchTwoArrivalsInOneLook", WorldBuilderAttack27MatchPrivate::Flags)

bool FWorldBuilderAttack27MatchTwoArrivalsInOneLookTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack27MatchPrivate;
	constexpr int32 ForceKey = 7;
	constexpr int32 TwoWaves = 2;
	constexpr int32 ThreeWaves = Once + TwoWaves;
	constexpr float WaveInterval = WorldBuilderMissionLimits::MinIntervalMinutes * SecondsPerMinute;
	const FWorldBuilderTrigger Counter = MakeCounter(FirstTrigger, MakeStatement(EKind::ForceArrived, ForceKey));
	FTestWorld World;
	FWorldBuilderTriggerRunner Runner({Counter}, World, Seed, MakeVariables());
	Runner.Advance(LookSeconds);

	World.Arrivals = Once;
	Runner.Advance(WaveInterval);
	TestEqual(TEXT("The first force arrival is counted once"), Runner.GetVariable(CounterId), Once);
	World.Arrivals = ThreeWaves;
	Runner.Advance(WaveInterval * TwoWaves);
	Runner.Advance(LookSeconds);
	TestEqual(TEXT("Two more arrivals recorded between looks count as two waves, with no silent loss"),
		Runner.GetVariable(CounterId), ThreeWaves);
	return true;
}

#endif
