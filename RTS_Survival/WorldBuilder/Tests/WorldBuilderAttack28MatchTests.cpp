// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderNumbers.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderObjectiveProgress.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderShownActions.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderTriggerRunner.h"
#include "WorldBuilderBranchTestParts.h"

namespace WorldBuilderAttack28MatchPrivate
{
	using namespace WorldBuilderTriggerTestParts;
	using namespace WorldBuilderBranchTestParts;
	using EField = EWorldBuilderField;
	using ETimerOrder = EWorldBuilderTimerOrder;
	using EVariable = EWorldBuilderVariableType;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 Seed = 281647;
	constexpr int32 FirstTrigger = 1;
	constexpr int32 SecondTrigger = 2;
	constexpr int32 FirstIndex = 0;
	constexpr int32 SecondIndex = 1;
	constexpr int32 CounterId = 1;
	constexpr int32 ForceKey = 7;
	constexpr int32 RegionKey = 8;
	constexpr int32 MadeId = 1;
	constexpr int32 Incoming = -100;
	constexpr int32 LostUnit = -101;
	constexpr int32 None = 0;
	constexpr int32 Once = 1;
	constexpr int32 Twice = 2;
	constexpr float LookSeconds = 0.5f;
	constexpr float OneSecond = LookSeconds + LookSeconds;

	/** Supplies the same per-look inputs that the mission supplies and records actions in their execution order. */
	class FMatchWorld final : public IWorldBuilderTriggerWorld
	{
	public:
		int32 DugOut = None;
		bool bSawLoss = false;
		EWorldBuilderUnitsState IncomingState = EWorldBuilderUnitsState::Coming;
		TArray<int32> Pings;
		TArray<FString> Messages;

		virtual int32 CountUnitsIn(int32, EWorldBuilderTriggerSide) const override { return None; }
		virtual int32 CountArrivals(int32) const override { return None; }
		virtual int32 CountLiving(const int32 Key) const override
		{
			return Key == Incoming && IncomingState == EWorldBuilderUnitsState::Ready ? Once : None;
		}
		virtual int32 GetObjectiveLeft(int32) const override { return FWorldBuilderObjectiveProgress::Waiting; }
		virtual int32 GetResource(EWorldBuilderTriggerResource, EWorldBuilderTriggerSide) const override { return None; }
		virtual ERTSGameDifficulty GetDifficulty() const override { return ERTSGameDifficulty::Normal; }
		virtual bool GetIsBaseAttacked(uint8) const override { return false; }
		virtual int32 CountDugOut(const int32 Key, const EWorldBuilderTriggerSide Side) const override
		{
			return Key == RegionKey && Side == EWorldBuilderTriggerSide::Players ? DugOut : None;
		}
		virtual EWorldBuilderUnitsState GetStateOf(const int32 Key) const override
		{
			return Key == Incoming ? IncomingState : EWorldBuilderUnitsState::Ready;
		}
		virtual TArray<int32> ListHappened(const FWorldBuilderStatement& Event, const bool bNotes) override
		{
			return bSawLoss && Event.Kind == EKind::AnyLost ? TArray<int32>{bNotes ? LostUnit : INDEX_NONE} : TArray<int32>();
		}
		virtual int32 Execute(int32, int32, const FWorldBuilderStatement& Statement) override;
		virtual void Report(const FString&) override {}
	};

	int32 FMatchWorld::Execute(int32, int32, const FWorldBuilderStatement& Statement)
	{
		if (Statement.Kind == EKind::PingPlace)
		{
			Pings.Add(Statement.PointKey);
		}
		if (Statement.Kind == EKind::ShowMessage)
		{
			Messages.Add(Statement.Text);
		}
		return Statement.Kind == EKind::SendForce ? Incoming : INDEX_NONE;
	}

	FWorldBuilderStatement MakeReinforcements()
	{
		FWorldBuilderStatement Send = MakeStatement(EKind::SendForce, ForceKey);
		Send.EventId = MadeId;
		return Send;
	}

	FWorldBuilderStatement MakeTimerOrder(const int32 TimerId, const ETimerOrder Order)
	{
		FWorldBuilderStatement Action = MakeStatement(EKind::ControlTimer, TimerId);
		Action.TimerOrder = Order;
		return Action;
	}

