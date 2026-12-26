// Copyright (C) Bas Blokzijl - All rights reserved.

// Attack round 9: random triggers with waits, loops, timers, sums and calls against a small second interpreter that knows the time of
// every line. Each trigger has variables and a timer of its own, so what one of them says depends only on when it runs.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Math/RandomStream.h"
#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderNumbers.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderVariableText.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderTriggerRunner.h"
#include "WorldBuilderBranchTestParts.h"

namespace WorldBuilderAttack9ProgramPrivate
{
	using namespace WorldBuilderTriggerTestParts;
	using namespace WorldBuilderBranchTestParts;
	using EField = EWorldBuilderField;
	using ECompare = EWorldBuilderCompare;
	using EOperation = EWorldBuilderOperation;
	using EOrder = EWorldBuilderTimerOrder;
	using ETimer = EWorldBuilderTimerState;
	using EPart = EWorldBuilderTimerPart;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 Seed = 1945;
	// These run programs; behind them stands one for each that counts the ends of its timer.
	constexpr int32 ProgramCount = 3;
	constexpr double LookSeconds = 0.5;
	constexpr double Horizon = 60.0;

	// The variables of a trigger, from its place in the list.
	int32 GetSumId(const int32 Place) { return Place * 10 + 1; }
	int32 GetRoundId(const int32 Place) { return Place * 10 + 2; }
	int32 GetClockId(const int32 Place) { return Place * 10 + 3; }
	int32 GetTimerId(const int32 Place) { return Place * 10 + 4; }
	int32 GetEndsId(const int32 Place) { return Place * 10 + 5; }

	enum class EDo : uint8
	{
		// Says the sum, the round and the seconds of the timer.
		Tell,
		Sum,
		Wait,
		If,
		Until,
		Times,
		While,
		Forever,
		Start,
		Control,
		More,
		Call,
		// These two only stand in a loop.
		Leave,
		Next
	};

	enum class ESource : uint8 { Sum, Round, Clock, Fixed, Count };

	struct FStep
	{
		EOperation Operation = EOperation::Plus;
		ESource Source = ESource::Fixed;
		int32 Value = 0;
	};

	enum class EAsk : uint8 { Sum, TimerState, TimerLeft, Count };

	struct FAsk
	{
		EAsk Kind = EAsk::Sum;
		ECompare Compare = ECompare::AtLeast;
		ETimer State = ETimer::Running;
		int32 Value = 0;
		bool bIsNegated = false;
	};

	struct FNode
	{
		EDo Kind = EDo::Tell;
		int32 Value = 0;
		int32 Called = 0;
		bool bRepeats = false;
		bool bIsOn = true;
		EOrder Order = EOrder::Pause;
		EPart Part = EPart::Left;
		FAsk Ask;
		TArray<FStep> Steps;
		TArray<FNode> Body;
		TArray<FNode> Else;
	};

	struct FTold
	{
		double Seconds = 0.0;
		FString Words;
	};

	struct FProgram
	{
		TArray<FNode> Nodes;
		int32 Pause = 1;
	};

	bool GetIsLoop(const EDo Kind)
	{
		return Kind == EDo::Times || Kind == EDo::While || Kind == EDo::Forever;
	}

	bool GetIsBlock(const EDo Kind)
	{
		return GetIsLoop(Kind) || Kind == EDo::If || Kind == EDo::Until;
	}

	// ------------------------------------------------------------------------------------------------ Random programs

	class FMaker
	{
	public:
		/** @param bHasTimers Off: only waits, loops, branches and sums. */
		FMaker(FRandomStream& Random, const bool bHasTimers)
			: M_Random(Random)
			, bM_HasTimers(bHasTimers)
		{
		}

		TArray<FNode> MakeNodes(const int32 Depth, const bool bIsInLoop)
		{
			constexpr int32 MostNodes = 5;
			TArray<FNode> Nodes;
			for (int32 Left = M_Random.RandRange(1, MostNodes); Left > 0; --Left)
			{
				Nodes.Add(MakeNode(Depth, bIsInLoop));
			}
			return Nodes;
		}

