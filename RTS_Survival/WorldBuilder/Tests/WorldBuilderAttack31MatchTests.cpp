// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderNumbers.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderObjectiveProgress.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderShownActions.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderTriggerRunner.h"
#include "WorldBuilderBranchTestParts.h"

namespace WorldBuilderAttack31MatchPrivate
{
	using namespace WorldBuilderTriggerTestParts;
	using WorldBuilderBranchTestParts::FStatements;
	using WorldBuilderBranchTestParts::MakeBlock;
	using WorldBuilderBranchTestParts::MakeBranch;
	using WorldBuilderBranchTestParts::MakeVariableLine;
	using EField = EWorldBuilderField;
	using EKind = EWorldBuilderStatementKind;
	using EVariableType = EWorldBuilderVariableType;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 Seed = 31287;
	constexpr int32 FirstTrigger = 1;
	constexpr int32 SecondTrigger = 2;
	constexpr int32 CounterId = 1;
	constexpr int32 RegionKey = 5;
	constexpr int32 FirstForce = 7;
	constexpr int32 SecondForce = 8;
	constexpr int32 Incoming = -100;
	constexpr int32 FirstArrival = -101;
	constexpr int32 SecondArrival = -102;
	constexpr int32 None = 0;
	constexpr int32 Once = 1;
	constexpr int32 Twice = 2;
	constexpr float LookSeconds = 0.5f;
	constexpr float OneSecond = LookSeconds + LookSeconds;
	constexpr float TwoSeconds = OneSecond + OneSecond;

	/** Records the runner's resolved actions and supplies observations in the same form as the match world. */
	class FMatchWorld final : public IWorldBuilderTriggerWorld
	{
	public:
		int32 Excavations = None;
		bool bForcesArrived = false;
		TArray<int32> Flashes;
		FWorldBuilderShownActions ShownActions;

		virtual int32 Execute(const int32 Trigger, const int32 Action, const FWorldBuilderStatement& Statement) override;

		virtual int32 CountUnitsIn(const int32, const EWorldBuilderTriggerSide) const override
		{
			return None;
		}

		virtual int32 CountLiving(const int32) const override
		{
			return None;
		}

		virtual int32 GetObjectiveLeft(const int32) const override
		{
			return FWorldBuilderObjectiveProgress::Waiting;
		}

		virtual int32 GetResource(const EWorldBuilderTriggerResource, const EWorldBuilderTriggerSide) const override
		{
			return None;
		}

		virtual ERTSGameDifficulty GetDifficulty() const override
		{
			return ERTSGameDifficulty::Normal;
		}

		virtual bool GetIsBaseAttacked(const uint8) const override
		{
			return false;
		}

		virtual void Report(const FString&) override
		{
		}

		virtual int32 CountDugOut(const int32 Key, const EWorldBuilderTriggerSide Side) const override
		{
			return Key == RegionKey && Side == EWorldBuilderTriggerSide::Players ? Excavations : None;
		}

		virtual int32 CountArrivals(const int32 Key) const override
		{
			return bForcesArrived && (Key == FirstForce || Key == SecondForce) ? Once : None;
		}

		virtual int32 NoteCause(const FWorldBuilderStatement& Event, const int32) override
		{
			return Event.TargetKey == FirstForce ? FirstArrival : SecondArrival;
		}

		virtual EWorldBuilderUnitsState GetStateOf(const int32 Key) const override
		{
			return Key == Incoming ? EWorldBuilderUnitsState::Coming : EWorldBuilderUnitsState::Ready;
		}
	};

	int32 FMatchWorld::Execute(const int32 Trigger, const int32 Action, const FWorldBuilderStatement& Statement)
	{
		if (Statement.Kind == EKind::PingPlace)
		{
			Flashes.Add(Statement.PointKey);
		}
		if (Statement.Kind == EKind::ShowMessage)
		{
			ShownActions.Add(Trigger, Action, WorldBuilderTriggerEffects::GetStaysVisible(Statement.Kind), LookSeconds);
		}
		return Statement.Kind == EKind::SendForce ? Incoming : INDEX_NONE;
	}

	FWorldBuilderTrigger MakeCounter(const FStatements& Events, const FStatements& Actions)
	{
		FWorldBuilderTrigger Trigger = MakeTrigger(FirstTrigger, Events, Actions);
		Trigger.MaxRuns = WorldBuilderTriggerLimits::NoMaxRuns;
		Trigger.PauseSeconds = WorldBuilderTriggerLimits::MinPauseSeconds;
		return Trigger;
	}

