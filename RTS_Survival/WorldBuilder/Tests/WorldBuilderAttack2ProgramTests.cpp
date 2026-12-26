// Copyright (C) Bas Blokzijl - All rights reserved.

// Attack round 2: random triggers against a simple second interpreter, and against a match that keeps the books of everything that
// the runner has to remember and to forget.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Math/RandomStream.h"
#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderBlocks.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatementTable.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderNumbers.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderVariableText.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderTriggerRunner.h"
#include "WorldBuilderBranchTestParts.h"

namespace WorldBuilderAttack2ProgramPrivate
{
	using namespace WorldBuilderTriggerTestParts;
	using namespace WorldBuilderBranchTestParts;
	using EField = EWorldBuilderField;
	using ECompare = EWorldBuilderCompare;

	constexpr int32 Seed = 1945;
	constexpr int32 WaveId = 1;
	constexpr int32 RoundId = 2;
	constexpr int32 UnitId = 3;
	constexpr int32 GoalId = 4;
	constexpr int32 RegionKey = 11;
	constexpr int32 UnitsPerSearch = 2;
	constexpr float LookSeconds = 0.5f;

	/** A match that writes down what happens, and which numbers the runner still has to forget. */
	class FBookWorld final : public IWorldBuilderTriggerWorld
	{
	public:
		TArray<FString> Trace;
		TArray<FString> Faults;
		TSet<int32> Held;
		// How often each kind of event happens in this look.
		TMap<EKind, int32> Happenings;

		virtual int32 CountUnitsIn(int32, EWorldBuilderTriggerSide) const override { return 0; }
		virtual int32 CountArrivals(int32) const override { return 1; }
		virtual int32 CountLiving(int32) const override { return 1; }
		virtual int32 GetObjectiveLeft(int32) const override { return 1; }
		virtual int32 GetResource(EWorldBuilderTriggerResource, EWorldBuilderTriggerSide) const override { return 0; }
		virtual ERTSGameDifficulty GetDifficulty() const override { return ERTSGameDifficulty::Normal; }
		virtual bool GetIsBaseAttacked(uint8) const override { return false; }
		virtual int32 CountMatching(int32, const FWorldBuilderPlace&) const override { return UnitsPerSearch; }
		virtual void Report(const FString&) override {}
		virtual void SetWords(const TArray<FString>& NewWords) override { Words = NewWords; }
		virtual int32 HoldMade(int32) override { return Hold(); }

		virtual TArray<int32> HoldMatching(int32, const FWorldBuilderPlace&) override
		{
			TArray<int32> Units;
			for (int32 Index = 0; Index < UnitsPerSearch; ++Index)
			{
				Units.Add(Hold());
				Places.Add(Units.Last(), Index);
			}
			return Units;
		}

		virtual TArray<int32> ListHappened(const FWorldBuilderStatement& Event, const bool bNotes) override
		{
			TArray<int32> Numbers;
			for (int32 Left = Happenings.FindRef(Event.Kind); Left > 0; --Left)
			{
				Numbers.Add(bNotes ? Hold() : INDEX_NONE);
			}
			return Numbers;
		}

		virtual void ForgetCause(const int32 Cause) override
		{
			if (Held.Remove(Cause) == 0)
			{
				Faults.Add(FString::Printf(TEXT("forgets %d, which it does not hold (any more)"), Cause));
			}
		}

		virtual int32 Execute(int32, int32, const FWorldBuilderStatement& Statement) override
		{
			const int32 Target = Statement.TargetKey;
			if (Target < INDEX_NONE && not Held.Contains(Target) && not Brought.Contains(Target))
			{
				Faults.Add(FString::Printf(TEXT("names %d, which the match has forgotten already"), Target));
			}
			if (Statement.Kind == EKind::ShowMessage)
			{
				Trace.Add(WorldBuilderVariableTexts::Fill(Statement.Text, Words));
			}
			if (Statement.Kind == EKind::PromoteTarget)
			{
				Trace.Add(FString::Printf(TEXT("unit %d"), Places.FindRef(Target)));
			}
			if (Statement.Kind == EKind::SetUnitVariable)
			{
				return Hold();
			}
			if (not WorldBuilderStatements::GetBringsUnits(Statement.Kind))
			{
				return INDEX_NONE;
			}
			Brought.Add(--LastNumber);
			return LastNumber;
		}