	private:
		EDo PickKind(const int32 Depth, const bool bIsInLoop)
		{
			constexpr int32 MostDepth = 3;
			const EDo Simple[] = {EDo::Tell, EDo::Tell, EDo::Sum, EDo::Wait};
			const EDo Blocks[] = {EDo::If, EDo::Until, EDo::Times, EDo::While, EDo::Forever};
			const EDo OfTimers[] = {EDo::Start, EDo::Control, EDo::More, EDo::Call};
			switch (M_Random.RandRange(0, 5))
			{
			case 0: return Depth < MostDepth ? Pick(MakeArrayView(Blocks)) : EDo::Tell;
			case 1:
			case 2: return bM_HasTimers ? Pick(MakeArrayView(OfTimers)) : EDo::Wait;
			case 3: return bIsInLoop && M_Random.RandRange(0, 3) == 0 ? (M_Random.RandRange(0, 1) == 0 ? EDo::Leave : EDo::Next) : EDo::Tell;
			default: return Pick(MakeArrayView(Simple));
			}
		}

		EDo Pick(const TConstArrayView<EDo> Kinds) { return Kinds[M_Random.RandRange(0, Kinds.Num() - 1)]; }

		FNode MakeNode(const int32 Depth, const bool bIsInLoop)
		{
			constexpr int32 MostValue = 4;
			constexpr int32 MostSteps = 3;
			FNode Node;
			Node.Kind = PickKind(Depth, bIsInLoop);
			Node.Value = M_Random.RandRange(0, MostValue);
			Node.Called = M_Random.RandRange(0, ProgramCount - 1);
			Node.bRepeats = M_Random.RandRange(0, 1) == 1;
			Node.bIsOn = M_Random.RandRange(0, 9) > 0;
			Node.Order = static_cast<EOrder>(M_Random.RandRange(0, static_cast<int32>(EOrder::Count) - 1));
			Node.Part = static_cast<EPart>(M_Random.RandRange(0, static_cast<int32>(EPart::Count) - 1));
			Node.Ask = MakeAsk();
			for (int32 Steps = Node.Kind == EDo::Sum ? M_Random.RandRange(1, MostSteps) : 0; Steps > 0; --Steps)
			{
				Node.Steps.Add(MakeStep());
			}
			const bool bIsLoop = GetIsLoop(Node.Kind);
			Node.Body = bIsLoop || Node.Kind == EDo::If ? MakeNodes(Depth + 1, bIsInLoop || bIsLoop) : TArray<FNode>();
			Node.Else = Node.Kind == EDo::If ? MakeNodes(Depth + 1, bIsInLoop) : TArray<FNode>();
			if (Node.Kind == EDo::While || Node.Kind == EDo::Forever)
			{
				// Without one it has more rounds than fit in a look.
				FNode& Rest = Node.Body.AddDefaulted_GetRef();
				Rest.Kind = EDo::Wait;
				Rest.Value = M_Random.RandRange(0, MostValue);
			}
			return Node;
		}

		FAsk MakeAsk()
		{
			constexpr int32 MostValue = 5;
			FAsk Ask;
			Ask.Kind = bM_HasTimers ? static_cast<EAsk>(M_Random.RandRange(0, static_cast<int32>(EAsk::Count) - 1)) : EAsk::Sum;
			Ask.Compare = static_cast<ECompare>(M_Random.RandRange(0, static_cast<int32>(ECompare::Count) - 1));
			Ask.State = static_cast<ETimer>(M_Random.RandRange(0, static_cast<int32>(ETimer::Count) - 1));
			Ask.Value = M_Random.RandRange(0, MostValue);
			Ask.bIsNegated = M_Random.RandRange(0, 2) == 0;
			return Ask;
		}

		FStep MakeStep()
		{
			constexpr int32 LeastValue = -4;
			constexpr int32 MostValue = 9;
			// What a division rounds to stands in no hint, so sums have none.
			constexpr EOperation Operations[] =
				{EOperation::Plus, EOperation::Minus, EOperation::Times, EOperation::AtLeast, EOperation::AtMost};
			FStep Step;
			Step.Operation = Operations[M_Random.RandRange(0, static_cast<int32>(UE_ARRAY_COUNT(Operations)) - 1)];
			Step.Source = static_cast<ESource>(M_Random.RandRange(0, static_cast<int32>(ESource::Count) - 1));
			Step.Value = M_Random.RandRange(LeastValue, MostValue);
			return Step;
		}

		FRandomStream& M_Random;
		bool bM_HasTimers;
	};

