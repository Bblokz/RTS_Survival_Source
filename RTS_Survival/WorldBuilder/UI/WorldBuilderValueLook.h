// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatement.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderStatementTexts.h"

/** How the trigger screen shows what only the match knows: the values of events, of created units and of variables. */
namespace WorldBuilderValueLook
{
	// Of lines, rims and marks that belong to values.
	const FLinearColor& GetRim();
	/** Behind a value that the chosen line uses. */
	const FLinearColor& GetFill();
	/** Green for units, yellow for places. */
	const FLinearColor& GetColor(bool bIsPlace);
	FLinearColor GetColor(EWorldBuilderSentenceValue Kind);
	/** @return What the key of a field stands for, or None when that is a thing of the map. */
	EWorldBuilderSentenceValue GetKind(EWorldBuilderField Field, int32 Key);
	/** @return One of the editor's icons, without T_WB_. */
	const TCHAR* GetIcon(int32 Key, bool bIsPlace);
	/** @return "Unit or building" or "Place". */
	FText GetTypeName(bool bIsPlace);
	/** @return The text of a piece of a sentence; its colour says enough, so a name in a message has no brackets. */
	FText GetText(const FWorldBuilderSentencePart& Piece);
	/** @return Whether a piece has a colour of its own. */
	bool GetHasValue(const TArray<FWorldBuilderSentencePart>& Pieces);
}