	private:
		int32 Hold()
		{
			Held.Add(--LastNumber);
			return LastNumber;
		}

		int32 LastNumber = -100;
		TArray<FString> Words;
		TSet<int32> Brought;
		// Of the units of a search: which one it was.
		TMap<int32, int32> Places;
	};

	TArray<FWorldBuilderVariable> MakeVariables(const int32 Wave = 0, const int32 Goal = 0)
	{
		using EHolds = EWorldBuilderVariableType;
		return {{WaveId, TEXT("Wave"), EHolds::Number, Wave}, {RoundId, TEXT("Round"), EHolds::Number, 0},
			{UnitId, TEXT("Unit"), EHolds::Unit}, {GoalId, TEXT("Goal"), EHolds::Number, Goal}};
	}

	// ------------------------------------------------------------------------------------------------ Random programs

	enum class ENode : uint8
	{
		// Tells the wave and the round.
		Probe,
		// Tells the unit of this round.
		UnitProbe,
		Add,
		Wait,
		If,
		Until,
		Times,
		While,
		Forever,
		EachUnit,
		// These two only stand in a loop.
		Leave,
		Next,
		Count
	};

	enum class EAsk : uint8
	{
		Wave,
		Round,
		RanOut,
		Count
	};

	struct FAsk
	{
		EAsk Kind = EAsk::Wave;
		ECompare Compare = ECompare::AtLeast;
		int32 Value = 0;
		bool bIsNegated = false;
	};

	struct FNode
	{
		ENode Kind = ENode::Probe;
		int32 Value = 0;
		bool bIsOn = true;
		bool bNeedsAll = true;
		TArray<FAsk> Asks;
		TArray<FNode> Body;
		TArray<FNode> Else;
	};

	bool GetIsLoopNode(const ENode Kind)
	{
		return Kind == ENode::Times || Kind == ENode::While || Kind == ENode::Forever || Kind == ENode::EachUnit;
	}

	TArray<FNode> MakeNodes(FRandomStream& Random, const int32 Depth, const bool bIsInLoop)
	{
		constexpr int32 MostNodes = 4;
		constexpr int32 MostDepth = 3;
		constexpr int32 MostAsks = 2;
		constexpr int32 MostValue = 3;
		TArray<FNode> Nodes;
		for (int32 Left = Random.RandRange(1, MostNodes); Left > 0; --Left)
		{
			const ENode LastKind = Depth >= MostDepth ? ENode::Wait : bIsInLoop ? ENode::Next : ENode::EachUnit;
			FNode& Node = Nodes.AddDefaulted_GetRef();
			Node.Kind = static_cast<ENode>(Random.RandRange(0, static_cast<int32>(LastKind)));
			Node.Value = Random.RandRange(0, MostValue);
			Node.bIsOn = Random.RandRange(0, 7) > 0;
			Node.bNeedsAll = Random.RandRange(0, 1) == 1;
			for (int32 Asks = Random.RandRange(0, MostAsks); Asks > 0; --Asks)
			{
				FAsk& Ask = Node.Asks.AddDefaulted_GetRef();
				Ask.Kind = static_cast<EAsk>(Random.RandRange(0, static_cast<int32>(EAsk::Count) - 1));
				Ask.Compare = static_cast<ECompare>(Random.RandRange(0, static_cast<int32>(ECompare::Count) - 1));
				Ask.Value = Random.RandRange(0, MostValue);
				Ask.bIsNegated = Random.RandRange(0, 2) == 0;
			}
			const bool bIsLoop = GetIsLoopNode(Node.Kind);
			Node.Body = bIsLoop || Node.Kind == ENode::If ? MakeNodes(Random, Depth + 1, bIsInLoop || bIsLoop) : TArray<FNode>();
			Node.Else = Node.Kind == ENode::If ? MakeNodes(Random, Depth + 1, bIsInLoop) : TArray<FNode>();
		}
		return Nodes;
	}