	// ------------------------------------------------------------------------------------------------ Programs as lines

	/** Turns the nodes of the trigger at one place into its lines. */
	class FWriter
	{
	public:
		explicit FWriter(const int32 Place)
			: M_Place(Place)
		{
		}

		FStatements WriteAll(const TArray<FNode>& Nodes) const
		{
			FStatements Lines;
			for (const FNode& Node : Nodes)
			{
				FStatements Written = GetIsBlock(Node.Kind) ? WriteBlock(Node) : WriteSimple(Node);
				for (int32 Line = 0; Line < (GetIsBlock(Node.Kind) ? 1 : Written.Num()); ++Line)
				{
					Written[Line].bIsEnabled = Node.bIsOn;
				}
				Lines.Append(Written);
			}
			return Lines;
		}

	private:
		FWorldBuilderStatement WriteSource(const ESource Source, const int32 Value, const EPart Part) const
		{
			FWorldBuilderStatement Line = MakeStatement(EKind::FixedNumber);
			switch (Source)
			{
			case ESource::Sum: return MakeStatement(EKind::NumberInVariable, GetSumId(M_Place));
			case ESource::Round: return MakeStatement(EKind::NumberOfRound);
			case ESource::Clock:
				Line = MakeStatement(EKind::NumberOfTimer, GetTimerId(M_Place));
				Line.TimerPart = Part;
				return Line;
			default:
				Line.Value = Value;
				return Line;
			}
		}

		/** @return "Set ... to" with these steps. */
		FWorldBuilderStatement WriteSet(const int32 Id, const TArray<FStep>& Steps, const EPart Part) const
		{
			FWorldBuilderStatement Set = MakeStatement(EKind::SetVariable, Id);
			for (const FStep& Step : Steps)
			{
				WorldBuilderNumbers::Add(Set, EField::Value, {EField::Value, Step.Operation, WriteSource(Step.Source, Step.Value, Part)});
			}
			return Set;
		}

		FStatements WriteTell(const FNode& Node) const
		{
			const FString Words = FString::Printf(TEXT("%d: %s %s %s"), Node.Value, *WorldBuilderVariableTexts::MakeMark(GetSumId(M_Place)),
			                                      *WorldBuilderVariableTexts::MakeMark(GetRoundId(M_Place)),
			                                      *WorldBuilderVariableTexts::MakeMark(GetClockId(M_Place)));
			return {WriteSet(GetRoundId(M_Place), {{EOperation::Plus, ESource::Round}}, Node.Part),
				WriteSet(GetClockId(M_Place), {{EOperation::Plus, ESource::Clock}}, Node.Part), MakeMessage(*Words)};
		}

		FStatements WriteSimple(const FNode& Node) const
		{
			FWorldBuilderStatement Line = MakeStatement(EKind::StartTimer, GetTimerId(M_Place));
			switch (Node.Kind)
			{
			case EDo::Tell: return WriteTell(Node);
			case EDo::Sum: return {WriteSet(GetSumId(M_Place), Node.Steps, EPart::Left)};
			case EDo::Wait: return {MakeWait(static_cast<float>(Node.Value + 1))};
			case EDo::Call: return {MakeStatement(EKind::RunTrigger, Node.Called + 1)};
			case EDo::Leave: return {MakeStatement(EKind::LeaveLoop)};
			case EDo::Next: return {MakeStatement(EKind::NextRound)};
			case EDo::Control:
				Line = MakeStatement(EKind::ControlTimer, GetTimerId(M_Place));
				Line.TimerOrder = Node.Order;
				return {Line};
			case EDo::More:
				Line = MakeStatement(EKind::AddTimerTime, GetTimerId(M_Place));
				Line.Value = Node.Value + 1;
				return {Line};
			default:
				Line.Seconds = static_cast<float>(Node.Value + 1);
				Line.TimerRepeat = Node.bRepeats ? EWorldBuilderTimerRepeat::Again : EWorldBuilderTimerRepeat::Once;
				return {Line};
			}
		}

