// Copyright (C) Bas Blokzijl - All rights reserved.

// Attacks on the map check of triggers: each mission is checked and then played by the runner of a match, and both must say the same.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderObjectiveProgress.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatementTable.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerCheck.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderTriggerRunner.h"
#include "WorldBuilderBranchTestParts.h"

namespace WorldBuilderAttack20TriggersPrivate
{
	using namespace WorldBuilderTriggerTestParts;
	using namespace WorldBuilderBranchTestParts;
	using EGame = ERTSGameDifficulty;
	using FTriggers = TArray<FWorldBuilderTrigger>;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 Seed = 1945;
	constexpr int32 First = 1;
	constexpr int32 Second = 2;
	constexpr int32 CountId = 1;
	constexpr int32 SwitchId = 2;
	constexpr float LookSeconds = 0.5f;
	constexpr int32 LooksOfTenMinutes = 1200;
	const FName Soldiers(TEXT("attack20_soldiers"));

	/** A match in which every force that comes at the difficulty is there at the start and is destroyed a minute later. */
	class FShortWorld final : public IWorldBuilderTriggerWorld
	{
	public:
		FShortWorld(const FWorldBuilderMission& Mission, const EGame Difficulty)
			: M_Mission(Mission)
			  , M_Difficulty(Difficulty)
		{
			for (int32 Index = 0; Index < Mission.Objectives.Num(); ++Index)
			{
				Left.Add(WorldBuilderTriggers::GetIsObjectiveHeld(Mission, Index) ? FWorldBuilderObjectiveProgress::Waiting : 1);
			}
		}

		virtual int32 CountUnitsIn(int32, EWorldBuilderTriggerSide) const override { return UnitsInRegions; }
		virtual int32 CountUnitsOf(EWorldBuilderTriggerSide) const override { return 1; }
		virtual int32 CountArrivals(const int32 Key) const override
		{
			const FWorldBuilderGroup* const Force = M_Mission.FindGroup(Key);
			return Force && Force->GetComesAt(M_Difficulty) ? 1 : 0;
		}
		virtual int32 CountLiving(const int32 Key) const override { return bIsOver ? 0 : CountArrivals(Key); }
		virtual int32 GetObjectiveLeft(const int32 Objective) const override
		{
			return Left.IsValidIndex(Objective) ? Left[Objective] : 1;
		}
		virtual int32 GetResource(EWorldBuilderTriggerResource, EWorldBuilderTriggerSide) const override { return 0; }
		virtual EGame GetDifficulty() const override { return M_Difficulty; }
		virtual bool GetIsBaseAttacked(uint8) const override { return false; }
		virtual void Report(const FString&) override {}
		virtual int32 Execute(int32, int32, const FWorldBuilderStatement& Statement) override
		{
			Done.Add(Statement.Kind);
			if (Statement.Kind == EKind::StartObjective && GetObjectiveLeft(Statement.Objective) == FWorldBuilderObjectiveProgress::Waiting)
			{
				Left[Statement.Objective] = 1;
			}
			return INDEX_NONE;
		}

		TArray<EKind> Done;
		TArray<int32> Left;
		int32 UnitsInRegions = 0;
		bool bIsOver = false;

	private:
		const FWorldBuilderMission& M_Mission;
		EGame M_Difficulty;
	};

	/** What a match of ten minutes has done. */
	struct FPlayed
	{
		TArray<int32> Runs;
		TArray<EKind> Done;
		TArray<int32> Left;
	};

	/** A mission with an objective, a number and a yes or no that both start at nothing, and the forces and triggers of a test. */
	struct FMission
	{
		explicit FMission(const FTriggers& Triggers = {})
			: Document(FWorldBuilderDocument::MakeNew(TEXT("Attack"), TEXT("Test"), WorldBuilderLimits::SmallMapComponents))
			  , Catalog(NewObject<UWorldBuilderCatalog>(GetTransientPackage()))
		{
			using EHolds = EWorldBuilderVariableType;
			constexpr float Minutes = 5.f;
			Document->Header.Type = EWorldBuilderMapType::Mission;
			Catalog->Units.AddDefaulted_GetRef().Id = Soldiers;
			FWorldBuilderObjective& Objective = Document->Mission.Objectives.AddDefaulted_GetRef();
			Objective.Kind = EWorldBuilderObjectiveKind::Survive;
			Objective.Title = TEXT("Attack 20");
			Objective.Minutes = Minutes;
			Document->Mission.Variables = {{CountId, TEXT("Count"), EHolds::Number, 0}, {SwitchId, TEXT("Alarm"), EHolds::YesNo, 0}};
			Document->Mission.Triggers = Triggers;
		}