	FWorldBuilderStatement MakeAsk(const FAsk& Ask)
	{
		FWorldBuilderStatement Line = MakeStatement(EKind::WaitRanOut);
		if (Ask.Kind == EAsk::Wave)
		{
			Line = MakeVariableLine(EKind::VariableIs, WaveId, Ask.Value, Ask.Compare);
		}
		if (Ask.Kind == EAsk::Round)
		{
			Line = MakeStatement(EKind::NumbersCompare);
			Line.Compare = Ask.Compare;
			Line.SecondValue = Ask.Value;
			WorldBuilderNumbers::Add(Line, EField::Value, {EField::Value, EWorldBuilderOperation::Plus, MakeStatement(EKind::NumberOfRound)});
		}
		Line.bIsNegated = Ask.bIsNegated;
		return Line;
	}

	EKind GetOpener(const ENode Kind)
	{
		switch (Kind)
		{
		case ENode::If: return EKind::IfBlock;
		case ENode::Until: return EKind::WaitUntil;
		case ENode::Times: return EKind::RepeatTimes;
		case ENode::While: return EKind::RepeatWhile;
		case ENode::Forever: return EKind::RepeatForever;
		default: return EKind::RepeatForUnits;
		}
	}

	/** @return The lines of a node without a block. */
	FStatements MakeSimple(const FNode& Node)
	{
		switch (Node.Kind)
		{
		case ENode::UnitProbe: return {MakeStatement(EKind::PromoteTarget, WorldBuilderFields::Picked)};
		case ENode::Add: return {MakeVariableLine(EKind::ChangeVariable, WaveId, Node.Value - 1)};
		case ENode::Wait: return {MakeWait(1.f)};
		case ENode::Leave: return {MakeStatement(EKind::LeaveLoop)};
		case ENode::Next: return {MakeStatement(EKind::NextRound)};
		default: break;
		}
		FWorldBuilderStatement Round = MakeStatement(EKind::SetVariable, RoundId);
		WorldBuilderNumbers::Add(Round, EField::Value, {EField::Value, EWorldBuilderOperation::Plus, MakeStatement(EKind::NumberOfRound)});
		const FString Words = FString::Printf(TEXT("%d %s %s"), Node.Value, *WorldBuilderVariableTexts::MakeMark(WaveId),
		                                      *WorldBuilderVariableTexts::MakeMark(RoundId));
		return {Round, MakeMessage(*Words)};
	}

	FStatements MakeLines(const TArray<FNode>& Nodes)
	{
		FStatements Lines;
		for (const FNode& Node : Nodes)
		{
			const bool bIsBlock = GetIsLoopNode(Node.Kind) || Node.Kind == ENode::If || Node.Kind == ENode::Until;
			if (not bIsBlock)
			{
				FStatements Simple = MakeSimple(Node);
				for (FWorldBuilderStatement& Line : Simple)
				{
					Line.bIsEnabled = Node.bIsOn;
				}
				Lines.Append(Simple);
				continue;
			}
			FStatements Asks;
			for (const FAsk& Ask : WorldBuilderBlocks::GetHasConditions(GetOpener(Node.Kind)) ? Node.Asks : TArray<FAsk>())
			{
				Asks.Add(MakeAsk(Ask));
			}
			FStatements Block = Node.Kind == ENode::If ? MakeBranch(Asks, MakeLines(Node.Body), MakeLines(Node.Else))
				: MakeBlock(MakeStatement(GetOpener(Node.Kind)), MakeLines(Node.Body), Asks);
			Block[0].bIsEnabled = Node.bIsOn;
			Block[0].Number = Node.Value;
			Block[0].Seconds = Node.Kind == ENode::Until ? 1.f : 0.f;
			Block[0].Needs = Node.bNeedsAll ? EWorldBuilderNeeds::AllConditions : EWorldBuilderNeeds::AnyCondition;
			Lines.Append(Block);
		}
		return Lines;
	}