		FWorldBuilderStatement WriteAsk(const FAsk& Ask) const
		{
			FWorldBuilderStatement Line = MakeVariableLine(EKind::VariableIs, GetSumId(M_Place), Ask.Value);
			if (Ask.Kind == EAsk::TimerState)
			{
				Line = MakeStatement(EKind::TimerIs, GetTimerId(M_Place));
				Line.TimerState = Ask.State;
			}
			if (Ask.Kind == EAsk::TimerLeft)
			{
				Line = MakeStatement(EKind::TimerHasLeft, GetTimerId(M_Place));
				Line.Seconds = static_cast<float>(Ask.Value);
			}
			Line.Compare = Ask.Compare;
			Line.bIsNegated = Ask.bIsNegated;
			return Line;
		}

		FStatements WriteBlock(const FNode& Node) const
		{
			const FStatements Asks = {WriteAsk(Node.Ask)};
			if (Node.Kind == EDo::If)
			{
				return MakeBranch(Asks, WriteAll(Node.Body), WriteAll(Node.Else));
			}
			const EKind Kind = Node.Kind == EDo::Until ? EKind::WaitUntil : Node.Kind == EDo::Times ? EKind::RepeatTimes
				: Node.Kind == EDo::While ? EKind::RepeatWhile : EKind::RepeatForever;
			FWorldBuilderStatement Opener = MakeStatement(Kind);
			Opener.Number = Node.Value;
			Opener.Seconds = static_cast<float>(Node.Value);
			return MakeBlock(Opener, WriteAll(Node.Body), WorldBuilderBlocks::GetHasConditions(Kind) ? Asks : FStatements());
		}

		int32 M_Place;
	};

	// ------------------------------------------------------------------------------------------------ The second interpreter

	/** A timer as its hints describe it. */
	struct FModelTimer
	{
		ETimer State = ETimer::Stopped;
		double Length = 0.0;
		double Left = 0.0;
		double Passed = 0.0;
		double Now = 0.0;
		bool bRepeats = false;
		int32 Ends = 0;

		void Begin()
		{
			State = ETimer::Running;
			Left = Length;
			Passed = 0.0;
		}

		void MoveTo(const double Seconds)
		{
			while (State == ETimer::Running && Now < Seconds)
			{
				const double Step = FMath::Min(Seconds - Now, Left);
				Now += Step;
				Left -= Step;
				Passed += Step;
				if (Left <= 0.0)
				{
					++Ends;
					Begin();
					State = bRepeats ? ETimer::Running : ETimer::Stopped;
				}
			}
			Now = Seconds;
		}

		void Order(const EOrder Order)
		{
			switch (Order)
			{
			case EOrder::Pause:
				State = State == ETimer::Running ? ETimer::Paused : State;
				return;
			case EOrder::Resume:
				State = State == ETimer::Paused ? ETimer::Running : State;
				return;
			case EOrder::Stop:
				State = ETimer::Stopped;
				return;
			default:
				if (Length > 0.0)
				{
					Begin();
				}
			}
		}

		int32 GetSeconds(const EPart Part) const
		{
			const double Seconds = Part == EPart::Left ? FMath::CeilToDouble(Left) : FMath::FloorToDouble(Passed);
			return State == ETimer::Stopped ? 0 : static_cast<int32>(Seconds);
		}
	};

	struct FCall
	{
		double Seconds = 0.0;
		int32 Called = 0;
	};

	/** What the hints of the lines promise for one trigger, with the time at which each line runs. */
	class FModel
	{
	public:
		enum class EFlow : uint8 { On, Leave, Next, Cut };

		TArray<FTold> Told;
		TArray<FCall> Calls;
		FModelTimer Timer;
		// Whether so many rounds came without a wait that the match has to spread them over several looks.
		bool bIsTooFast = false;

		/** Runs the trigger if it can at that moment. */
		void TryRun(const FProgram& Program, const double Seconds)
		{
			const bool bIsBusy = Seconds < M_EndSeconds || (bM_HasRun && Seconds - M_BeganSeconds < Program.Pause);
			if (bIsBusy)
			{
				return;
			}
			bM_HasRun = true;
			M_BeganSeconds = Seconds;
			M_Fast = 0;
			M_Rounds.Reset();
			MoveTo(Seconds);
			const bool bIsCut = RunAll(Program.Nodes) == EFlow::Cut;
			M_EndSeconds = bIsCut ? MAX_dbl : M_Now;
		}

	private:
		void MoveTo(const double Seconds)
		{
			M_Now = Seconds;
			Timer.MoveTo(FMath::Min(Seconds, Horizon));
		}

