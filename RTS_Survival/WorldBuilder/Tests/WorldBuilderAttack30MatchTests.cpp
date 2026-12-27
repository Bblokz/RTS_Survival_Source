// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderMission.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderNumbers.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderTriggerRunner.h"
#include "WorldBuilderTriggerTestParts.h"

namespace WorldBuilderAttack30MatchPrivate
{
	using namespace WorldBuilderTriggerTestParts;
	using EField = EWorldBuilderField;
	using EKind = EWorldBuilderStatementKind;
	using EVariable = EWorldBuilderVariableType;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 Seed = 30293;
	constexpr int32 FirstId = 1;
	constexpr int32 FirstIndex = 0;
	constexpr int32 NoChange = 0;
	constexpr float LookSeconds = 0.5f;

	/** The same observations that the runner asks the world for, with counters for expensive queries and retained causes. */
	class FTestWorld final : public IWorldBuilderTriggerWorld
	{
	public:
		mutable int32 StorageQueries = 0;
		mutable int32 SearchQueries = 0;
		int32 PendingLosses = 0;
		int32 HeldCauses = 0;
		int32 PeakCauses = 0;

		virtual int32 CountUnitsIn(const int32, const EWorldBuilderTriggerSide) const override { return 0; }
		virtual int32 CountArrivals(const int32) const override { return 0; }
		virtual int32 CountLiving(const int32) const override { return 0; }
		virtual int32 GetObjectiveLeft(const int32) const override { return FWorldBuilderObjectiveProgress::Waiting; }
		virtual ERTSGameDifficulty GetDifficulty() const override { return ERTSGameDifficulty::Normal; }
		virtual bool GetIsBaseAttacked(const uint8) const override { return false; }
		virtual int32 Execute(const int32, const int32, const FWorldBuilderStatement&) override { return INDEX_NONE; }
		virtual void Report(const FString&) override {}

		virtual int32 GetResource(const EWorldBuilderTriggerResource, const EWorldBuilderTriggerSide) const override
		{
			++StorageQueries;
			return WorldBuilderTriggerLimits::MaxResource;
		}

		virtual int32 CountMatching(const int32, const FWorldBuilderPlace&) const override
		{
			++SearchQueries;
			return WorldBuilderTriggerLimits::MaxSideUnits;
		}

		virtual TArray<int32> ListHappened(const FWorldBuilderStatement& Event, const bool bNotes) override
		{
			TArray<int32> Losses;
			const int32 Count = Event.Kind == EKind::AnyLost ? PendingLosses : 0;
			for (int32 Loss = 0; Loss < Count; ++Loss)
			{
				Losses.Add(bNotes ? --M_LastCause : INDEX_NONE);
			}
			HeldCauses += bNotes ? Count : 0;
			PeakCauses = FMath::Max(PeakCauses, HeldCauses);
			return Losses;
		}

		virtual void ForgetCause(const int32 Cause) override
		{
			HeldCauses -= Cause < INDEX_NONE ? 1 : 0;
		}

	private:
		int32 M_LastCause = INDEX_NONE;
	};

	TArray<FWorldBuilderTrigger> MakeWatchers(const FWorldBuilderStatement& Threshold, const int32 VariableId, const int32 Count)
	{
		FWorldBuilderStatement Event = MakeStatement(EKind::VariableReaches, VariableId);
		const FWorldBuilderNumberStep Step = {EField::Value, EWorldBuilderOperation::Plus, Threshold};
		WorldBuilderNumbers::Add(Event, EField::Value, Step);
		TArray<FWorldBuilderTrigger> Triggers;
		Triggers.Reserve(Count);
		for (int32 Index = 0; Index < Count; ++Index)
		{
			Triggers.Add(MakeTrigger(FirstId + Index, {Event}, {MakeMessage(TEXT("Threshold reached"))}));
		}
		return Triggers;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack30MatchNoOpWritesSkipWatchersTest,
	"RTS.WorldBuilder.Attack30.MatchNoOpWritesSkipWatchers", WorldBuilderAttack30MatchPrivate::Flags)

bool FWorldBuilderAttack30MatchNoOpWritesSkipWatchersTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack30MatchPrivate;
	constexpr int32 VariableId = FirstId;
	constexpr int32 Watchers = WorldBuilderTriggerLimits::MaxTriggers - 1;
	TArray<FWorldBuilderTrigger> Triggers = MakeWatchers(MakeStatement(EKind::NumberInStorage), VariableId, Watchers);
	FWorldBuilderStatement Set = MakeStatement(EKind::SetVariable, VariableId);
	Set.Value = NoChange;
	TArray<FWorldBuilderStatement> Writes;
	Writes.Init(Set, WorldBuilderTriggerLimits::MaxActions);
	Triggers.Insert(MakeTrigger(FirstId + Watchers, {MakeStatement(EKind::MatchStarts)}, Writes), FirstIndex);
	FTestWorld World;
	FWorldBuilderTriggerRunner Runner(Triggers, World, Seed, {{VariableId, TEXT("Score"), EVariable::Number, NoChange}});
	World.StorageQueries = 0;
	Runner.Advance(LookSeconds);
	TestEqual(TEXT("Writing the same number does not fire any threshold trigger"), Runner.CountHappened(), 1);
	TestTrue(FString::Printf(TEXT("Unchanged writes do not rescan storage for every watcher on every write (%d queries for %d watchers)"),
	                        World.StorageQueries, Watchers), World.StorageQueries <= Watchers);
	return true;
}

#endif
