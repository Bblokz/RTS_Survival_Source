// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderBlocks.h"

#include "WorldBuilderStatementTable.h"

namespace WorldBuilderBlocksPrivate
{
	using EKind = EWorldBuilderStatementKind;
	using ERole = EWorldBuilderStatementRole;
	using WorldBuilderBlocks::EArea;
	using WorldBuilderBlocks::FLinePlace;

	/** Reads a list from the top and knows which blocks are open. */
	class FReader
	{
	public:
		/** @return Whether the line may stand here. */
		bool Read(const EKind Kind, const int32 Line)
		{
			if (WorldBuilderBlocks::GetIsOpener(Kind))
			{
				return Open(Kind, Line);
			}
			switch (Kind)
			{
			case EKind::ThenBlock: return GoOn(EArea::Conditions, EArea::Then) && M_Open.Last().Kind != EKind::WaitUntil;
			case EKind::ElseBlock: return GoOn(EArea::Then, EArea::Else) && M_Open.Last().Kind == EKind::IfBlock;
			case EKind::EndBlock: return Close();
			default: return ReadOrdinary(Kind);
			}
		}

		const FLinePlace& GetPlace() const { return M_Place; }
		bool GetIsClosed() const { return M_Open.IsEmpty(); }

	private:
		struct FOpen
		{
			int32 If = INDEX_NONE;
			EArea Area = EArea::Conditions;
			EKind Kind = EKind::IfBlock;
		};

		/** @return Where a block has to be when its End comes. */
		static EArea GetLastArea(const EKind Opener)
		{
			return Opener == EKind::IfBlock ? EArea::Else : Opener == EKind::WaitUntil ? EArea::Conditions : EArea::Then;
		}

		/** @param Depth How many of the open ones are around the line. */
		void SetPlace(const int32 Depth)
		{
			M_Place = Depth > 0 ? FLinePlace{M_Open[Depth - 1].If, M_Open[Depth - 1].Area, Depth} : FLinePlace();
		}

		bool Open(const EKind Kind, const int32 Line)
		{
			SetPlace(M_Open.Num());
			const bool bMayStand = M_Place.Area != EArea::Conditions && M_Place.Depth < WorldBuilderBlocks::MaxDepth;
			M_Open.Add({Line, WorldBuilderBlocks::GetHasConditions(Kind) ? EArea::Conditions : EArea::Then, Kind});
			return bMayStand;
		}

		bool GoOn(const EArea From, const EArea To)
		{
			SetPlace(FMath::Max(M_Open.Num() - 1, 0));
			if (M_Open.IsEmpty() || M_Open.Last().Area != From)
			{
				return false;
			}
			M_Open.Last().Area = To;
			return true;
		}

		bool Close()
		{
			SetPlace(FMath::Max(M_Open.Num() - 1, 0));
			if (M_Open.IsEmpty())
			{
				return false;
			}
			const FOpen Closed = M_Open.Pop();
			return Closed.Area == GetLastArea(Closed.Kind);
		}

		bool ReadOrdinary(const EKind Kind)
		{
			SetPlace(M_Open.Num());
			const ERole Wanted = M_Place.Area == EArea::Conditions ? ERole::Condition : ERole::Action;
			const bool bIsOfLoop = Kind == EKind::LeaveLoop || Kind == EKind::NextRound;
			const bool bHasLoop = M_Open.ContainsByPredicate([](const FOpen& Each) { return WorldBuilderBlocks::GetIsLoop(Each.Kind); });
			return WorldBuilderStatements::Get(Kind).Role == Wanted && (bHasLoop || not bIsOfLoop);
		}

		TArray<FOpen> M_Open;
		FLinePlace M_Place;
	};

	/** @return Whether an action goes to another line than the one below it. */
	bool GetIsJump(const FWorldBuilderStatement& Action)
	{
		return Action.bIsEnabled && (Action.Kind == EKind::LeaveLoop || Action.Kind == EKind::NextRound);
	}