		int32 GetRound() const { return M_Rounds.IsEmpty() ? 0 : M_Rounds.Last(); }

		static bool GetIsRight(const int32 Value, const FAsk& Ask)
		{
			switch (Ask.Compare)
			{
			case ECompare::AtLeast: return Value >= Ask.Value;
			case ECompare::AtMost: return Value <= Ask.Value;
			default: return Value == Ask.Value;
			}
		}

		bool GetHolds(const FAsk& Ask) const
		{
			const bool bIsTrue = Ask.Kind == EAsk::TimerState ? Timer.State == Ask.State
				: GetIsRight(Ask.Kind == EAsk::Sum ? M_Sum : Timer.GetSeconds(EPart::Left), Ask);
			return bIsTrue != Ask.bIsNegated;
		}

		int64 GetSource(const FStep& Step) const
		{
			switch (Step.Source)
			{
			case ESource::Sum: return M_Sum;
			case ESource::Round: return GetRound();
			case ESource::Clock: return Timer.GetSeconds(EPart::Left);
			default: return Step.Value;
			}
		}

		void Sum(const TArray<FStep>& Steps)
		{
			int64 Result = GetSource(Steps[0]);
			for (int32 Index = 1; Index < Steps.Num(); ++Index)
			{
				const int64 Number = GetSource(Steps[Index]);
				switch (Steps[Index].Operation)
				{
				case EOperation::Minus: Result -= Number;
					break;
				case EOperation::Times: Result *= Number;
					break;
				case EOperation::AtLeast: Result = FMath::Max(Result, Number);
					break;
				case EOperation::AtMost: Result = FMath::Min(Result, Number);
					break;
				default: Result += Number;
				}
			}
			constexpr int64 Most = WorldBuilderVariableLimits::MaxValue;
			M_Sum = static_cast<int32>(FMath::Clamp(Result, -Most, Most));
		}

		EFlow RunAll(const TArray<FNode>& Nodes)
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

		EFlow WaitTo(const double Seconds)
		{
			M_Fast = 0;
			MoveTo(Seconds);
			return Seconds > Horizon ? EFlow::Cut : EFlow::On;
		}

		/** The conditions are looked at every half second. */
		EFlow WaitUntil(const FNode& Node)
		{
			const double Began = M_Now;
			EFlow Flow = EFlow::On;
			while (Flow == EFlow::On && not GetHolds(Node.Ask) && (Node.Value == 0 || M_Now - Began < Node.Value))
			{
				Flow = WaitTo(M_Now + LookSeconds);
			}
			return Flow;
		}

		EFlow RunNode(const FNode& Node)
		{
			switch (Node.Kind)
			{
			case EDo::Sum: Sum(Node.Steps);
				return EFlow::On;
			case EDo::Wait: return WaitTo(M_Now + Node.Value + 1);
			case EDo::If: return RunAll(GetHolds(Node.Ask) ? Node.Body : Node.Else);
			case EDo::Until: return WaitUntil(Node);
			case EDo::Call: Calls.Add({M_Now, Node.Called});
				return EFlow::On;
			case EDo::Leave: return EFlow::Leave;
			case EDo::Next: return EFlow::Next;
			case EDo::Tell:
				Told.Add({M_Now, FString::Printf(TEXT("%d: %d %d %d"), Node.Value, M_Sum, GetRound(), Timer.GetSeconds(Node.Part))});
				return EFlow::On;
			case EDo::Start:
			case EDo::Control:
			case EDo::More: RunTimer(Node);
				return EFlow::On;
			default: return RunLoop(Node);
			}
		}

		void RunTimer(const FNode& Node)
		{
			if (Node.Kind == EDo::Control)
			{
				Timer.Order(Node.Order);
				return;
			}
			if (Node.Kind == EDo::More)
			{
				Timer.Left += Timer.State == ETimer::Stopped ? 0 : Node.Value + 1;
				return;
			}
			Timer.Length = Node.Value + 1;
			Timer.bRepeats = Node.bRepeats;
			Timer.Begin();
		}

		bool GetHasRound(const FNode& Node)
		{
			// The match does 100 at most in one look; what it does after that is not in this model.
			constexpr int32 MostRounds = 90;
			bIsTooFast |= ++M_Fast > MostRounds;
			return not bIsTooFast && (Node.Kind == EDo::Times ? GetRound() <= Node.Value : Node.Kind == EDo::Forever || GetHolds(Node.Ask));
		}