		/** @return The key of an enemy force that stands on the map from the start. */
		int32 AddForce(const EGame From)
		{
			FWorldBuilderGroup Force;
			Force.Type = EWorldBuilderGroupType::Guard;
			Force.Units = {{Soldiers, 1}};
			Force.MinDifficulty = From;
			return Document->AddGroup(Force);
		}

		/** @return What the check says about a trigger, or about the mission for INDEX_NONE, without the name of the trigger. */
		TArray<FString> ListRemarks(const int32 TriggerId) const
		{
			TArray<FString> Remarks;
			for (const FWorldBuilderTriggerIssue& Issue : WorldBuilderTriggerCheck::Find(*Document, *Catalog))
			{
				if (Issue.TriggerId == TriggerId)
				{
					Remarks.Add(Issue.Short.IsEmpty() ? Issue.Issue.Text.ToString() : Issue.Short.ToString());
				}
			}
			return Remarks;
		}

		/** @return Everything that the check says, in one line. */
		FString JoinAll() const
		{
			TArray<FString> Remarks;
			for (const FWorldBuilderTriggerIssue& Issue : WorldBuilderTriggerCheck::Find(*Document, *Catalog))
			{
				Remarks.Add(Issue.Issue.Text.ToString());
			}
			return Remarks.IsEmpty() ? FString(TEXT("nothing")) : FString::Join(Remarks, TEXT(" | "));
		}

		FPlayed Play(const EGame Difficulty = EGame::Normal, const int32 Looks = LooksOfTenMinutes, const int32 UnitsInRegions = 0) const
		{
			constexpr int32 LooksOfOneMinute = 120;
			const FWorldBuilderMission& Mission = Document->Mission;
			FShortWorld World(Mission, Difficulty);
			World.UnitsInRegions = UnitsInRegions;
			FWorldBuilderTriggerRunner Runner(Mission.Triggers, World, Seed, Mission.Variables);
			for (int32 Look = 0; Look < Looks; ++Look)
			{
				World.bIsOver = Look >= LooksOfOneMinute;
				Runner.Advance(LookSeconds);
			}
			FPlayed Played;
			for (int32 Index = 0; Index < Mission.Triggers.Num(); ++Index)
			{
				Played.Runs.Add(Runner.GetRuns(Index));
			}
			Played.Done = World.Done;
			Played.Left = World.Left;
			return Played;
		}

		TSharedRef<FWorldBuilderDocument> Document;
		UWorldBuilderCatalog* Catalog;
	};

	FWorldBuilderStatement MakeAfter(const float Minutes)
	{
		FWorldBuilderStatement Event = MakeStatement(EKind::TimePassed);
		Event.Minutes = Minutes;
		return Event;
	}

	FWorldBuilderStatement MakeGift() { return MakeStatement(EKind::GiveResource); }

	FWorldBuilderStatement MakeFrom(const EGame Difficulty, const bool bIsNegated = false)
	{
		FWorldBuilderStatement Condition = MakeStatement(EKind::DifficultyIsAtLeast);
		Condition.Difficulty = Difficulty;
		Condition.bIsNegated = bIsNegated;
		return Condition;
	}

	/** @return A trigger that is off at the start, and one that turns it on after a minute. */
	FTriggers MakeLate(const FWorldBuilderStatement& Event)
	{
		FWorldBuilderTrigger Late = MakeTrigger(First, {Event}, {MakeGift()});
		Late.bIsInitiallyOn = false;
		return {Late, MakeTrigger(Second, {MakeAfter(1.f)}, {MakeStatement(EKind::TurnTriggerOn, First)})};
	}

	/** Checks that the first trigger never runs in a match, and that the check has told so. */
	void TestDeadTrigger(FAutomationTestBase& Test, const TCHAR* const What, const FMission& Mission)
	{
		if (not Test.TestEqual(FString::Printf(TEXT("%s: runs of the trigger in ten minutes"), What), Mission.Play().Runs[0], 0))
		{
			return;
		}
		Test.TestTrue(FString::Printf(TEXT("%s: the trigger can never run. Expected a remark about it, the check says: %s"), What,
		                              *Mission.JoinAll()), Mission.ListRemarks(First).Num() > 0);
	}

