// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "WorldBuilderBlocks.h"
#include "WorldBuilderTrigger.h"

/**
 * @brief Goes through the actions of a trigger in the order of a match, without a match: a check says what each action does with what it
 * wants to know. Where the match can go two ways, as with an If, both are followed and joined. What stands below "Next round", "Leave
 * the loop" or a loop without end is never reached.
 * @tparam TState What the check wants to know at each line.
 */
template <typename TState>
class TWorldBuilderActionWalk
{
public:
	using FState = TOptional<TState>;

	explicit TWorldBuilderActionWalk(const TArray<FWorldBuilderStatement>& Actions)
		: M_Actions(Actions)
	{
	}

	virtual ~TWorldBuilderActionWalk() = default;
	UE_NONCOPYABLE(TWorldBuilderActionWalk)

	/** @return What is so after the last action, or nothing when the match never gets there. */
	FState WalkAll(const TState& Start) { return Walk(0, M_Actions.Num(), Start).Through; }

protected:
	/** The ways out of some lines; those that the match never takes are not set. */
	struct FEnds
	{
		FState Through;
		FState NextRound;
		FState Left;
	};

	/** An action that is on, or a wait for conditions. */
	virtual void Pass(int32 Line, TState& State) = 0;
	/** @return What is so below a loop, or nothing when the match never gets out of it. */
	virtual FState PassLoop(const WorldBuilderBlocks::FBlock& Block, const TState& Start) = 0;
	/** @return What is so when the match can have come either way. */
	virtual TState Join(const TState& One, const TState& Other) const = 0;
	/** Any line that the match comes to, also one that is off and the conditions of a block. */
	virtual void Look(int32 Line, const TState& State) {}
	/** @return Whether a block that is off is gone through all the same. */
	virtual bool GetLooksInside(const WorldBuilderBlocks::FBlock& Block) const { return false; }

	FState JoinWays(const FState& One, const FState& Other) const
	{
		return One.IsSet() && Other.IsSet() ? FState(Join(One.GetValue(), Other.GetValue())) : One.IsSet() ? One : Other;
	}

	FEnds WalkRound(const WorldBuilderBlocks::FBlock& Block, const TState& Start)
	{
		LookAtHead(Block, Start);
		return Walk(Block.Then + 1, Block.End, Start);
	}

	/** @return Whether the rounds of a loop are a number that the player has written down. */
	bool GetIsCounted(const int32 Loop) const
	{
		return M_Actions[Loop].Kind == EWorldBuilderStatementKind::RepeatTimes && M_Actions[Loop].Numbers.IsEmpty();
	}

	/** @return Whether a loop can end without any round. */
	bool GetCanBeNone(const int32 Loop) const
	{
		return not GetIsCounted(Loop) && M_Actions[Loop].Kind != EWorldBuilderStatementKind::RepeatForever;
	}

	const TArray<FWorldBuilderStatement>& M_Actions;

private:
	FEnds Walk(const int32 First, const int32 End, const TState& Start)
	{
		FEnds Ends;
		Ends.Through = Start;
		for (int32 Line = First; Line < FMath::Min(End, M_Actions.Num()) && Ends.Through.IsSet(); ++Line)
		{
			const FWorldBuilderStatement& Each = M_Actions[Line];
			if (WorldBuilderBlocks::GetIsOpener(Each.Kind))
			{
				Line = PassBlock(WorldBuilderBlocks::Find(M_Actions, Line), Ends);
				continue;
			}
			Look(Line, Ends.Through.GetValue());
			if (Each.bIsEnabled)
			{
				PassLine(Line, Ends);
			}
		}
		return Ends;
	}

	void PassLine(const int32 Line, FEnds& Ends)
	{
		const EWorldBuilderStatementKind Kind = M_Actions[Line].Kind;
		if (Kind != EWorldBuilderStatementKind::NextRound && Kind != EWorldBuilderStatementKind::LeaveLoop)
		{
			Pass(Line, Ends.Through.GetValue());
			return;
		}
		FState& Way = Kind == EWorldBuilderStatementKind::NextRound ? Ends.NextRound : Ends.Left;
		Way = JoinWays(Way, Ends.Through);
		Ends.Through.Reset();
	}

	/** @return The last line of the block. */
	int32 PassBlock(const WorldBuilderBlocks::FBlock& Block, FEnds& Ends)
	{
		const TState Start = Ends.Through.GetValue();
		const FWorldBuilderStatement& Opener = M_Actions[Block.If];
		if (WorldBuilderBlocks::GetIsLoop(Opener.Kind))
		{
			const bool bIsPassed = Opener.bIsEnabled || GetLooksInside(Block);
			Ends.Through = bIsPassed ? PassLoop(Block, Start) : Ends.Through;
			return Block.End;
		}
		LookAtHead(Block, Start);
		if (not Opener.bIsEnabled && not GetLooksInside(Block))
		{
			return Block.End;
		}
		if (Opener.Kind == EWorldBuilderStatementKind::WaitUntil)
		{
			Pass(Block.If, Ends.Through.GetValue());
			return Block.End;
		}
		const FEnds Then = Walk(Block.Then + 1, Block.Else, Start);
		const FEnds Else = Walk(Block.Else + 1, Block.End, Start);
		Ends.Through = JoinWays(Then.Through, Else.Through);
		Ends.NextRound = JoinWays(Ends.NextRound, JoinWays(Then.NextRound, Else.NextRound));
		Ends.Left = JoinWays(Ends.Left, JoinWays(Then.Left, Else.Left));
		return Block.End;
	}

	/** The first line of a block and its conditions. */
	void LookAtHead(const WorldBuilderBlocks::FBlock& Block, const TState& State)
	{
		for (int32 Line = Block.If; Line <= FMath::Min(Block.Then, M_Actions.Num() - 1); ++Line)
		{
			Look(Line, State);
		}
	}
};