		EFlow RunLoop(const FNode& Node)
		{
			EFlow Flow = EFlow::On;
			M_Rounds.Add(1);
			while (Flow != EFlow::Leave && Flow != EFlow::Cut && GetHasRound(Node))
			{
				Flow = RunAll(Node.Body);
				++M_Rounds.Last();
			}
			M_Rounds.Pop();
			return Flow == EFlow::Cut || bIsTooFast ? EFlow::Cut : EFlow::On;
		}

		int32 M_Sum = 0;
		int32 M_Fast = 0;
		double M_Now = 0.0;
		double M_BeganSeconds = 0.0;
		double M_EndSeconds = 0.0;
		bool bM_HasRun = false;
		TArray<int32> M_Rounds;
	};

	// ------------------------------------------------------------------------------------------------ Both side by side

	/** A match that writes down what each trigger says, and when. */
	class FTellingWorld final : public IWorldBuilderTriggerWorld
	{
	public:
		double Now = 0.0;
		TArray<FTold> Told[ProgramCount];

		virtual int32 CountUnitsIn(int32, EWorldBuilderTriggerSide) const override { return 0; }
		virtual int32 CountArrivals(int32) const override { return 0; }
		virtual int32 CountLiving(int32) const override { return 1; }
		virtual int32 GetObjectiveLeft(int32) const override { return 1; }
		virtual int32 GetResource(EWorldBuilderTriggerResource, EWorldBuilderTriggerSide) const override { return 0; }
		virtual ERTSGameDifficulty GetDifficulty() const override { return ERTSGameDifficulty::Normal; }
		virtual bool GetIsBaseAttacked(uint8) const override { return false; }
		virtual void Report(const FString&) override {}
		virtual void SetWords(const TArray<FString>& NewWords) override { M_Words = NewWords; }

		virtual int32 Execute(const int32 Trigger, int32, const FWorldBuilderStatement& Statement) override
		{
			if (Trigger < ProgramCount)
			{
				Told[Trigger].Add({Now, WorldBuilderVariableTexts::Fill(Statement.Text, M_Words)});
			}
			return INDEX_NONE;
		}

	private:
		TArray<FString> M_Words;
	};

	struct FCase
	{
		TArray<FProgram> Programs;
		TArray<FWorldBuilderTrigger> Triggers;
		TArray<FWorldBuilderVariable> Variables;
	};

	FCase MakeCase(FRandomStream& Random, const bool bHasTimers)
	{
		using EHolds = EWorldBuilderVariableType;
		constexpr int32 LongestPause = 4;
		constexpr bool bIsInLoop = true;
		FCase Case;
		TArray<FWorldBuilderTrigger> Counters;
		for (int32 Place = 0; Place < ProgramCount; ++Place)
		{
			const FProgram& Program = Case.Programs.Add_GetRef(
				{FMaker(Random, bHasTimers).MakeNodes(0, not bIsInLoop), Random.RandRange(1, LongestPause)});
			// Without calls each of them has to begin by itself.
			const FStatements Events = Place == 0 || not bHasTimers ? FStatements({MakeStatement(EKind::MatchStarts)}) : FStatements();
			FWorldBuilderTrigger& Trigger = Case.Triggers.Add_GetRef(MakeTrigger(Place + 1, Events, FWriter(Place).WriteAll(Program.Nodes)));
			Trigger.MaxRuns = WorldBuilderTriggerLimits::NoMaxRuns;
			Trigger.PauseSeconds = Program.Pause;
			Case.Variables.Append({{GetSumId(Place), TEXT("Sum"), EHolds::Number, 0}, {GetRoundId(Place), TEXT("Round"), EHolds::Number, 0},
				{GetClockId(Place), TEXT("Clock"), EHolds::Number, 0}, {GetTimerId(Place), TEXT("Timer"), EHolds::Timer, 0},
				{GetEndsId(Place), TEXT("Ends"), EHolds::Number, 0}});
			FWorldBuilderTrigger& Counter = Counters.Add_GetRef(MakeTrigger(ProgramCount + Place + 1,
				{MakeStatement(EKind::TimerEnds, GetTimerId(Place))}, {MakeVariableLine(EKind::ChangeVariable, GetEndsId(Place), 1)}));
			Counter.MaxRuns = WorldBuilderTriggerLimits::NoMaxRuns;
		}
		Case.Triggers.Append(Counters);
		return Case;
	}

