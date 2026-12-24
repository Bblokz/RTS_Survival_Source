// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderBlocks.h"

#include "WorldBuilderStatementTable.h"

namespace WorldBuilderBlocksPrivate
{
	using EKind = EWorldBuilderStatementKind;
	using ERole = EWorldBuilderStatementRole;
	using WorldBuilderBlocks::EArea;
	using WorldBuilderBlocks::FLinePlace;

	/** Reads a list from the top and knows which If/Then/Else are open. */
	class FReader
	{
	public:
		/** @return Whether the line may stand here. */
		bool Read(const EKind Kind, const int32 Line)
		{
			switch (Kind)
			{
			case EKind::IfBlock: return Open(Line);
			case EKind::ThenBlock: return GoOn(EArea::Conditions, EArea::Then);
			case EKind::ElseBlock: return GoOn(EArea::Then, EArea::Else);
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
		};

		/** @param Depth How many of the open ones are around the line. */
		void SetPlace(const int32 Depth)
		{
			M_Place = Depth > 0 ? FLinePlace{M_Open[Depth - 1].If, M_Open[Depth - 1].Area, Depth} : FLinePlace();
		}

		bool Open(const int32 Line)
		{
			SetPlace(M_Open.Num());
			const bool bMayStand = M_Place.Area != EArea::Conditions && M_Place.Depth < WorldBuilderBlocks::MaxDepth;
			M_Open.Add({Line, EArea::Conditions});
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
			return M_Open.Pop().Area == EArea::Else;
		}

		bool ReadOrdinary(const EKind Kind)
		{
			SetPlace(M_Open.Num());
			const ERole Wanted = M_Place.Area == EArea::Conditions ? ERole::Condition : ERole::Action;
			return WorldBuilderStatements::Get(Kind).Role == Wanted;
		}

		TArray<FOpen> M_Open;
		FLinePlace M_Place;
	};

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
			Inner += Kind == EKind::IfBlock ? 1 : 0;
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
			if (Kind == EKind::IfBlock && --Closed < 0)
			{
				return Above;
			}
		}
		return INDEX_NONE;
	}
}

bool WorldBuilderBlocks::GetIsMark(const EWorldBuilderStatementKind Kind)
{
	return Kind == EWorldBuilderStatementKind::IfBlock || GetIsInnerMark(Kind);
}

bool WorldBuilderBlocks::GetIsInnerMark(const EWorldBuilderStatementKind Kind)
{
	return Kind == EWorldBuilderStatementKind::ThenBlock || Kind == EWorldBuilderStatementKind::ElseBlock
		|| Kind == EWorldBuilderStatementKind::EndBlock;
}

TArray<FWorldBuilderStatement> WorldBuilderBlocks::MakeEmpty()
{
	using EKind = EWorldBuilderStatementKind;
	return {WorldBuilderStatements::Make(EKind::IfBlock), WorldBuilderStatements::Make(EKind::ThenBlock),
		WorldBuilderStatements::Make(EKind::ElseBlock), WorldBuilderStatements::Make(EKind::EndBlock)};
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
	Block.Then = FindMark(Actions, EKind::ThenBlock, If + 1);
	Block.Else = FindMark(Actions, EKind::ElseBlock, Block.Then + 1);
	Block.End = FindMark(Actions, EKind::EndBlock, Block.Else + 1);
	return Block;
}

WorldBuilderBlocks::FBlock WorldBuilderBlocks::FindAround(const TArray<FWorldBuilderStatement>& Actions, const int32 Line)
{
	const bool bIsIf = Actions.IsValidIndex(Line) && Actions[Line].Kind == EWorldBuilderStatementKind::IfBlock;
	const int32 If = bIsIf ? Line : WorldBuilderBlocksPrivate::FindOuterIf(Actions, FMath::Min(Line, Actions.Num()));
	return If == INDEX_NONE ? FBlock() : Find(Actions, If);
}

WorldBuilderBlocks::FLines WorldBuilderBlocks::ListTogether(const TArray<FWorldBuilderStatement>& Statements, const int32 Line)
{
	if (not Statements.IsValidIndex(Line) || GetIsInnerMark(Statements[Line].Kind))
	{
		return FLines();
	}
	const bool bIsIf = Statements[Line].Kind == EWorldBuilderStatementKind::IfBlock;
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
		return Kind == EKind::IfBlock ? Block.Then : bIsAsked ? Chosen + 1 : INDEX_NONE;
	}
	switch (Kind)
	{
	case EKind::IfBlock: return Block.End + 1;
	case EKind::ThenBlock: return Block.Else;
	case EKind::ElseBlock: return Block.End;
	default: return bIsAsked ? Block.Else : Chosen + 1;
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

bool WorldBuilderBlocks::GetIsSure(const TArray<FWorldBuilderStatement>& Statements, const int32 Line)
{
	return Statements.IsValidIndex(Line) && Statements[Line].bIsEnabled
		&& WorldBuilderBlocksPrivate::FindOuterIf(Statements, Line) == INDEX_NONE;
}
