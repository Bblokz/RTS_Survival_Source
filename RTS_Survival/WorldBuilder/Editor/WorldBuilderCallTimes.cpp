// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderCallTimes.h"

#include "RTS_Survival/WorldBuilder/Document/WorldBuilderActionWalk.h"

namespace WorldBuilderCallTimesPrivate
{
	using EKind = EWorldBuilderStatementKind;

	/** Seconds since something, between two bounds where only the match knows more. */
	struct FSeconds
	{
		double Least = 0.0;
		double Most = 0.0;

		bool operator==(const FSeconds& Other) const = default;

		FSeconds operator+(const FSeconds& Other) const
		{
			using WorldBuilderCallTimes::Endless;
			return {FMath::Min(Least + Other.Least, Endless), FMath::Min(Most + Other.Most, Endless)};
		}
	};

	/** @param UnknownSeconds Counts for a wait of which only the match knows how long it takes. */
	FSeconds GetWait(const FWorldBuilderStatement& Action, const double UnknownSeconds)
	{
		const bool bIsCalculated = not Action.Numbers.IsEmpty();
		if (Action.Kind == EKind::Wait)
		{
			return bIsCalculated ? FSeconds{0.0, UnknownSeconds} : FSeconds{Action.Seconds, Action.Seconds};
		}
		if (Action.Kind == EKind::WaitUntil)
		{
			// Written down, 0 stands for as long as it takes.
			return {0.0, bIsCalculated || Action.Seconds <= 0.f ? UnknownSeconds : Action.Seconds};
		}
		return FSeconds();
	}

	class FSecondsWalk : public TWorldBuilderActionWalk<FSeconds>
	{
	public:
		using TWorldBuilderActionWalk::TWorldBuilderActionWalk;

	protected:
		virtual FSeconds Join(const FSeconds& One, const FSeconds& Other) const override
		{
			return {FMath::Min(One.Least, Other.Least), FMath::Max(One.Most, Other.Most)};
		}
	};

	/** Notes when a trigger runs others. */
	class FTimeWalk final : public FSecondsWalk
	{
	public:
		using FSecondsWalk::FSecondsWalk;

		struct FCall
		{
			int32 Id = INDEX_NONE;
			double Seconds = 0.0;
		};

		TArray<FCall> Calls;

	protected:
		// All waits of this kind are as long, so that sums of them can be compared.
		static constexpr double UnknownSeconds = WorldBuilderTriggerLimits::MaxPauseSeconds;

		virtual void Pass(const int32 Line, FSeconds& State) override
		{
			State = State + GetWait(M_Actions[Line], UnknownSeconds);
			if (M_Actions[Line].Kind == EKind::RunTrigger)
			{
				Calls.Add({M_Actions[Line].TriggerId, State.Most});
			}
		}

		virtual FState PassLoop(const WorldBuilderBlocks::FBlock& Block, const FSeconds& Start) override
		{
			const int32 FirstCall = Calls.Num();
			const FEnds Round = WalkRound(Block, Start);
			const FState RoundEnd = JoinWays(Round.Through, Round.NextRound);
			const FSeconds Others = RoundEnd.IsSet() ? GetOtherRounds(Block.If, Start, RoundEnd.GetValue()) : FSeconds();
			for (int32 Call = FirstCall; Call < Calls.Num(); ++Call)
			{
				Calls[Call].Seconds = FMath::Min(Calls[Call].Seconds + Others.Most, WorldBuilderCallTimes::Endless);
			}
			// The first round can be the one that is left.
			FState After = Round.Left.IsSet() ? FState(Round.Left.GetValue() + FSeconds{0.0, Others.Most}) : FState();
			if (RoundEnd.IsSet() && M_Actions[Block.If].Kind != EKind::RepeatForever)
			{
				After = JoinWays(After, RoundEnd.GetValue() + Others);
			}
			return GetCanBeNone(Block.If) ? JoinWays(After, Start) : After;
		}

	private:
		/** @return How long all rounds but one take. */
		FSeconds GetOtherRounds(const int32 Loop, const FSeconds& Start, const FSeconds& End) const
		{
			const FSeconds Length = {End.Least - Start.Least, End.Most - Start.Most};
			if (not GetIsCounted(Loop))
			{
				return {0.0, Length.Most > 0.0 ? UnknownSeconds : 0.0};
			}
			const double Times = FMath::Max(M_Actions[Loop].Number, 1) - 1;
			return {Length.Least * Times, Length.Most * Times};
		}
	};