	/** @return The first line from a place on that has this mark for the same If, or the end of the list. */
	int32 FindMark(const TArray<FWorldBuilderStatement>& Actions, const EKind Mark, const int32 From)
	{
		int32 Inner = 0;
		for (int32 Line = From; Line < Actions.Num(); ++Line)
		{
			const EKind Kind = Actions[Line].Kind;
			if (Inner == 0 && Kind == Mark)
			{
				return Line;
			}
			Inner += WorldBuilderBlocks::GetIsOpener(Kind) ? 1 : 0;
			Inner -= Kind == EKind::EndBlock ? 1 : 0;
			if (Inner < 0)
			{
				break;
			}
		}
		return Actions.Num();
	}

	/** @return The If around a line, or INDEX_NONE. A mark Then, Else or End is inside its own If here. */
	int32 FindOuterIf(const TArray<FWorldBuilderStatement>& Actions, const int32 Line)
	{
		int32 Closed = 0;
		for (int32 Above = Line - 1; Above >= 0; --Above)
		{
			const EKind Kind = Actions[Above].Kind;
			Closed += Kind == EKind::EndBlock ? 1 : 0;
			if (WorldBuilderBlocks::GetIsOpener(Kind) && --Closed < 0)
			{
				return Above;
			}
		}
		return INDEX_NONE;
	}
}

bool WorldBuilderBlocks::GetHasConditions(const EWorldBuilderStatementKind Opener)
{
	return Opener == EWorldBuilderStatementKind::IfBlock || Opener == EWorldBuilderStatementKind::WaitUntil
		|| Opener == EWorldBuilderStatementKind::RepeatWhile;
}

bool WorldBuilderBlocks::GetIsLoop(const EWorldBuilderStatementKind Opener)
{
	return Opener == EWorldBuilderStatementKind::RepeatTimes || Opener == EWorldBuilderStatementKind::RepeatWhile
		|| Opener == EWorldBuilderStatementKind::RepeatForever || Opener == EWorldBuilderStatementKind::RepeatForUnits;
}

bool WorldBuilderBlocks::GetIsOpener(const EWorldBuilderStatementKind Kind)
{
	return GetHasConditions(Kind) || GetIsLoop(Kind);
}

bool WorldBuilderBlocks::GetIsMark(const EWorldBuilderStatementKind Kind)
{
	return GetIsOpener(Kind) || GetIsInnerMark(Kind);
}

bool WorldBuilderBlocks::GetIsInnerMark(const EWorldBuilderStatementKind Kind)
{
	return Kind == EWorldBuilderStatementKind::ThenBlock || Kind == EWorldBuilderStatementKind::ElseBlock
		|| Kind == EWorldBuilderStatementKind::EndBlock;
}

TArray<FWorldBuilderStatement> WorldBuilderBlocks::MakeEmpty(const EWorldBuilderStatementKind Opener)
{
	using EKind = EWorldBuilderStatementKind;
	TArray<FWorldBuilderStatement> Marks = {WorldBuilderStatements::Make(Opener)};
	if (Opener == EKind::IfBlock || Opener == EKind::RepeatWhile)
	{
		Marks.Add(WorldBuilderStatements::Make(EKind::ThenBlock));
	}
	if (Opener == EKind::IfBlock)
	{
		Marks.Add(WorldBuilderStatements::Make(EKind::ElseBlock));
	}
	Marks.Add(WorldBuilderStatements::Make(EKind::EndBlock));
	return Marks;
}

int32 WorldBuilderBlocks::FindOuter(const TArray<FWorldBuilderStatement>& Actions, const int32 Line)
{
	return WorldBuilderBlocksPrivate::FindOuterIf(Actions, Line);
}

int32 WorldBuilderBlocks::FindFirstBeside(const TArray<FWorldBuilderStatement>& Actions, const int32 Outer, const int32 Line)
{
	const FBlock Block = Find(Actions, Outer);
	return (Line > Block.Else ? Block.Else : Block.Then) + 1;
}

int32 WorldBuilderBlocks::FindLoop(const TArray<FWorldBuilderStatement>& Actions, const int32 Line)
{
	int32 Above = WorldBuilderBlocksPrivate::FindOuterIf(Actions, Line);
	while (Above != INDEX_NONE && not GetIsLoop(Actions[Above].Kind))
	{
		Above = WorldBuilderBlocksPrivate::FindOuterIf(Actions, Above);
	}
	return Above;
}