	/** Sends the same persistent command that the real host would send after looking up its action. */
	void Publish(FWorldBuilderShownActions& Host, const EKind Kind, const int32 Trigger, const double Seconds,
	             const TArray<int32>& Numbers = {})
	{
		constexpr int32 OnlyAction = 0;
		const FWorldBuilderStatement Action = WorldBuilderStatements::Make(Kind);
		Host.Add(Trigger, OnlyAction, WorldBuilderTriggerEffects::GetStaysVisible(Kind), Seconds, Numbers, {}, {},
		         WorldBuilderTriggerEffects::GetTopic(Action));
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack28MatchTimeoutWhileForceIsComingTest,
	"RTS.WorldBuilder.Attack28.MatchTimeoutWhileForceIsComing", WorldBuilderAttack28MatchPrivate::Flags)

bool FWorldBuilderAttack28MatchTimeoutWhileForceIsComingTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack28MatchPrivate;
	FWorldBuilderStatement WaitUntil = MakeStatement(EKind::WaitUntil);
	WaitUntil.Seconds = OneSecond;
	const FWorldBuilderStatement Alive = MakeStatement(EKind::TargetIsAlive, WorldBuilderFields::GetKeyOfMade(MadeId));
	FStatements Actions = {MakeReinforcements()};
	Actions.Append(MakeBlock(WaitUntil, {}, {Alive}));
	Actions.Append(MakeBranch({MakeStatement(EKind::WaitRanOut)}, {MakeMessage(TEXT("Reinforcements are late"))},
	                          {MakeMessage(TEXT("Reinforcements are here"))}));
	const FWorldBuilderTrigger Trigger = MakeTrigger(FirstTrigger, {MakeStatement(EKind::MatchStarts)}, Actions);
	FMatchWorld World;
	FWorldBuilderTriggerRunner Runner({Trigger}, World, Seed);
	Runner.Advance(LookSeconds);
	Runner.Advance(LookSeconds);
	TestTrue(TEXT("The reinforcements still have half a second to arrive"), World.Messages.IsEmpty());
	Runner.Advance(LookSeconds);
	const TArray<FString> Expected = {TEXT("Reinforcements are late")};
	TestTrue(TEXT("The one-second deadline announces the late reinforcements even while they are on the way"), World.Messages == Expected);
	World.IncomingState = EWorldBuilderUnitsState::Ready;
	Runner.Advance(LookSeconds);
	TestTrue(TEXT("A later arrival leaves the timeout result unchanged"), World.Messages == Expected);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack28MatchResumeKeepsWaitEndTest,
	"RTS.WorldBuilder.Attack28.MatchResumeKeepsWaitEnd", WorldBuilderAttack28MatchPrivate::Flags)

bool FWorldBuilderAttack28MatchResumeKeepsWaitEndTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack28MatchPrivate;
	constexpr int32 TimerId = 1;
	constexpr float LateFrame = 0.03125f;
	FWorldBuilderStatement Start = MakeStatement(EKind::StartTimer, TimerId);
	Start.Seconds = OneSecond;
	Start.TimerRepeat = EWorldBuilderTimerRepeat::Once;
	FWorldBuilderStatement Show = MakeStatement(EKind::ShowTimer, TimerId);
	Show.Text = TEXT("Fuse");
	const TArray<FWorldBuilderStatement> Actions = {Start, Show, MakeTimerOrder(TimerId, ETimerOrder::Pause), MakeWait(OneSecond),
		MakeTimerOrder(TimerId, ETimerOrder::Resume), MakeWait(OneSecond), MakeMessage(TEXT("The fuse should be out"))};
	const FWorldBuilderTrigger Sequence = MakeTrigger(FirstTrigger, {MakeStatement(EKind::MatchStarts)}, Actions);
	const FWorldBuilderTrigger Alarm = MakeTrigger(SecondTrigger, {MakeStatement(EKind::TimerEnds, TimerId)},
	                                              {MakeMessage(TEXT("The fuse is out"))});
	FMatchWorld World;
	FWorldBuilderTriggerRunner Runner({Sequence, Alarm}, World, Seed, {{TimerId, TEXT("Fuse"), EVariable::Timer}});
	Runner.Advance(LookSeconds);
	TestEqual(TEXT("The paused fuse stays visible"), Runner.ListShownTimers().Num(), Once);
	Runner.Advance(LookSeconds);
	Runner.Advance(LookSeconds + LateFrame);
	Runner.Advance(LookSeconds);
	TestEqual(TEXT("The fuse has not yet finished after resuming"), Runner.GetRuns(SecondIndex), None);
	Runner.Advance(LookSeconds - LateFrame);
	TestTrue(TEXT("The second wait after Resume is through"), World.Messages.ContainsByPredicate([](const FString& Message)
	{
		return Message.Equals(TEXT("The fuse should be out"), ESearchCase::CaseSensitive);
	}));
	TestEqual(TEXT("Resuming the fuse and waiting its remaining time reach zero in the same look"), Runner.GetRuns(SecondIndex), Once);
	TestTrue(TEXT("The fuse is off the screen when the wait of the same length has ended"), Runner.ListShownTimers().IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack28MatchChangingThresholdFiresOnlyOnEntryTest,
	"RTS.WorldBuilder.Attack28.MatchChangingThresholdFiresOnlyOnEntry", WorldBuilderAttack28MatchPrivate::Flags)

