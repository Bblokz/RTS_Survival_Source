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
	// What a new one starts with. Things of the map are left empty; the editor fills them in.
	FWorldBuilderStatement Default;

	const FWorldBuilderFieldInfo* FindField(EWorldBuilderField Field) const;
	/** @return Whether the field can name a value of the event or of a variable: WorldBuilderFields::Cause and the others. */
	bool GetCanNameCause(EWorldBuilderField Field) const;
};

/** The one table of all statements. */
namespace WorldBuilderStatements
{
	/** @return Every kind, in the order in which the editor shows them. */
	const TArray<FWorldBuilderStatementInfo>& GetAll();
	const FWorldBuilderStatementInfo& Get(EWorldBuilderStatementKind Kind);
	/**
	 * @brief Calls the visitor for each field that a statement uses now, from top to bottom: those of its kind, with what the
	 * chosen way to find a place needs instead of the place itself.
	 */
	void ForEachField(const FWorldBuilderStatement& Statement, TFunctionRef<void(const FWorldBuilderFieldInfo& Info)> Visitor);
	/** @return The field when the statement uses it now, or null. */
	const FWorldBuilderFieldInfo* FindField(const FWorldBuilderStatement& Statement, EWorldBuilderField Field);
	/** @return Whether an action of this kind brings units or a building, which the lines below it can name. */
	bool GetBringsUnits(EWorldBuilderStatementKind Kind);
	/** @return Whether a line looks at one unit at a time, whoever it is: its search says which one is meant. */
	bool GetIsAboutOne(EWorldBuilderStatementKind Kind);
	/** @return Whether an action of this kind has a place. */
	bool GetHasPlace(EWorldBuilderStatementKind Kind);
	/** @return Whether an action of this kind can use the field, whatever way it finds its place now. */
	bool GetCanUse(EWorldBuilderStatementKind Kind, EWorldBuilderField Field);
	/** @return Whether a number is as a comparison wants it. */
	bool GetIsRight(int32 Seen, EWorldBuilderCompare Compare, int32 Wanted);
	/** @return Whether a source of a calculated number names a thing of the map, an objective, trigger or variable. */
	bool GetNamesInSource(const FWorldBuilderStatement& Source, EWorldBuilderField Field, int32 Key);
	/** @return Whether the statement names a thing of the map, an objective, trigger or variable, also in one of its numbers. */
	bool GetNames(const FWorldBuilderStatement& Statement, EWorldBuilderField Field, int32 Key);
	/**
	 * @return What the action takes instead when the match does not know what this field names (EWorldBuilderField::ElsePlace and
	 * the others), or EWorldBuilderField::Count for a field that always has a value.
	 */
	EWorldBuilderField GetElseField(EWorldBuilderStatementKind Kind, EWorldBuilderField Field);
	/** @return Whether a statement of this kind can have a value in the field although the field is not in its row. */
	bool GetCanHaveExtra(EWorldBuilderStatementKind Kind, EWorldBuilderField Field);
	/** Calls the visitor for each such field that has a value: the number of an event or of an action that brings units, and what an action takes instead. */
	void ForEachExtra(const FWorldBuilderStatement& Statement, TFunctionRef<void(EWorldBuilderField Field)> Visitor);
	FWorldBuilderStatement Make(EWorldBuilderStatementKind Kind);
	/** @return Other words by which the search of the editor finds this kind; empty when its name says enough. */
	FText GetSearchWords(EWorldBuilderStatementKind Kind);
	/** @return How long the text in a field of a statement of this kind can be. */
	int32 GetMaxTextLength(EWorldBuilderStatementKind Kind, EWorldBuilderField Field = EWorldBuilderField::Text);
	/**
	 * @param Words What stands for each mark in the text.
	 * @return The text as the players see it. Titles and the words of the end screen have room for so many letters, and end with dots
	 * when the words are longer.
	 */
	FString FillText(const FWorldBuilderStatement& Statement, const TArray<FString>& Words);
	/** Brings every number and text that the kind uses within its limits. */
	void KeepWithinLimits(FWorldBuilderStatement& Statement);
	/** @return Whether a field has nothing in it and the statement needs it. */
	bool GetIsEmpty(const FWorldBuilderStatement& Statement, EWorldBuilderField Field);
	/** Empties the keys that other ways to find a place have left in the statement; on another map they name something else. */
	void ForgetHiddenPlace(FWorldBuilderStatement& Statement);
	/** @return Whether no field is empty. */
	bool GetIsComplete(const FWorldBuilderStatement& Statement);
	/** Calls the visitor for each field that names something of the map, with its key; also for what an action takes instead. */
	void ForEachKey(FWorldBuilderStatement& Statement, TFunctionRef<void(EWorldBuilderField Field, int32& Key)> Visitor);
}