	void AdvanceHalfSeconds(FWorldBuilderTriggerRunner& Runner, const int32 Looks)
	{
		for (int32 Look = None; Look < Looks; ++Look)
		{
			Runner.Advance(LookSeconds);
		}
	}

	int32 AddNumber(FWorldBuilderStatement& Line, const EField Field, const EWorldBuilderOperation Operation,
	                const FWorldBuilderStatement& Source)
	{
		return WorldBuilderNumbers::Add(Line, Field, {Field, Operation, Source});
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack31MatchCalculatedDeadlineDuringArrivalTest,
	"RTS.WorldBuilder.Attack31.MatchCalculatedDeadlineDuringArrival", WorldBuilderAttack31MatchPrivate::Flags)

bool FWorldBuilderAttack31MatchCalculatedDeadlineDuringArrivalTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack31MatchPrivate;
	constexpr int32 DeadlineId = 2;
	constexpr int32 DeadlineSeconds = 1;
	constexpr int32 SendEventId = 1;
	FWorldBuilderStatement Send = MakeStatement(EKind::SendForce, FirstForce);
	Send.EventId = SendEventId;
	FWorldBuilderStatement WaitUntil = MakeStatement(EKind::WaitUntil);
	if (not TestTrue(TEXT("The longest wait can be set from a number variable"),
	                 AddNumber(WaitUntil, EField::Seconds, EWorldBuilderOperation::Plus,
	                           MakeStatement(EKind::NumberInVariable, DeadlineId)) != INDEX_NONE))
	{
		return false;
	}
	const FWorldBuilderStatement Alive = MakeStatement(EKind::TargetIsAlive, WorldBuilderFields::GetKeyOfMade(SendEventId));
	const FWorldBuilderStatement CountTimeout = MakeVariableLine(EKind::ChangeVariable, CounterId, Once);
	FStatements Actions = {Send};
	Actions.Append(MakeBlock(WaitUntil, {}, {Alive}));
	Actions.Append(MakeBranch({MakeStatement(EKind::WaitRanOut)}, {CountTimeout}));
	const FWorldBuilderTrigger Start = MakeTrigger(FirstTrigger, {MakeStatement(EKind::MatchStarts)}, Actions);
	FMatchWorld World;
	FWorldBuilderTriggerRunner Runner({Start}, World, Seed,
		{{CounterId, TEXT("Late reinforcements"), EVariableType::Number}, {DeadlineId, TEXT("Deadline"), EVariableType::Number, DeadlineSeconds}});
	AdvanceHalfSeconds(Runner, Twice);
	TestEqual(TEXT("The timeout has yet to fire half a second after reinforcements were sent"), Runner.GetVariable(CounterId), None);
	Runner.Advance(LookSeconds);
	TestEqual(TEXT("The calculated one-second deadline triggers the late-reinforcements branch while the units are still coming"),
	          Runner.GetVariable(CounterId), Once);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack31MatchExcavationsDuringBusyCounterTest,
	"RTS.WorldBuilder.Attack31.MatchExcavationsDuringBusyCounter", WorldBuilderAttack31MatchPrivate::Flags)

bool FWorldBuilderAttack31MatchExcavationsDuringBusyCounterTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack31MatchPrivate;
	constexpr int32 TotalExcavations = Once + Twice;
	constexpr int32 LooksToFinish = 16;
	FWorldBuilderStatement Excavation = MakeStatement(EKind::VehicleDugOut, RegionKey);
	Excavation.Side = EWorldBuilderTriggerSide::Players;
	const FWorldBuilderTrigger Counter = MakeCounter({Excavation},
		{MakeVariableLine(EKind::ChangeVariable, CounterId, Once), MakeWait(TwoSeconds)});
	FMatchWorld World;
	FWorldBuilderTriggerRunner Runner({Counter}, World, Seed, {{CounterId, TEXT("Dug out vehicles"), EVariableType::Number}});
	Runner.Advance(LookSeconds);
	World.Excavations = Once;
	Runner.Advance(LookSeconds);
	TestEqual(TEXT("The first excavation is registered before the trigger waits"), Runner.GetVariable(CounterId), Once);
	World.Excavations = TotalExcavations;
	Runner.Advance(LookSeconds);
	TestEqual(TEXT("A waiting run finishes before another run starts"), Runner.GetVariable(CounterId), Once);
	AdvanceHalfSeconds(Runner, LooksToFinish);
	TestEqual(TEXT("Both excavations completed during the wait are counted after it"), Runner.GetVariable(CounterId), TotalExcavations);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack31MatchSimultaneousArrivalsKeepBothPlacesTest,
	"RTS.WorldBuilder.Attack31.MatchSimultaneousArrivalsKeepBothPlaces", WorldBuilderAttack31MatchPrivate::Flags)