	/** What the hints of the lines promise, in the shortest way; it knows no time, because nothing else changes the wave. */
	class FReference
	{
	public:
		enum class EFlow : uint8 { On, Leave, Next, Cut };

		TArray<FString> Trace;

		EFlow Run(const TArray<FNode>& Nodes)
		{
			for (const FNode& Node : Nodes)
			{
				const EFlow Flow = Node.bIsOn ? RunNode(Node) : EFlow::On;
				if (Flow != EFlow::On)
				{
					return Flow;
				}
			}
			return EFlow::On;
		}

	private:
		int32 GetRound() const { return Rounds.IsEmpty() ? 0 : Rounds.Last(); }

		/** @return Whether it has gone on for so long that it may never end. */
		bool GetIsTooLong()
		{
			constexpr int32 MostSteps = 1000;
			return ++Steps > MostSteps;
		}

		static bool GetIsRight(const int32 Value, const FAsk& Ask)
		{
			switch (Ask.Compare)
			{
			case ECompare::AtLeast: return Value >= Ask.Value;
			case ECompare::AtMost: return Value <= Ask.Value;
			default: return Value == Ask.Value;
			}
		}

		bool GetHolds(const FNode& Node) const
		{
			int32 True = 0;
			for (const FAsk& Ask : Node.Asks)
			{
				const bool bIsTrue = Ask.Kind == EAsk::RanOut ? bRanOut : GetIsRight(Ask.Kind == EAsk::Wave ? Wave : GetRound(), Ask);
				True += bIsTrue != Ask.bIsNegated ? 1 : 0;
			}
			return Node.Asks.IsEmpty() || (Node.bNeedsAll ? True == Node.Asks.Num() : True > 0);
		}

		EFlow RunNode(const FNode& Node)
		{
			if (GetIsTooLong())
			{
				return EFlow::Cut;
			}
			switch (Node.Kind)
			{
			case ENode::Probe:
				Trace.Add(FString::Printf(TEXT("%d %d %d"), Node.Value, Wave, GetRound()));
				return EFlow::On;
			case ENode::UnitProbe:
				if (not Units.IsEmpty())
				{
					Trace.Add(FString::Printf(TEXT("unit %d"), Units.Last()));
				}
				return EFlow::On;
			case ENode::Add:
				Wave += Node.Value - 1;
				return EFlow::On;
			case ENode::Wait: return EFlow::On;
			case ENode::Until:
				bRanOut = not GetHolds(Node);
				return EFlow::On;
			case ENode::If: return Run(GetHolds(Node) ? Node.Body : Node.Else);
			case ENode::Leave: return EFlow::Leave;
			case ENode::Next: return EFlow::Next;
			default: return RunLoop(Node);
			}
		}

		bool GetHasRound(const FNode& Node) const
		{
			switch (Node.Kind)
			{
			case ENode::Times: return GetRound() <= Node.Value;
			case ENode::While: return GetHolds(Node);
			case ENode::EachUnit: return GetRound() <= UnitsPerSearch;
			default: return true;
			}
		}

		EFlow RunLoop(const FNode& Node)
		{
			const bool bHasUnits = Node.Kind == ENode::EachUnit;
			EFlow Flow = EFlow::On;
			Rounds.Add(1);
			while (Flow != EFlow::Leave && Flow != EFlow::Cut && GetHasRound(Node))
			{
				if (bHasUnits)
				{
					Units.Add(GetRound() - 1);
				}
				Flow = GetIsTooLong() ? EFlow::Cut : Run(Node.Body);
				if (bHasUnits)
				{
					Units.Pop();
				}
				++Rounds.Last();
			}
			Rounds.Pop();
			return Flow == EFlow::Cut ? EFlow::Cut : EFlow::On;
		}

