// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderBlocks.h"
#include "WorldBuilderTriggerTestParts.h"

/** Short ways to make an If/Then/Else and lines about variables. */
namespace WorldBuilderBranchTestParts
{
	using EKind = EWorldBuilderStatementKind;
	using FStatements = TArray<FWorldBuilderStatement>;

	/** @return The flat lines of one If/Then/Else. */
	inline FStatements MakeBranch(const FStatements& Conditions, const FStatements& Then, const FStatements& Else = {})
	{
		FStatements Lines = {WorldBuilderStatements::Make(EKind::IfBlock)};
		Lines.Append(Conditions);
		Lines.Add(WorldBuilderStatements::Make(EKind::ThenBlock));
		Lines.Append(Then);
		Lines.Add(WorldBuilderStatements::Make(EKind::ElseBlock));
		Lines.Append(Else);
		Lines.Add(WorldBuilderStatements::Make(EKind::EndBlock));
		return Lines;
	}

	/** @return The flat lines of a loop or of a wait for conditions. @param Opener Its first line. */
	inline FStatements MakeBlock(const FWorldBuilderStatement& Opener, const FStatements& Actions, const FStatements& Conditions = {})
	{
		FStatements Lines = WorldBuilderBlocks::MakeEmpty(Opener.Kind);
		Lines[0] = Opener;
		// The last line is the end; what asks has a mark between its conditions and its actions, but for a wait.
		Lines.Insert(Actions, Lines.Num() - 1);
		Lines.Insert(Conditions, 1);
		return Lines;
	}

	inline FWorldBuilderStatement MakeVariableLine(const EKind Kind, const int32 Id, const int32 Value,
	                                               const EWorldBuilderCompare Compare = EWorldBuilderCompare::AtLeast)
	{
		FWorldBuilderStatement Line = WorldBuilderStatements::Make(Kind);
		Line.VariableId = Id;
		Line.Value = Value;
		Line.Compare = Compare;
		return Line;
	}

	/** @return Every list of marks with this length: 4 to the power of the length. */
	inline TArray<FStatements> ListEveryOrder(const int32 Length)
	{
		TArray<FStatements> Lists = {{}};
		for (int32 Step = 0; Step < Length; ++Step)
		{
			TArray<FStatements> Longer;
			for (const FStatements& List : Lists)
			{
				for (const EKind Mark : {EKind::IfBlock, EKind::ThenBlock, EKind::ElseBlock, EKind::EndBlock})
				{
					Longer.Add_GetRef(List).Add(WorldBuilderStatements::Make(Mark));
				}
			}
			Lists = MoveTemp(Longer);
		}
		return Lists;
	}
}