	/** @return What each trigger should do. */
	TArray<FModel> RunModels(const FCase& Case, const bool bHasTimers)
	{
		TArray<FModel> Models;
		Models.SetNum(ProgramCount);
		for (int32 Place = 0; Place < (bHasTimers ? 1 : ProgramCount); ++Place)
		{
			Models[Place].TryRun(Case.Programs[Place], 0.0);
		}
		while (true)
		{
			int32 First = INDEX_NONE;
			for (int32 Place = 0; Place < ProgramCount; ++Place)
			{
				const bool bIsSooner = not Models[Place].Calls.IsEmpty()
					&& (First == INDEX_NONE || Models[Place].Calls[0].Seconds < Models[First].Calls[0].Seconds);
				First = bIsSooner ? Place : First;
			}
			if (First == INDEX_NONE)
			{
				break;
			}
			const FCall Call = Models[First].Calls[0];
			Models[First].Calls.RemoveAt(0);
			Models[Call.Called].TryRun(Case.Programs[Call.Called], Call.Seconds);
		}
		for (FModel& Model : Models)
		{
			Model.Timer.MoveTo(Horizon);
		}
		return Models;
	}

	FString DescribeLines(const FStatements& Lines)
	{
		FString Text;
		for (const FWorldBuilderStatement& Line : Lines)
		{
			Text += FString::Printf(TEXT("%s%s (%g s, %d, %d); "), Line.bIsEnabled ? TEXT("") : TEXT("off: "),
			                        *WorldBuilderStatements::Get(Line.Kind).Name.ToString(), Line.Seconds, Line.Value, Line.Number);
		}
		return Text;
	}

	FString Describe(const TArray<FTold>& Told, const int32 Index)
	{
		return Told.IsValidIndex(Index) ? FString::Printf(TEXT("\"%s\" at %.2f s"), *Told[Index].Words, Told[Index].Seconds)
			: FString(TEXT("nothing more"));
	}

	/** @param MostLate How much later than in the model something may happen. @return The first difference, or INDEX_NONE. */
	int32 FindDifference(const TArray<FTold>& Wanted, const TArray<FTold>& Got, const double MostLate)
	{
		constexpr double Tolerance = 0.001;
		for (int32 Index = 0; Index < FMath::Max(Wanted.Num(), Got.Num()); ++Index)
		{
			const bool bIsBoth = Wanted.IsValidIndex(Index) && Got.IsValidIndex(Index);
			const double Late = bIsBoth ? Got[Index].Seconds - Wanted[Index].Seconds : 0.0;
			if (not bIsBoth || Wanted[Index].Words != Got[Index].Words || Late < -Tolerance || Late > MostLate + Tolerance)
			{
				return Index;
			}
		}
		return INDEX_NONE;
	}