	/** Follows how long ago the other trigger ran. */
	class FSkipWalk final : public FSecondsWalk
	{
	public:
		FSkipWalk(const TArray<FWorldBuilderStatement>& Actions, const int32 Line, const double BusySeconds)
			: FSecondsWalk(Actions)
			, M_Line(Line)
			, M_BusySeconds(BusySeconds)
		{
		}

		bool GetIsSkipped() const { return bM_IsSkipped; }

	protected:
		virtual void Pass(const int32 Line, FSeconds& State) override
		{
			++M_Work;
			const FWorldBuilderStatement& Action = M_Actions[Line];
			State = State + GetWait(Action, WorldBuilderCallTimes::Endless);
			if (Action.Kind != EKind::RunTrigger || Action.TriggerId != M_Actions[M_Line].TriggerId)
			{
				return;
			}
			if (State.Most < M_BusySeconds)
			{
				// It skips this call, and that gives it no new pause.
				bM_IsSkipped |= Line == M_Line;
				return;
			}
			const bool bSurelyRuns = State.Least >= M_BusySeconds;
			State = {0.0, bSurelyRuns ? 0.0 : M_BusySeconds};
		}

		virtual FState PassLoop(const WorldBuilderBlocks::FBlock& Block, const FSeconds& Start) override
		{
			constexpr int32 MostRounds = 32;
			const int32 Rounds = GetIsCounted(Block.If) ? FMath::Max(M_Actions[Block.If].Number, 1) : MAX_int32;
			FSeconds Now = Start;
			FState After = GetCanBeNone(Block.If) ? FState(Start) : FState();
			for (int32 Round = 1; Round <= MostRounds && M_Work < MostWork; ++Round)
			{
				const FEnds Ends = WalkRound(Block, Now);
				const FState RoundEnd = JoinWays(Ends.Through, Ends.NextRound);
				After = JoinWays(After, Ends.Left);
				if (not RoundEnd.IsSet())
				{
					return After;
				}
				// All rounds after this one are like it then.
				const bool bIsLast = Round == Rounds || RoundEnd.GetValue() == Now;
				const bool bCanEnd = GetCanBeNone(Block.If) || (bIsLast && GetIsCounted(Block.If));
				After = bCanEnd ? JoinWays(After, RoundEnd) : After;
				if (bIsLast)
				{
					return After;
				}
				if (Ends.Left.IsSet())
				{
					// Nobody can tell whether another round comes.
					break;
				}
				Now = RoundEnd.GetValue();
			}
			return FSeconds{0.0, WorldBuilderCallTimes::Endless};
		}

	private:
		// Lines; loops in loops with other times in each round would take too long.
		static constexpr int32 MostWork = 5000;

		int32 M_Line = INDEX_NONE;
		double M_BusySeconds = 0.0;
		int32 M_Work = 0;
		bool bM_IsSkipped = false;
	};
}

WorldBuilderCallTimes::FTimes WorldBuilderCallTimes::Find(const TArray<FWorldBuilderStatement>& Actions)
{
	using namespace WorldBuilderCallTimesPrivate;
	FTimeWalk Walk(Actions);
	const TOptional<FSeconds> End = Walk.WalkAll(FSeconds());
	FTimes Times;
	Times.Longest = End.IsSet() ? End->Most : Endless;
	Times.Shortest = End.IsSet() ? End->Least : Endless;
	for (const FTimeWalk::FCall& Call : Walk.Calls)
	{
		double& Last = Times.LastCalls.FindOrAdd(Call.Id);
		Last = FMath::Max(Last, Call.Seconds);
	}
	return Times;
}

bool WorldBuilderCallTimes::GetIsSkipped(const TArray<FWorldBuilderStatement>& Actions, const int32 Line, const double BusySeconds,
                                         const bool bIsItself)
{
	if (not Actions.IsValidIndex(Line))
	{
		return false;
	}
	WorldBuilderCallTimesPrivate::FSkipWalk Walk(Actions, Line, BusySeconds);
	// One that has not run has no pause.
	const double Since = bIsItself ? 0.0 : Endless;
	(void)Walk.WalkAll({Since, Since});
	return Walk.GetIsSkipped();
}