bool FWorldBuilderAttack31MatchSimultaneousArrivalsKeepBothPlacesTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack31MatchPrivate;
	FWorldBuilderStatement FirstForceArrives = MakeStatement(EKind::ForceArrived, FirstForce);
	FirstForceArrives.EventId = Once;
	FWorldBuilderStatement SecondForceArrives = MakeStatement(EKind::ForceArrived, SecondForce);
	SecondForceArrives.EventId = Twice;
	FWorldBuilderStatement Flash = MakeStatement(EKind::PingPlace);
	Flash.PointKey = WorldBuilderFields::Cause;
	const FWorldBuilderTrigger Counter = MakeCounter({FirstForceArrives, SecondForceArrives},
		{MakeVariableLine(EKind::ChangeVariable, CounterId, Once), Flash});
	FMatchWorld World;
	FWorldBuilderTriggerRunner Runner({Counter}, World, Seed, {{CounterId, TEXT("Arrivals"), EVariableType::Number}});
	Runner.Advance(LookSeconds);
	World.bForcesArrived = true;
	Runner.Advance(LookSeconds);
	TestEqual(TEXT("The two forces count as two separate runs when they arrive together"), Runner.GetVariable(CounterId), Twice);
	TestTrue(TEXT("Each run flashes the minimap at the place of its own arriving force"),
	         World.Flashes.Contains(FirstArrival) && World.Flashes.Contains(SecondArrival));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack31MatchSameLookWritesReachGuestOnceTest,
	"RTS.WorldBuilder.Attack31.MatchSameLookWritesReachGuestOnce", WorldBuilderAttack31MatchPrivate::Flags)

bool FWorldBuilderAttack31MatchSameLookWritesReachGuestOnceTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack31MatchPrivate;
	constexpr int32 ListenerId = 3;
	constexpr int32 GoalId = 2;
	constexpr int32 ListenerIndex = 2;
	const FWorldBuilderStatement Begins = MakeStatement(EKind::MatchStarts);
	const FWorldBuilderStatement AddPoint = MakeVariableLine(EKind::ChangeVariable, CounterId, Once);
	const FWorldBuilderStatement KeepScore = MakeVariableLine(EKind::SetVariable, CounterId, Twice);
	const FWorldBuilderStatement Reset = MakeVariableLine(EKind::SetVariable, CounterId, None);
	FWorldBuilderStatement Reaches = MakeVariableLine(EKind::VariableReaches, CounterId, None);
	if (not TestTrue(TEXT("The score event can use another variable as its goal"),
	                 AddNumber(Reaches, EField::Value, EWorldBuilderOperation::Plus,
	                           MakeStatement(EKind::NumberInVariable, GoalId)) != INDEX_NONE))
	{
		return false;
	}
	const TArray<FWorldBuilderTrigger> Triggers = {
		MakeTrigger(FirstTrigger, {Begins}, {AddPoint}),
		MakeTrigger(SecondTrigger, {Begins}, {AddPoint, KeepScore, Reset}),
		MakeTrigger(ListenerId, {Reaches}, {MakeMessage(TEXT("Goal reached"))})
	};
	FMatchWorld World;
	FWorldBuilderTriggerRunner Runner(Triggers, World, Seed,
		{{CounterId, TEXT("Score"), EVariableType::Number}, {GoalId, TEXT("Goal"), EVariableType::Number, Twice}});
	FWorldBuilderShownReader Guest;
	int32 Messages = None;
	const auto ReadMessage = [&Messages, &Triggers](const FWorldBuilderShownAction& Shown, const bool bOld)
	{
		if (bOld || Shown.Trigger != ListenerIndex)
		{
			return;
		}
		const FWorldBuilderStatement* const Action = Triggers[Shown.Trigger].FindAction(Shown.Action);
		Messages += Action && Action->Kind == EKind::ShowMessage ? Once : None;
	};
	constexpr bool bFromHost = true;
	Guest.Read(World.ShownActions.GetAll(), bFromHost, ReadMessage);
	Runner.Advance(LookSeconds);
	TestEqual(TEXT("The second trigger resets the score in the same look that both triggers reach the goal"), Runner.GetVariable(CounterId), None);
	Guest.Read(World.ShownActions.GetAll(), bFromHost, ReadMessage);
	TestEqual(TEXT("A connected guest gets the threshold message even when the score is already reset"), Messages, Once);
	Guest.Read(World.ShownActions.GetAll(), bFromHost, ReadMessage);
	TestEqual(TEXT("Reading the same host state again does not repeat the message"), Messages, Once);
	return true;
}

#endif