		int32 Wave = 0;
		int32 Steps = 0;
		bool bRanOut = false;
		TArray<int32> Rounds;
		TArray<int32> Units;
	};

	/** @return Where two lists begin to differ, or INDEX_NONE. @param bIsWhole Whether the longer one may not go on. */
	int32 FindDifference(const TArray<FString>& Wanted, const TArray<FString>& Got, const bool bIsWhole)
	{
		const int32 Both = FMath::Min(Wanted.Num(), Got.Num());
		for (int32 Index = 0; Index < Both; ++Index)
		{
			if (Wanted[Index] != Got[Index])
			{
				return Index;
			}
		}
		return bIsWhole && Wanted.Num() != Got.Num() ? Both : INDEX_NONE;
	}

	FString GetAt(const TArray<FString>& Trace, const int32 Index)
	{
		return Trace.IsValidIndex(Index) ? Trace[Index] : FString(TEXT("nothing"));
	}

	FString DescribeLines(const FStatements& Lines)
	{
		FString Text;
		for (const FWorldBuilderStatement& Line : Lines)
		{
			Text += (Line.bIsEnabled ? TEXT("") : TEXT("(off) ")) + WorldBuilderStatements::Get(Line.Kind).Name.ToString() + TEXT("; ");
		}
		return Text;
	}

	// ----------------------------------------------------------------------------------------------- Random use of units

	constexpr int32 MostMade = 2;

	/** @return Units that a line can name; not all of them are there each time. */
	int32 PickUnits(FRandomStream& Random)
	{
		const int32 Keys[] = {WorldBuilderFields::Cause, WorldBuilderFields::Picked, WorldBuilderFields::GetKeyOfMade(1),
			WorldBuilderFields::GetKeyOfMade(MostMade), WorldBuilderFields::GetKeyOfVariable(UnitId), WorldBuilderFields::JustCreated};
		return Keys[Random.RandRange(0, static_cast<int32>(UE_ARRAY_COUNT(Keys)) - 1)];
	}

	FWorldBuilderStatement MakeUnitLine(FRandomStream& Random, const bool bIsInLoop)
	{
		FWorldBuilderStatement Line = MakeStatement(EKind::OrderStop, PickUnits(Random));
		switch (Random.RandRange(0, bIsInLoop ? 8 : 6))
		{
		case 0:
		case 1:
			Line = MakeStatement(EKind::CreateUnits, RegionKey);
			Line.UnitId = TEXT("test_unit");
			Line.EventId = Random.RandRange(1, MostMade);
			return Line;
		case 2:
			Line = WorldBuilderStatements::Make(EKind::SetUnitVariable);
			Line.VariableId = UnitId;
			Line.TargetKey = PickUnits(Random);
			return Line;
		case 3: return MakeStatement(EKind::ForgetVariable, UnitId);
		case 4: return MakeWait(1.f);
		case 7: return MakeStatement(EKind::LeaveLoop);
		case 8: return MakeStatement(EKind::NextRound);
		default: return Line;
		}
	}

	FStatements MakeUnitLines(FRandomStream& Random, const int32 Depth, const bool bIsInLoop)
	{
		constexpr int32 MostLines = 5;
		constexpr int32 MostDepth = 2;
		FStatements Lines;
		for (int32 Left = Random.RandRange(1, MostLines); Left > 0; --Left)
		{
			const int32 Choice = Depth < MostDepth ? Random.RandRange(0, 5) : INDEX_NONE;
			if (Choice != 0 && Choice != 1)
			{
				Lines.Add(MakeUnitLine(Random, bIsInLoop));
				continue;
			}
			constexpr bool bIsLoop = true;
			FWorldBuilderStatement Opener = MakeStatement(Choice == 0 ? EKind::RepeatForUnits : EKind::RepeatTimes);
			Opener.Number = 2;
			Lines.Append(MakeBlock(Opener, MakeUnitLines(Random, Depth + 1, bIsLoop)));
		}
		return Lines;
	}