bool WorldBuilderBlocks::GetIsRight(const TArray<FWorldBuilderStatement>& Actions)
{
	WorldBuilderBlocksPrivate::FReader Reader;
	for (int32 Line = 0; Line < Actions.Num(); ++Line)
	{
		if (not Reader.Read(Actions[Line].Kind, Line))
		{
			return false;
		}
	}
	return Reader.GetIsClosed();
}

TArray<WorldBuilderBlocks::FLinePlace> WorldBuilderBlocks::ListPlaces(const TArray<FWorldBuilderStatement>& Actions)
{
	WorldBuilderBlocksPrivate::FReader Reader;
	TArray<FLinePlace> Places;
	for (int32 Line = 0; Line < Actions.Num(); ++Line)
	{
		(void)Reader.Read(Actions[Line].Kind, Line);
		Places.Add(Reader.GetPlace());
	}
	return Places;
}

WorldBuilderBlocks::FBlock WorldBuilderBlocks::Find(const TArray<FWorldBuilderStatement>& Actions, const int32 If)
{
	using namespace WorldBuilderBlocksPrivate;
	FBlock Block;
	Block.If = If;
	const EKind Opener = Actions.IsValidIndex(If) ? Actions[If].Kind : EKind::IfBlock;
	if (not GetIsOpener(Opener) || Opener == EKind::IfBlock)
	{
		Block.Then = FindMark(Actions, EKind::ThenBlock, If + 1);
		Block.Else = FindMark(Actions, EKind::ElseBlock, Block.Then + 1);
		Block.End = FindMark(Actions, EKind::EndBlock, Block.Else + 1);
		return Block;
	}
	const bool bHasThen = Opener == EKind::RepeatWhile;
	const int32 Then = bHasThen ? FindMark(Actions, EKind::ThenBlock, If + 1) : If;
	Block.End = FindMark(Actions, EKind::EndBlock, Then + 1);
	Block.Else = Block.End;
	Block.Then = Opener == EKind::WaitUntil ? Block.End : Then;
	return Block;
}

WorldBuilderBlocks::FBlock WorldBuilderBlocks::FindAround(const TArray<FWorldBuilderStatement>& Actions, const int32 Line)
{
	const bool bIsIf = Actions.IsValidIndex(Line) && GetIsOpener(Actions[Line].Kind);
	const int32 If = bIsIf ? Line : WorldBuilderBlocksPrivate::FindOuterIf(Actions, FMath::Min(Line, Actions.Num()));
	return If == INDEX_NONE ? FBlock() : Find(Actions, If);
}

WorldBuilderBlocks::FLines WorldBuilderBlocks::ListTogether(const TArray<FWorldBuilderStatement>& Statements, const int32 Line)
{
	if (not Statements.IsValidIndex(Line) || GetIsInnerMark(Statements[Line].Kind))
	{
		return FLines();
	}
	const bool bIsIf = GetIsOpener(Statements[Line].Kind);
	const int32 Last = bIsIf ? FMath::Min(Find(Statements, Line).End, Statements.Num() - 1) : Line;
	return {Line, Last - Line + 1};
}

int32 WorldBuilderBlocks::FindLineForNew(const TArray<FWorldBuilderStatement>& Actions, const int32 Chosen,
                                         const EWorldBuilderStatementRole Role)
{
	using EKind = EWorldBuilderStatementKind;
	if (not Actions.IsValidIndex(Chosen) || Role == EWorldBuilderStatementRole::Event)
	{
		return INDEX_NONE;
	}
	const EKind Kind = Actions[Chosen].Kind;
	const FBlock Block = FindAround(Actions, Chosen);
	const bool bIsAsked = ListPlaces(Actions)[Chosen].Area == EArea::Conditions && not GetIsMark(Kind);
	if (Role == EWorldBuilderStatementRole::Condition)
	{
		return GetHasConditions(Kind) ? Block.Then : bIsAsked ? Chosen + 1 : INDEX_NONE;
	}
	if (GetIsOpener(Kind))
	{
		return GetHasConditions(Kind) ? Block.End + 1 : Block.End;
	}
	const bool bIsOfWait = Block.If != INDEX_NONE && Actions[Block.If].Kind == EKind::WaitUntil;
	switch (Kind)
	{
	case EKind::ThenBlock: return Block.Else;
	case EKind::ElseBlock: return Block.End;
	default: return not bIsAsked ? Chosen + 1 : bIsOfWait ? Block.End + 1 : Block.Else;
	}
}