	/** @return What is wrong, or nothing. @param LongestFrame How late the looks come at most. */
	FString Compare(const FCase& Case, const TArray<FModel>& Models, const double LongestFrame, FRandomStream& Random)
	{
		FTellingWorld World;
		FWorldBuilderTriggerRunner Runner(Case.Triggers, World, Seed, Case.Variables);
		Runner.Advance(0.f);
		for (int32 Look = 1; Look * LookSeconds <= Horizon; ++Look)
		{
			const double Now = Look * LookSeconds + (LongestFrame > 0.0 ? LongestFrame * Random.FRand() : 0.0);
			const float Passed = static_cast<float>(Now - World.Now);
			World.Now = Now;
			Runner.Advance(Passed);
		}
		const bool bIsExact = LongestFrame <= 0.0;
		for (int32 Place = 0; Place < ProgramCount; ++Place)
		{
			const TArray<FTold>& Wanted = Models[Place].Told;
			const TArray<FTold>& Got = World.Told[Place];
			const int32 Wrong = FindDifference(Wanted, Got, bIsExact ? 0.0 : LookSeconds + LongestFrame);
			if (Wrong != INDEX_NONE)
			{
				return FString::Printf(TEXT("trigger %d says %s instead of %s (step %d). Its lines: %s"), Place + 1, *Describe(Got, Wrong),
				                       *Describe(Wanted, Wrong), Wrong, *DescribeLines(Case.Triggers[Place].Actions));
			}
			const int32 Ends = Runner.GetVariable(GetEndsId(Place));
			if (bIsExact && Ends != Models[Place].Timer.Ends)
			{
				return FString::Printf(TEXT("the timer of trigger %d ends %d times instead of %d. Its lines: %s"), Place + 1, Ends,
				                       Models[Place].Timer.Ends, *DescribeLines(Case.Triggers[Place].Actions));
			}
		}
		return FString();
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack9ProgramTest, "RTS.WorldBuilder.Attack9.RandomProgramsKeepTime",
	WorldBuilderAttack9ProgramPrivate::Flags)

/**
 * Three random triggers that run each other, with waits, loops, sums and timers that are started, paused, stopped and given more time. Every
 * message comes at the half second, and with the sum, round and clock, that the hints of the lines promise.
 */
bool FWorldBuilderAttack9ProgramTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack9ProgramPrivate;
	constexpr int32 Matches = 400;
	constexpr bool bHasTimers = true;
	constexpr double Exact = 0.0;
	FRandomStream Random(Seed);
	int32 Compared = 0;
	int32 Told = 0;
	int32 Failed = 0;
	FString Shortest;
	for (int32 Match = 0; Match < Matches; ++Match)
	{
		const FCase Case = MakeCase(Random, bHasTimers);
		const TArray<FModel> Models = RunModels(Case, bHasTimers);
		if (Models.ContainsByPredicate([](const FModel& Model) { return Model.bIsTooFast; }))
		{
			continue;
		}
		++Compared;
		Told += Models[0].Told.Num() + Models[1].Told.Num() + Models[2].Told.Num();
		const FString Fault = Compare(Case, Models, Exact, Random);
		Failed += Fault.IsEmpty() ? 0 : 1;
		const bool bIsShorter = not Fault.IsEmpty() && (Shortest.IsEmpty() || Fault.Len() < Shortest.Len());
		Shortest = bIsShorter ? FString::Printf(TEXT("match %d: %s"), Match, *Fault) : Shortest;
	}
	TestTrue(FString::Printf(TEXT("%d of %d matches with %d messages can be compared"), Compared, Matches, Told),
	         Compared > Matches / 2 && Told > Matches);
	TestEqual(FString::Printf(TEXT("Matches out of %d (seed %d) that differ from the model; the shortest is %s"), Compared, Seed, *Shortest),
	          Failed, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack9LateTest, "RTS.WorldBuilder.Attack9.WaitsNeverAddUpDelays",
	WorldBuilderAttack9ProgramPrivate::Flags)

/**
 * Random triggers with only waits, loops, branches and sums, in the looks of a real match, which are never exactly on time. However many waits
 * stand behind and inside each other, no message comes more than one look after its time.
 */
bool FWorldBuilderAttack9LateTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack9ProgramPrivate;
	constexpr int32 Matches = 300;
	constexpr bool bHasTimers = false;
	constexpr double SlowestFrame = 1.0 / 30.0;
	FRandomStream Random(Seed);
	int32 Failed = 0;
	int32 Told = 0;
	FString Shortest;
	for (int32 Match = 0; Match < Matches; ++Match)
	{
		const FCase Case = MakeCase(Random, bHasTimers);
		const TArray<FModel> Models = RunModels(Case, bHasTimers);
		if (Models.ContainsByPredicate([](const FModel& Model) { return Model.bIsTooFast; }))
		{
			continue;
		}
		const FString Fault = Compare(Case, Models, SlowestFrame, Random);
		Told += Models[0].Told.Num();
		Failed += Fault.IsEmpty() ? 0 : 1;
		const bool bIsShorter = not Fault.IsEmpty() && (Shortest.IsEmpty() || Fault.Len() < Shortest.Len());
		Shortest = bIsShorter ? FString::Printf(TEXT("match %d: %s"), Match, *Fault) : Shortest;
	}
	TestTrue(FString::Printf(TEXT("Enough is said to compare: %d messages"), Told), Told > Matches);
	TestEqual(FString::Printf(TEXT("Matches out of %d (seed %d) with a message at a wrong time; the shortest is %s"), Matches, Seed, *Shortest),
	          Failed, 0);
	return true;
}

#endif