	/** @return Two triggers that remember units, and two that turn those off and on in the middle. */
	TArray<FWorldBuilderTrigger> MakeUnitTriggers(FRandomStream& Random)
	{
		constexpr int32 MostRuns = 4;
		constexpr bool bIsInLoop = true;
		TArray<FWorldBuilderTrigger> Triggers;
		for (int32 Id = 1; Id <= 2; ++Id)
		{
			FWorldBuilderTrigger& Trigger = Triggers.Add_GetRef(
				MakeTrigger(Id, {MakeStatement(EKind::AnyLost), MakeStatement(EKind::AnyAttacked)}, MakeUnitLines(Random, 0, not bIsInLoop)));
			// Asks for it in any case.
			Trigger.Actions.Add(MakeStatement(EKind::OrderStop, WorldBuilderFields::Cause));
			Trigger.MaxRuns = Random.RandRange(0, MostRuns);
			Trigger.PauseSeconds = WorldBuilderTriggerLimits::MinPauseSeconds;
		}
		FWorldBuilderTrigger Off = MakeTrigger(3, {MakeStatement(EKind::MatchStarts)}, {MakeWait(3.f), MakeStatement(EKind::TurnTriggerOff, 1)});
		Off.Actions.Append({MakeWait(3.f), MakeStatement(EKind::TurnTriggerOn, 1)});
		Triggers.Add(Off);
		return Triggers;
	}
}

