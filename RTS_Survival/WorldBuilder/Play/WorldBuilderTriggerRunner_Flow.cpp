// Copyright (C) Bas Blokzijl - All rights reserved.

// What decides which line of a trigger comes next: an If, a wait for conditions and the loops.

#include "WorldBuilderTriggerRunner.h"

#include "RTS_Survival/WorldBuilder/Document/WorldBuilderBlocks.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatementTable.h"

namespace WorldBuilderTriggerFlowPrivate
{
	using EKind = EWorldBuilderStatementKind;

	// A loop without a wait goes on in the next look, so that the match never stands still.
	constexpr int32 MaxRoundsPerRun = 100;
	constexpr int32 MaxRoundsPerLook = 2000;
}

bool FWorldBuilderTriggerRunner::GetDoesBlockHold(const TArray<FWorldBuilderStatement>& Actions, const int32 Opener, const FOrigin& Origin)
{
	const WorldBuilderBlocks::FBlock Block = WorldBuilderBlocks::Find(Actions, Opener);
	const int32 First = Opener + 1;
	const bool bNeedsAll = Actions[Opener].Needs == EWorldBuilderNeeds::AllConditions;
	return GetDoHold(MakeArrayView(Actions).Mid(First, FMath::Max(Block.Then - First, 0)), bNeedsAll, Origin);
}

bool FWorldBuilderTriggerRunner::PassMark(const TArray<FWorldBuilderStatement>& Actions, const int32 Mark, FPartState& State)
{
	using namespace WorldBuilderTriggerFlowPrivate;
	const EKind Kind = Actions[Mark].Kind;
	const WorldBuilderBlocks::FBlock Block = WorldBuilderBlocks::FindAround(Actions, Mark);
	if (Kind == EKind::ElseBlock)
	{
		// The file refuses an Else without its If; should one ever get here, the actions only go on.
		State.NextAction = FMath::Max(Block.End, Mark) + 1;
		return true;
	}
	if (Kind == EKind::EndBlock)
	{
		const bool bIsOfLoop = not State.Origin.Loops.IsEmpty() && State.Origin.Loops.Last().Line == Block.If;
		State.NextAction = bIsOfLoop ? Block.If : Mark + 1;
		return true;
	}
	if (not WorldBuilderBlocks::GetIsOpener(Kind))
	{
		return true;
	}
	if (not Actions[Mark].bIsEnabled || not WorldBuilderStatements::GetIsComplete(Actions[Mark]))
	{
		State.NextAction = Block.End + 1;
		return true;
	}
	if (Kind == EKind::IfBlock)
	{
		State.NextAction = (GetDoesBlockHold(Actions, Mark, State.Origin) ? Block.Then : Block.Else) + 1;
		return true;
	}
	return Kind == EKind::WaitUntil ? PassWait(Actions, Mark, State) : PassLoop(Actions, Mark, State);
}

bool FWorldBuilderTriggerRunner::PassWait(const TArray<FWorldBuilderStatement>& Actions, const int32 Mark, FPartState& State)
{
	const bool bBeginsNow = State.WaitLine != Mark;
	if (bBeginsNow)
	{
		State.WaitLine = Mark;
		State.WaitBegan = State.FromSeconds;
		const bool bIsCalculated = not Actions[Mark].Numbers.IsEmpty();
		State.WaitSeconds = (bIsCalculated ? Calculate(Actions[Mark], State.Origin, M_Random) : Actions[Mark]).Seconds;
		// Written down, 0 stands for as long as it takes.
		State.bWaitHasEnd = bIsCalculated || State.WaitSeconds > 0.0;
	}
	const bool bHolds = not GetWaitsForUnits(Actions, Mark, State.Origin) && GetDoesBlockHold(Actions, Mark, State.Origin);
	const bool bIsOver = State.bWaitHasEnd && M_Seconds - State.WaitBegan >= State.WaitSeconds;
	if (not bHolds && not bIsOver)
	{
		State.NextAction = Mark;
		return false;
	}
	if (not bBeginsNow)
	{
		State.FromSeconds = bHolds ? M_Seconds : GetEndOfWait(State.WaitBegan + State.WaitSeconds);
	}
	State.WaitLine = INDEX_NONE;
	State.Origin.bWaitRanOut = not bHolds;
	State.NextAction = WorldBuilderBlocks::Find(Actions, Mark).End + 1;
	return true;
}

