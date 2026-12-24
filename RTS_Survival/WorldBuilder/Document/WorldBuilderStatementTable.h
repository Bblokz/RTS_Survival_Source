// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "WorldBuilderStatement.h"

/** One blank of a kind of statement. */
struct FWorldBuilderFieldInfo
{
	EWorldBuilderField Field = EWorldBuilderField::Minutes;
	// In front of the value, such as "Region".
	FText Label;
	// Numbers only.
	float Min = 0.f;
	float Max = 0.f;
	// Of the slider; typed values need no step.
	float Step = 1.f;
	// Where the slider ends when that is before Max, or 0.
	float SliderMax = 0.f;
	// Where the slider begins when that is after Min, or 0.
	float SliderMin = 0.f;
	// Sides only: the enemy cannot be chosen.
	bool bOnlyPlayers = false;
	// Choices only: older games know the kind but not this field, so a map only holds it when it is not the usual one.
	bool bIsLater = false;
};

/** What the editor, the match, the file and the map check know about one kind of statement. */
struct FWorldBuilderStatementInfo
{
	EWorldBuilderStatementKind Kind = EWorldBuilderStatementKind::MatchStarts;
	EWorldBuilderStatementRole Role = EWorldBuilderStatementRole::Event;
	FText Category;
	FText Name;
	// With {0}, {1} and so on where the values of the fields stand; every field has its place.
	FText Sentence;
	FText Hint;
	// Of the editor's icons, without T_WB_.
	const TCHAR* Icon = TEXT("");
	TArray<FWorldBuilderFieldInfo> Fields;
	// Events only: the match knows which units it was about (WorldBuilderFields::Cause).
	bool bGivesCause = false;
	// What a new one starts with. Things of the map are left empty; the editor fills them in.
	FWorldBuilderStatement Default;

	const FWorldBuilderFieldInfo* FindField(EWorldBuilderField Field) const;
	/** @return Whether the field can name the units that set the trigger off: WorldBuilderFields::Cause. */
	bool GetCanNameCause(EWorldBuilderField Field) const;
};

/** The one table of all statements. */
namespace WorldBuilderStatements
{
	/** @return Every kind, in the order in which the editor shows them. */
	const TArray<FWorldBuilderStatementInfo>& GetAll();
	const FWorldBuilderStatementInfo& Get(EWorldBuilderStatementKind Kind);
	FWorldBuilderStatement Make(EWorldBuilderStatementKind Kind);
	/** @return Other words by which the search of the editor finds this kind; empty when its name says enough. */
	FText GetSearchWords(EWorldBuilderStatementKind Kind);
	/** @return How long the text in a field of a statement of this kind can be. */
	int32 GetMaxTextLength(EWorldBuilderStatementKind Kind, EWorldBuilderField Field = EWorldBuilderField::Text);
	/** Brings every number and text that the kind uses within its limits. */
	void KeepWithinLimits(FWorldBuilderStatement& Statement);
	/** @return Whether a field has nothing in it and the statement needs it. */
	bool GetIsEmpty(const FWorldBuilderStatement& Statement, EWorldBuilderField Field);
	/** @return Whether no field is empty. */
	bool GetIsComplete(const FWorldBuilderStatement& Statement);
	/** Calls the visitor for each field that names something of the map, with its key. */
	void ForEachKey(FWorldBuilderStatement& Statement, TFunctionRef<void(EWorldBuilderField Field, int32& Key)> Visitor);
}