	/** Checks that an objective never starts at the easiest difficulty, and that the check has told so. */
	void TestDeadObjective(FAutomationTestBase& Test, const TCHAR* const What, const FMission& Mission)
	{
		const bool bWaits = Mission.Play(EGame::NewToRTS).Left[0] == FWorldBuilderObjectiveProgress::Waiting;
		if (not Test.TestTrue(FString::Printf(TEXT("%s: the objective still waits after ten minutes at the easiest difficulty"), What), bWaits))
		{
			return;
		}
		const FString Remarks = Mission.JoinAll();
		Test.TestTrue(FString::Printf(TEXT("%s: the objective never starts at the easiest difficulty, so the mission cannot be won. Expected a "
		                                   "remark, the check says: %s"), What, *Remarks), Remarks != TEXT("nothing"));
	}
}

/**
 * A trigger starts off and has the event "Match starts"; another one turns it on after a minute. The tooltip of "Turn a trigger on" says that
 * what it waits for can be true already, then it runs right away. In the match it never runs, and the check says that all is well.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack20LateStartTest, "RTS.WorldBuilder.Attack20.MatchStartsForATriggerThatIsTurnedOnLater",
	WorldBuilderAttack20TriggersPrivate::Flags)

bool FWorldBuilderAttack20LateStartTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack20TriggersPrivate;
	constexpr float Soon = 0.5f;
	const FMission Usual(MakeLate(MakeAfter(Soon)));
	TestEqual(TEXT("Runs of a trigger that is turned on after its time has passed"), Usual.Play().Runs[0], 1);
	TestEqual(TEXT("Remarks about it"), Usual.JoinAll(), FString(TEXT("nothing")));

	const FMission Late(MakeLate(MakeStatement(EKind::MatchStarts)));
	const int32 Runs = Late.Play().Runs[0];
	const bool bIsSilent = Late.ListRemarks(First).IsEmpty();
	TestTrue(FString::Printf(TEXT("\"Match starts\" on a trigger that is turned on after a minute: it runs %d times in ten minutes. "
	                              "Expected a run, or a remark about it; the check says: %s"), Runs, *Late.JoinAll()), Runs > 0 || not bIsSilent);
	return true;
}

/**
 * A trigger has two events and the condition "Set off by" the second one. The player turns that event off, or lets another trigger run this one
 * ("Never true when another trigger runs this one", says the tooltip). The trigger can then never run, and the check says nothing.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack20EventWasTest, "RTS.WorldBuilder.Attack20.SetOffByAnEventThatNeverComes",
	WorldBuilderAttack20TriggersPrivate::Flags)

bool FWorldBuilderAttack20EventWasTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack20TriggersPrivate;
	constexpr int32 EarlyId = 1;
	constexpr int32 LaterId = 2;
	FWorldBuilderStatement Early = MakeAfter(1.f);
	Early.EventId = EarlyId;
	FWorldBuilderStatement Later = MakeAfter(2.f);
	Later.EventId = LaterId;
	FWorldBuilderStatement Was = MakeStatement(EKind::EventWas);
	Was.EventId = LaterId;
	FWorldBuilderTrigger Trigger = MakeTrigger(First, {Early, Later}, {MakeGift()});
	Trigger.Conditions = {Was};
	const FMission Usual(FTriggers({Trigger}));
	TestEqual(TEXT("Runs with both events on"), Usual.Play().Runs[0], 1);
	TestEqual(TEXT("Remarks with both events on"), Usual.JoinAll(), FString(TEXT("nothing")));

	FWorldBuilderTrigger WithoutEvent = Trigger;
	WithoutEvent.Events[1].bIsEnabled = false;
	TestDeadTrigger(*this, TEXT("Set off by an event that is turned off"), FMission(FTriggers({WithoutEvent})));

	FWorldBuilderTrigger Called = Trigger;
	Called.bIsInitiallyOn = false;
	const FWorldBuilderTrigger Caller = MakeTrigger(Second, {MakeAfter(1.f)}, {MakeStatement(EKind::RunTrigger, First)});
	TestDeadTrigger(*this, TEXT("Set off by an event, on a trigger that is off and that only another one runs"), FMission({Called, Caller}));
	return true;
}

/**
 * A trigger has the condition "Count is at least 3" or "Alarm is on", and no trigger of the map ever changes that variable. For the event
 * "variable reaches" the check says that no other action changes it; for the condition, with which the trigger can never run either, nothing.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack20VariableTest, "RTS.WorldBuilder.Attack20.ConditionOnAVariableThatNothingChanges",
	WorldBuilderAttack20TriggersPrivate::Flags)

bool FWorldBuilderAttack20VariableTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack20TriggersPrivate;
	constexpr int32 Wanted = 3;
	FWorldBuilderTrigger Trigger = MakeTrigger(First, {MakeAfter(2.f)}, {MakeGift()});
	Trigger.Conditions = {MakeVariableLine(EKind::VariableIs, CountId, Wanted)};
	const FWorldBuilderTrigger Counter = MakeTrigger(Second, {MakeAfter(1.f)}, {MakeVariableLine(EKind::SetVariable, CountId, Wanted)});
	const FMission Usual({Trigger, Counter});
	TestEqual(TEXT("Runs when another trigger sets the number"), Usual.Play().Runs[0], 1);
	TestEqual(TEXT("Remarks when another trigger sets the number"), Usual.JoinAll(), FString(TEXT("nothing")));

	TestDeadTrigger(*this, TEXT("Condition on a number that nothing changes"), FMission(FTriggers({Trigger})));
	FWorldBuilderStatement IsOn = MakeStatement(EKind::SwitchVariableIs, SwitchId);
	IsOn.Switch = EWorldBuilderSwitch::On;
	Trigger.Conditions = {IsOn};
	TestDeadTrigger(*this, TEXT("Condition on a yes or no that nothing changes"), FMission(FTriggers({Trigger})));
	return true;
}

/** The player turns "The players have at least 0 units" around with "Not true". It is never true then, but the check says "is always true". */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack20NegatedTest, "RTS.WorldBuilder.Attack20.NotAtLeastZeroIsNeverTrue",
	WorldBuilderAttack20TriggersPrivate::Flags)