bool FWorldBuilderTriggerRunner::PassLoop(const TArray<FWorldBuilderStatement>& Actions, const int32 Mark, FPartState& State)
{
	using namespace WorldBuilderTriggerFlowPrivate;
	FOrigin& Origin = State.Origin;
	if (Origin.Loops.IsEmpty() || Origin.Loops.Last().Line != Mark)
	{
		BeginLoop(Actions[Mark], Mark, Origin);
	}
	// Each run has at least one round, so that loops without end do not keep the others from theirs.
	const bool bIsLookFull = M_RoundsInThisLook >= MaxRoundsPerLook && State.Rounds > 0;
	if (State.Rounds >= MaxRoundsPerRun || bIsLookFull)
	{
		State.NextAction = Mark;
		return false;
	}
	++State.Rounds;
	++M_RoundsInThisLook;
	++Origin.Loops.Last().Round;
	const WorldBuilderBlocks::FBlock Block = WorldBuilderBlocks::Find(Actions, Mark);
	if (GetHasRound(Actions, Origin))
	{
		State.NextAction = Block.Then + 1;
		return true;
	}
	EndLoop(Origin);
	State.NextAction = Block.End + 1;
	return true;
}

void FWorldBuilderTriggerRunner::BeginLoop(const FWorldBuilderStatement& Loop, const int32 Line, FOrigin& Origin)
{
	FWorldBuilderStatement Statement = Loop.Numbers.IsEmpty() ? Loop : Calculate(Loop, Origin, M_Random);
	FLoop Begun;
	Begun.Line = Line;
	Begun.Rounds = Statement.Number;
	if (Loop.Kind == EWorldBuilderStatementKind::RepeatForUnits && NameValues(Statement, Origin).IsEmpty())
	{
		Begun.Units = M_World.HoldMatching(Statement.Place.RegionKey, Statement.Place);
	}
	Origin.Loops.Add(MoveTemp(Begun));
}

bool FWorldBuilderTriggerRunner::GetHasRound(const TArray<FWorldBuilderStatement>& Actions, FOrigin& Origin)
{
	using namespace WorldBuilderTriggerFlowPrivate;
	FLoop& Loop = Origin.Loops.Last();
	switch (Actions[Loop.Line].Kind)
	{
	case EKind::RepeatTimes: return Loop.Round <= Loop.Rounds;
	case EKind::RepeatWhile: return GetDoesBlockHold(Actions, Loop.Line, Origin);
	case EKind::RepeatForUnits: break;
	default: return true;
	}
	DropCause(Loop.Unit);
	while (not Loop.Units.IsEmpty())
	{
		Loop.Unit = Loop.Units[0];
		Loop.Units.RemoveAt(0);
		if (M_World.CountLiving(Loop.Unit) > 0)
		{
			return true;
		}
		// Lost since the loop has begun.
		DropCause(Loop.Unit);
	}
	return false;
}

void FWorldBuilderTriggerRunner::Jump(const TArray<FWorldBuilderStatement>& Actions, const int32 Line, FPartState& State)
{
	const int32 Loop = WorldBuilderBlocks::FindLoop(Actions, Line);
	if (Loop == INDEX_NONE || State.Origin.Loops.IsEmpty())
	{
		return;
	}
	if (Actions[Line].Kind == EWorldBuilderStatementKind::NextRound)
	{
		State.NextAction = Loop;
		return;
	}
	EndLoop(State.Origin);
	State.NextAction = WorldBuilderBlocks::Find(Actions, Loop).End + 1;
}

void FWorldBuilderTriggerRunner::EndLoop(FOrigin& Origin)
{
	FLoop Loop = Origin.Loops.Pop();
	DropCause(Loop.Unit);
	for (int32& Unit : Loop.Units)
	{
		DropCause(Unit);
	}
}