/** @brief Random blocks, loops, waits and jumps do exactly what a second, much simpler interpreter does. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack2ProgramTest, "RTS.WorldBuilder.Attack2.RandomBlocksRunInOrder",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderAttack2ProgramTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack2ProgramPrivate;
	constexpr int32 Programs = 250;
	constexpr int32 MostLooks = 4000;
	constexpr int32 LooksWhenEndless = 12;
	constexpr int32 MostReports = 3;
	constexpr bool bIsInLoop = true;
	FRandomStream Random(Seed);
	int32 Reports = 0;
	int32 Finished = 0;
	for (int32 Program = 0; Program < Programs && Reports < MostReports; ++Program)
	{
		const TArray<FNode> Nodes = MakeNodes(Random, 0, not bIsInLoop);
		FReference Reference;
		const bool bEnds = Reference.Run(Nodes) != FReference::EFlow::Cut;
		Finished += bEnds ? 1 : 0;

		FBookWorld World;
		const FStatements Lines = MakeLines(Nodes);
		FWorldBuilderTriggerRunner Runner({MakeTrigger(1, {MakeStatement(EKind::MatchStarts)}, Lines)}, World, Seed, MakeVariables());
		Runner.Advance(LookSeconds);
		for (int32 Look = 0; Look < (bEnds ? MostLooks : LooksWhenEndless) && Runner.GetIsWaiting(0); ++Look)
		{
			Runner.Advance(LookSeconds);
		}
		const int32 Wrong = FindDifference(Reference.Trace, World.Trace, bEnds);
		if (Wrong != INDEX_NONE || (bEnds && Runner.GetIsWaiting(0)))
		{
			++Reports;
			AddError(FString::Printf(TEXT("Program %d: at step %d the match does \"%s\" instead of \"%s\"%s. Its lines: %s"), Program, Wrong,
			                         *GetAt(World.Trace, Wrong), *GetAt(Reference.Trace, Wrong),
			                         Runner.GetIsWaiting(0) ? TEXT(", and it still waits") : TEXT(""), *DescribeLines(Lines)));
		}
	}
	TestTrue(FString::Printf(TEXT("Many of the programs come to an end; %d of %d did"), Finished, Programs), Reports > 0 || Finished > Programs / 10);
	return true;
}

/** @brief Every unit that the match remembers for a trigger is forgotten exactly once, and nobody names it after that. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack2BooksTest, "RTS.WorldBuilder.Attack2.RememberedUnitsAreForgottenOnce",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderAttack2BooksTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack2ProgramPrivate;
	constexpr int32 Matches = 200;
	constexpr int32 BusyLooks = 24;
	constexpr int32 QuietLooks = 1500;
	constexpr int32 MostReports = 3;
	FRandomStream Random(Seed);
	int32 Reports = 0;
	for (int32 Match = 0; Match < Matches && Reports < MostReports; ++Match)
	{
		const TArray<FWorldBuilderTrigger> Triggers = MakeUnitTriggers(Random);
		FBookWorld World;
		FWorldBuilderTriggerRunner Runner(Triggers, World, Seed, MakeVariables());
		for (int32 Look = 0; Look < BusyLooks; ++Look)
		{
			World.Happenings.Add(EKind::AnyLost, FMath::Max(Random.RandRange(-3, 2), 0));
			World.Happenings.Add(EKind::AnyAttacked, Random.RandRange(0, 1));
			Runner.Advance(LookSeconds);
		}
		World.Happenings.Reset();
		for (int32 Look = 0; Look < QuietLooks; ++Look)
		{
			Runner.Advance(LookSeconds);
		}
		// With very much waiting the books cannot be closed; the numbers in use are still checked.
		const bool bIsThrough = not Runner.GetIsWaiting(0) && not Runner.GetIsWaiting(1);
		const int32 InVariable = Runner.GetVariable(UnitId) < INDEX_NONE ? 1 : 0;
		if (not World.Faults.IsEmpty() || (bIsThrough && World.Held.Num() != InVariable))
		{
			++Reports;
			AddError(FString::Printf(TEXT("Match %d: the runner %s; %d units stay remembered at the end, and %d are in a variable. Trigger 1: %s"), Match,
			                         World.Faults.IsEmpty() ? TEXT("names nothing wrong") : *World.Faults[0], World.Held.Num(), InVariable,
			                         *DescribeLines(Triggers[0].Actions)));
		}
	}
	return true;
}

/** @brief "Variable reaches a number" happens once in each look in which a change made it true, whatever the number is compared with. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack2ReachesTest, "RTS.WorldBuilder.Attack2.VariableReachesCountsChanges",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderAttack2ReachesTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack2ProgramPrivate;
	constexpr int32 Matches = 200;
	constexpr int32 Moments = 12;
	constexpr int32 MostChanges = 3;
	constexpr int32 MostValue = 3;
	// Longer than both the wait between two moments and the pause of the listener.
	constexpr float LongLook = 2.f;
	FRandomStream Random(Seed);
	int32 Wrong = 0;
	for (int32 Match = 0; Match < Matches; ++Match)
	{
		int32 Wave = Random.RandRange(0, MostValue);
		int32 Goal = Random.RandRange(0, MostValue);
		const bool bIsCalculated = Random.RandRange(0, 1) == 1;
		FWorldBuilderStatement Reaches = MakeVariableLine(EKind::VariableReaches, WaveId, Goal);
		if (bIsCalculated)
		{
			WorldBuilderNumbers::Add(Reaches, EField::Value, {EField::Value, EWorldBuilderOperation::Plus, MakeStatement(EKind::NumberInVariable, GoalId)});
		}
		const TArray<FWorldBuilderVariable> Variables = MakeVariables(Wave, Goal);
		FStatements Changes = {MakeWait(1.f)};
		int32 Expected = 0;
		for (int32 Moment = 0; Moment < Moments; ++Moment)
		{
			bool bHappens = false;
			for (int32 Left = Random.RandRange(0, MostChanges); Left > 0; --Left)
			{
				const bool bWasTrue = Wave >= Goal;
				const bool bIsGoal = bIsCalculated && Random.RandRange(0, 1) == 1;
				int32& Changed = bIsGoal ? Goal : Wave;
				Changed = Random.RandRange(0, MostValue);
				Changes.Add(MakeVariableLine(EKind::SetVariable, bIsGoal ? GoalId : WaveId, Changed));
				bHappens |= not bWasTrue && Wave >= Goal;
			}
			Expected += bHappens ? 1 : 0;
			Changes.Add(MakeWait(1.f));
		}
		FWorldBuilderTrigger Listener = MakeTrigger(2, {Reaches}, {MakeStatement(EKind::WinMatch)});
		Listener.MaxRuns = WorldBuilderTriggerLimits::NoMaxRuns;
		Listener.PauseSeconds = WorldBuilderTriggerLimits::MinPauseSeconds;
		FBookWorld World;
		FWorldBuilderTriggerRunner Runner({MakeTrigger(1, {MakeStatement(EKind::MatchStarts)}, Changes), Listener}, World, Seed, Variables);
		for (int32 Look = 0; Look < Moments + 3; ++Look)
		{
			Runner.Advance(LongLook);
		}
		Wrong += Runner.GetRuns(1) == Expected ? 0 : 1;
	}
	TestEqual(FString::Printf(TEXT("Matches out of %d in which \"Variable reaches a number\" happened too often or too seldom"), Matches), Wrong, 0);
	return true;
}

/** @brief A run that waits still knows which event set it off, whatever happens meanwhile, and the others come in their order. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack2OwnEventTest, "RTS.WorldBuilder.Attack2.WaitingRunKeepsItsEvent",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderAttack2OwnEventTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack2ProgramPrivate;
	constexpr EKind Kinds[] = {EKind::AnyLost, EKind::UnitTrained};
	constexpr int32 BusyLooks = 20;
	constexpr int32 QuietLooks = 400;
	FStatements Actions = {MakeWait(1.f)};
	FStatements Events;
	for (const EKind Kind : Kinds)
	{
		FWorldBuilderStatement& Event = Events.Add_GetRef(MakeStatement(Kind));
		Event.EventId = Events.Num();
		FWorldBuilderStatement Was = WorldBuilderStatements::Make(EKind::EventWas);
		Was.EventId = Event.EventId;
		Actions.Append(MakeBranch({Was}, {MakeMessage(*FString::FromInt(Event.EventId))}));
	}
	FWorldBuilderTrigger Trigger = MakeTrigger(1, Events, Actions);
	Trigger.MaxRuns = WorldBuilderTriggerLimits::NoMaxRuns;
	FBookWorld World;
	FWorldBuilderTriggerRunner Runner({Trigger}, World, Seed, MakeVariables());
	FRandomStream Random(Seed);
	TArray<FString> Wanted;
	for (int32 Look = 0; Look < BusyLooks + QuietLooks; ++Look)
	{
		World.Happenings.Reset();
		for (int32 Index = 0; Index < static_cast<int32>(UE_ARRAY_COUNT(Kinds)) && Look < BusyLooks; ++Index)
		{
			const int32 Times = Random.RandRange(0, 2);
			World.Happenings.Add(Kinds[Index], Times);
			for (int32 Time = 0; Time < Times; ++Time)
			{
				Wanted.Add(FString::FromInt(Index + 1));
			}
		}
		Runner.Advance(LookSeconds);
	}
	constexpr bool bIsWhole = true;
	const int32 Wrong = FindDifference(Wanted, World.Trace, bIsWhole);
	TestEqual(FString::Printf(TEXT("Each of the %d runs says its own event after its wait; run %d says event %s instead of %s"), Wanted.Num(), Wrong,
	                          *GetAt(World.Trace, Wrong), *GetAt(Wanted, Wrong)), Wrong, static_cast<int32>(INDEX_NONE));
	return true;
}

#endif