bool FWorldBuilderAttack28MatchChangingThresholdFiresOnlyOnEntryTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack28MatchPrivate;
	constexpr int32 StockpileId = 1;
	constexpr int32 Stockpile = 2;
	FWorldBuilderStatement Reaches = MakeVariableLine(EKind::VariableReaches, StockpileId, None, EWorldBuilderCompare::Exactly);
	const FWorldBuilderNumberStep Threshold = {EField::Value, EWorldBuilderOperation::Plus, MakeStatement(EKind::NumberOfSeconds)};
	if (not TestTrue(TEXT("The event can compare the stockpile variable with elapsed seconds"),
	                 WorldBuilderNumbers::Add(Reaches, EField::Value, Threshold) != INDEX_NONE))
	{
		return false;
	}
	FWorldBuilderTrigger Trigger = MakeTrigger(FirstTrigger, {Reaches}, {MakeMessage(TEXT("Seconds equal stockpile"))});
	Trigger.MaxRuns = WorldBuilderTriggerLimits::NoMaxRuns;
	Trigger.PauseSeconds = WorldBuilderTriggerLimits::MinPauseSeconds;
	FMatchWorld World;
	FWorldBuilderTriggerRunner Runner({Trigger}, World, Seed, {{StockpileId, TEXT("Stockpile"), EVariable::Number, Stockpile}});
	for (int32 Second = None; Second < Stockpile; ++Second)
	{
		Runner.Advance(LookSeconds);
		TestTrue(TEXT("The alert stays silent before the elapsed seconds equal the stockpile"), World.Messages.IsEmpty());
		Runner.Advance(LookSeconds);
	}
	TestEqual(TEXT("The alert fires when the moving comparison value first makes the event true"), World.Messages.Num(), Once);
	Runner.Advance(LookSeconds);
	Runner.Advance(LookSeconds);
	TestEqual(TEXT("Leaving equality does not give a new alert"), World.Messages.Num(), Once);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack28MatchCountsEveryExcavationTest,
	"RTS.WorldBuilder.Attack28.MatchCountsEveryExcavation", WorldBuilderAttack28MatchPrivate::Flags)

bool FWorldBuilderAttack28MatchCountsEveryExcavationTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack28MatchPrivate;
	FWorldBuilderStatement Excavated = MakeStatement(EKind::VehicleDugOut, RegionKey);
	Excavated.Side = EWorldBuilderTriggerSide::Players;
	FWorldBuilderTrigger Trigger = MakeTrigger(FirstTrigger, {Excavated}, {MakeVariableLine(EKind::ChangeVariable, CounterId, Once)});
	Trigger.MaxRuns = WorldBuilderTriggerLimits::NoMaxRuns;
	Trigger.PauseSeconds = WorldBuilderTriggerLimits::MinPauseSeconds;
	FMatchWorld World;
	FWorldBuilderTriggerRunner Runner({Trigger}, World, Seed, {{CounterId, TEXT("Salvaged vehicles"), EVariable::Number}});
	Runner.Advance(LookSeconds);
	World.DugOut = Twice;
	Runner.Advance(OneSecond);
	Runner.Advance(OneSecond);
	if (not TestEqual(TEXT("Two squads finishing their excavations in the same look both count"), Runner.GetVariable(CounterId), Twice))
	{
		return false;
	}
	const FRandomStream Random(Seed);
	constexpr int32 FurtherLooks = 12;
	int32 Expected = Twice;
	for (int32 Look = None; Look < FurtherLooks; ++Look)
	{
		const int32 Finished = Random.RandRange(None, Twice);
		Expected += Finished;
		World.DugOut += Finished;
		Runner.Advance(OneSecond);
		if (not TestEqual(FString::Printf(TEXT("After excavation batch %d the counter matches the recovery log"), Look + Once),
		                  Runner.GetVariable(CounterId), Expected))
		{
			return false;
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack28MatchLateGuestKeepsMusicAfterRetiredMarksTest,
	"RTS.WorldBuilder.Attack28.MatchLateGuestKeepsMusicAfterRetiredMarks", WorldBuilderAttack28MatchPrivate::Flags)

bool FWorldBuilderAttack28MatchLateGuestKeepsMusicAfterRetiredMarksTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack28MatchPrivate;
	constexpr int32 MusicTrigger = FirstIndex;
	constexpr int32 MarkAction = FirstIndex;
	constexpr int32 LocationCm = 1000;
	constexpr bool bFromHost = true;
	FWorldBuilderShownActions Host;
	Publish(Host, EKind::PlayMusic, MusicTrigger, OneSecond);
	for (int32 MarkTrigger = SecondIndex; MarkTrigger <= FWorldBuilderShownActions::MaxActions; ++MarkTrigger)
	{
		const double Seconds = static_cast<double>(MarkTrigger) + OneSecond;
		Publish(Host, EKind::MarkTarget, MarkTrigger, Seconds, {LocationCm, LocationCm});
		Host.Refresh(MarkTrigger, MarkAction, {});
	}
	FWorldBuilderShownReader LateGuest;
	bool bGetsMusic = false;
	LateGuest.Read(Host.GetAll(), bFromHost, [&bGetsMusic](const FWorldBuilderShownAction& Shown, const bool bIsOld)
	{
		bGetsMusic |= bIsOld && Shown.Trigger == MusicTrigger && WorldBuilderTriggerEffects::GetStaysVisible(EKind::PlayMusic);
	});
	TestTrue(TEXT("A late co-op guest gets the music that is still playing after all earlier target marks have gone"), bGetsMusic);
	return true;
}

#endif