bool FWorldBuilderAttack20NegatedTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack20TriggersPrivate;
	const auto MakeMission = [](const bool bIsNegated)
	{
		FWorldBuilderStatement Any = MakeStatement(EKind::SideHasUnits);
		Any.Compare = EWorldBuilderCompare::AtLeast;
		Any.Number = 0;
		Any.bIsNegated = bIsNegated;
		FWorldBuilderTrigger Trigger = MakeTrigger(First, {MakeAfter(1.f)}, {MakeGift()});
		Trigger.Conditions = {Any};
		return FMission(FTriggers({Trigger}));
	};
	const FMission Always = MakeMission(false);
	const FMission Never = MakeMission(true);
	TestEqual(TEXT("Runs with \"at least 0\""), Always.Play().Runs[0], 1);
	TestEqual(TEXT("Runs with \"not true: at least 0\""), Never.Play().Runs[0], 0);
	TestFalse(TEXT("The check says nothing about \"at least 0\""), Always.ListRemarks(First).IsEmpty());
	const FString Same = Always.JoinAll();
	TestTrue(FString::Printf(TEXT("A condition that is never true. Expected another remark than for the one that is always true, the check says "
	                              "about both: %s"), *Same), Never.JoinAll() != Same);
	return true;
}

/**
 * A trigger starts the only objective, but only "when the difficulty is Hard or harder". At an easier difficulty the objective never starts and
 * the match never ends. The check has a text for just this ("needs a trigger that happens at every difficulty") and does not say it.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack20DifficultyTest, "RTS.WorldBuilder.Attack20.ObjectiveThatOnlyStartsWhenItIsHard",
	WorldBuilderAttack20TriggersPrivate::Flags)

bool FWorldBuilderAttack20DifficultyTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack20TriggersPrivate;
	constexpr bool bIsNegated = true;
	const FWorldBuilderStatement Start = MakeStatement(EKind::StartObjective, 0);
	FWorldBuilderTrigger Hard = MakeTrigger(First, {MakeAfter(1.f)}, {Start});
	Hard.Conditions = {MakeFrom(EGame::Hard)};
	FWorldBuilderTrigger Easy = MakeTrigger(Second, {MakeAfter(2.f)}, {Start});
	Easy.Conditions = {MakeFrom(EGame::Hard, bIsNegated)};
	TestEqual(TEXT("Remarks when one trigger starts it at Hard and another one at every easier difficulty"),
	          FMission({Hard, Easy}).JoinAll(), FString(TEXT("nothing")));

	TestDeadObjective(*this, TEXT("Condition of the trigger"), FMission(FTriggers({Hard})));
	const FWorldBuilderTrigger InIf = MakeTrigger(First, {MakeAfter(1.f)}, MakeBranch({MakeFrom(EGame::Hard)}, {Start}));
	TestDeadObjective(*this, TEXT("If around the action"), FMission(FTriggers({InIf})));
	return true;
}

/**
 * A trigger starts the objective when a force is destroyed that only comes at Hard. Written as its event, the check says that the objective may
 * never start. Written as "Wait until" or "If" above the action it is just the same in the match, and the check says nothing.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack20AbsentForceTest, "RTS.WorldBuilder.Attack20.WaitsForAForceThatStaysAway",
	WorldBuilderAttack20TriggersPrivate::Flags)

bool FWorldBuilderAttack20AbsentForceTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack20TriggersPrivate;
	const FWorldBuilderStatement Start = MakeStatement(EKind::StartObjective, 0);
	const auto MakeMission = [](const EGame From, const TFunctionRef<FWorldBuilderTrigger(int32 Force)> MakeFor)
	{
		FMission Mission;
		Mission.Document->Mission.Triggers = {MakeFor(Mission.AddForce(From))};
		return Mission;
	};
	const auto MakeByEvent = [&Start](const int32 Force)
	{
		return MakeTrigger(First, {MakeStatement(EKind::TargetDestroyed, Force)}, {Start});
	};
	const auto MakeByWait = [&Start](const int32 Force)
	{
		FWorldBuilderStatement Wait = WorldBuilderStatements::Make(EKind::WaitUntil);
		// As long as it takes.
		Wait.Seconds = 0.f;
		FStatements Actions = MakeBlock(Wait, {}, {MakeStatement(EKind::TargetIsDestroyed, Force)});
		Actions.Add(Start);
		return MakeTrigger(First, {MakeStatement(EKind::MatchStarts)}, Actions);
	};
	const auto MakeByIf = [&Start](const int32 Force)
	{
		return MakeTrigger(First, {MakeAfter(2.f)}, MakeBranch({MakeStatement(EKind::TargetIsDestroyed, Force)}, {Start}));
	};
	const FMission Sure = MakeMission(EGame::NewToRTS, MakeByWait);
	TestEqual(TEXT("Seconds left of the objective, with a force that always comes"), Sure.Play(EGame::NewToRTS).Left[0], 1);
	TestEqual(TEXT("Remarks about a force that always comes"), Sure.JoinAll(), FString(TEXT("nothing")));
	TestDeadObjective(*this, TEXT("The force as an event"), MakeMission(EGame::Hard, MakeByEvent));
	TestDeadObjective(*this, TEXT("The force in a \"Wait until\""), MakeMission(EGame::Hard, MakeByWait));
	TestDeadObjective(*this, TEXT("The force in an If"), MakeMission(EGame::Hard, MakeByIf));
	return true;
}

/**
 * A trigger gives supplies in a "Repeat forever" and starts the objective in the line below that loop. The line is never reached, so the
 * mission cannot be won. The check says nothing.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack20EndlessTest, "RTS.WorldBuilder.Attack20.ActionBelowAnEndlessLoop",
	WorldBuilderAttack20TriggersPrivate::Flags)

bool FWorldBuilderAttack20EndlessTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack20TriggersPrivate;
	constexpr float RestSeconds = 30.f;
	const auto MakeMission = [](const FStatements& Round)
	{
		FStatements Actions = MakeBlock(WorldBuilderStatements::Make(EKind::RepeatForever), Round);
		Actions.Add(MakeStatement(EKind::StartObjective, 0));
		return FMission(FTriggers({MakeTrigger(First, {MakeStatement(EKind::MatchStarts)}, Actions)}));
	};
	const FMission Left = MakeMission({MakeGift(), MakeWait(RestSeconds), WorldBuilderStatements::Make(EKind::LeaveLoop)});
	TestEqual(TEXT("State of the objective below a loop that is left"), Left.Play().Left[0], 1);
	TestEqual(TEXT("Remarks about a loop that is left"), Left.JoinAll(), FString(TEXT("nothing")));
	TestDeadObjective(*this, TEXT("Below a loop that never ends"), MakeMission({MakeGift(), MakeWait(RestSeconds)}));
	return true;
}

/**
 * A trigger waits until a player enters the region around the start, but it starts off and is turned on after a minute, for a counterattack on
 * the base. The check says "it happens at once". In the match it happens a minute later.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack20LateRegionTest, "RTS.WorldBuilder.Attack20.RegionOfATriggerThatIsTurnedOnLater",
	WorldBuilderAttack20TriggersPrivate::Flags)

bool FWorldBuilderAttack20LateRegionTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack20TriggersPrivate;
	constexpr double RadiusCm = 3000.0;
	constexpr int32 AtOnce = 1;
	constexpr int32 OneUnit = 1;
	const auto MakeMission = [](const bool bIsLate)
	{
		FMission Mission;
		FWorldBuilderPoint& Region = Mission.Document->Mission.Points.AddDefaulted_GetRef();
		Region.Key = Mission.Document->TakeKey();
		Region.Name = TEXT("Base");
		Region.Shape = EWorldBuilderRegionShape::Circle;
		Region.HalfSize = FVector2D(RadiusCm);
		Mission.Document->Header.Starts = {FWorldBuilderStart()};
		Mission.Document->Header.Starts[0].Position = Region.Position;
		FWorldBuilderStatement Enter = MakeStatement(EKind::UnitsEnter, Region.Key);
		Enter.Side = EWorldBuilderTriggerSide::Players;
		FTriggers Triggers = MakeLate(Enter);
		Triggers[0].bIsInitiallyOn = not bIsLate;
		Mission.Document->Mission.Triggers = Triggers;
		return Mission;
	};
	const FMission Early = MakeMission(false);
	const FMission Late = MakeMission(true);
	TestEqual(TEXT("Runs at once when it is on"), Early.Play(EGame::Normal, AtOnce, OneUnit).Runs[0], 1);
	TestEqual(TEXT("Runs at once when it is off"), Late.Play(EGame::Normal, AtOnce, OneUnit).Runs[0], 0);
	const TArray<FString> Remarks = Early.ListRemarks(First);
	TestEqual(TEXT("Remarks about the trigger that is on at the start"), Remarks.Num(), 1);
	const FString Same = Remarks.IsEmpty() ? FString() : Remarks[0];
	TestFalse(FString::Printf(TEXT("A trigger that is off at the start does not happen at once, but the check says: %s"), *Same),
	          Late.ListRemarks(First).Contains(Same));
	return true;
}

/**
 * The player turns a trigger off to try something, and forgets it. Another trigger still runs it or turns it on. In the match that line does
 * nothing. The check says so of every other line that does nothing (no lights in the region, target already destroyed), but not of this one.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack20DisabledTest, "RTS.WorldBuilder.Attack20.LineThatRunsADisabledTrigger",
	WorldBuilderAttack20TriggersPrivate::Flags)

bool FWorldBuilderAttack20DisabledTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack20TriggersPrivate;
	for (const EKind Kind : {EKind::RunTrigger, EKind::TurnTriggerOn})
	{
		const FString Name = WorldBuilderStatements::Get(Kind).Name.ToString();
		FTriggers Triggers = {MakeTrigger(First, {MakeAfter(1.f)}, {MakeStatement(Kind, Second)})};
		Triggers.Add(MakeTrigger(Second, {MakeAfter(1.f)}, {MakeGift()}));
		Triggers[1].bIsInitiallyOn = false;
		const FMission Usual(Triggers);
		TestEqual(Name + TEXT(": runs of the other trigger"), Usual.Play().Runs[1], 1);
		TestEqual(Name + TEXT(": remarks"), Usual.JoinAll(), FString(TEXT("nothing")));
		Triggers[1].bIsEnabled = false;
		const FMission Disabled(Triggers);
		TestEqual(Name + TEXT(": runs of the other trigger when it is disabled"), Disabled.Play().Runs[1], 0);
		TestTrue(FString::Printf(TEXT("\"%s\" names a trigger that is disabled, so the line does nothing. Expected a remark, the check says: %s"),
		                         *Name, *Disabled.JoinAll()), Disabled.ListRemarks(First).Num() > 0);
	}
	return true;
}

#endif