int32 WorldBuilderBlocks::Move(TArray<FWorldBuilderStatement>& Actions, const FLines& Lines, const int32 Step)
{
	if (Lines.Num <= 0 || Step == 0)
	{
		return INDEX_NONE;
	}
	const TArray<FWorldBuilderStatement> Moved(Actions.GetData() + Lines.First, Lines.Num);
	TArray<FWorldBuilderStatement> Rest = Actions;
	Rest.RemoveAt(Lines.First, Lines.Num);
	const bool bIsCondition = WorldBuilderStatements::Get(Moved[0].Kind).Role == EWorldBuilderStatementRole::Condition;
	for (int32 First = Lines.First + Step; First >= 0 && First <= Rest.Num(); First += Step)
	{
		TArray<FWorldBuilderStatement> Tried = Rest;
		Tried.Insert(Moved, First);
		if (GetIsRight(Tried))
		{
			Actions = MoveTemp(Tried);
			return First;
		}
		if (bIsCondition)
		{
			break;
		}
	}
	return INDEX_NONE;
}

bool WorldBuilderBlocks::GetIsLive(const TArray<FWorldBuilderStatement>& Statements, const int32 Line)
{
	for (int32 Each = Line; Each != INDEX_NONE; Each = WorldBuilderBlocksPrivate::FindOuterIf(Statements, Each))
	{
		if (not Statements.IsValidIndex(Each) || not Statements[Each].bIsEnabled)
		{
			return false;
		}
	}
	return true;
}

bool WorldBuilderBlocks::GetAreApart(const TArray<FWorldBuilderStatement>& Actions, const int32 Line, const int32 Other)
{
	for (int32 Outer = FindOuter(Actions, Line); Outer != INDEX_NONE; Outer = FindOuter(Actions, Outer))
	{
		const FBlock Block = Find(Actions, Outer);
		const bool bHasBoth = FMath::Min(Line, Other) > Block.Then && FMath::Max(Line, Other) < Block.End;
		if (bHasBoth && (Line > Block.Else) != (Other > Block.Else))
		{
			return true;
		}
	}
	return false;
}

bool WorldBuilderBlocks::GetIsJumped(const TArray<FWorldBuilderStatement>& Actions, const int32 Line)
{
	int32 Each = Line;
	for (int32 Outer = FindOuter(Actions, Each); Outer != INDEX_NONE; Outer = FindOuter(Actions, Each))
	{
		for (int32 Above = FindFirstBeside(Actions, Outer, Each); Above < Each; ++Above)
		{
			if (WorldBuilderBlocksPrivate::GetIsJump(Actions[Above]))
			{
				return true;
			}
			Above = GetIsOpener(Actions[Above].Kind) ? Find(Actions, Above).End : Above;
		}
		Each = Outer;
	}
	return false;
}

bool WorldBuilderBlocks::GetHasJump(const TArray<FWorldBuilderStatement>& Actions, const int32 Loop)
{
	const int32 End = FMath::Min(Find(Actions, Loop).End, Actions.Num());
	for (int32 Line = Loop + 1; Line < End; ++Line)
	{
		const bool bIsOne = WorldBuilderBlocksPrivate::GetIsJump(Actions[Line]) && FindLoop(Actions, Line) == Loop;
		if (bIsOne && GetIsLive(Actions, Line) && not GetIsJumped(Actions, Line))
		{
			return true;
		}
	}
	return false;
}

bool WorldBuilderBlocks::GetSurelyRepeats(const TArray<FWorldBuilderStatement>& Actions, const int32 Loop)
{
	const FWorldBuilderStatement& Opener = Actions[Loop];
	return Opener.Kind == EWorldBuilderStatementKind::RepeatTimes && Opener.bIsEnabled && Opener.Numbers.IsEmpty() && Opener.Number >= 1
		&& not GetHasJump(Actions, Loop);
}

bool WorldBuilderBlocks::GetIsSure(const TArray<FWorldBuilderStatement>& Statements, const int32 Line)
{
	return Statements.IsValidIndex(Line) && Statements[Line].bIsEnabled
		&& WorldBuilderBlocksPrivate::FindOuterIf(Statements, Line) == INDEX_NONE;
}
