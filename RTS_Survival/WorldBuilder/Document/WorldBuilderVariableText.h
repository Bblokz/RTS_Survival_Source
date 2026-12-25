// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

struct FWorldBuilderTrigger;
struct FWorldBuilderVariable;

/**
 * Values of variables in the texts that players see. The text of a statement has a mark with the id of the variable where its
 * value comes, so it keeps its meaning when the variable gets another name. The marks begin and end with characters that
 * nobody can type, so no text from before the variables has one. The editor shows "[name]" instead. What an event was about
 * has a mark too, with a number above the ids of variables.
 */
namespace WorldBuilderVariableTexts
{
	FString MakeMark(int32 Id);
	/** @param Key WorldBuilderFields::Cause or Attacker. @return The number in its mark; the text then has the name of the unit. */
	int32 GetIdOfEvent(int32 Key);
	/** @return WorldBuilderFields::Cause or Attacker for the number in such a mark, or INDEX_NONE for the id of a variable. */
	int32 GetEventKey(int32 Id);
	/** @return The ids of the variables in a text, in the order in which they stand there; also twice the same. */
	TArray<int32> ListIds(const FString& Text);
	/**
	 * @brief Writes something else in the place of the marks.
	 * @param Write Gets the place of a mark among the others, and its id. When it returns nothing the mark stays as it is.
	 */
	FString Replace(const FString& Text, TFunctionRef<TOptional<FString>(int32 Place, int32 Id)> Write);
	/** @return The text with the values: the first mark gets the first word, and so on. A mark without a word becomes nothing. */
	FString Fill(const FString& Text, const TArray<FString>& Words);
	/** @return The text with the values that the variables have when a match begins. */
	FString FillStart(const FString& Text, const TArray<FWorldBuilderVariable>& Variables);
	/**
	 * @param Trigger The one with the text, whose events give their values names; null for general names.
	 * @return The text as the editor shows it: with "[name]" for each variable.
	 */
	FString FillNames(const FString& Text, const TArray<FWorldBuilderVariable>& Variables, const FWorldBuilderTrigger* Trigger = nullptr);
	/** @return What the player has typed, with a mark for each "[name]" of a variable. */
	FString ReadNames(const FString& Typed, const TArray<FWorldBuilderVariable>& Variables, const FWorldBuilderTrigger* Trigger = nullptr);
	/** Cuts the text off, but never in the middle of a mark. */
	void Shorten(FString& Text, int32 MaxLength);
	/** Takes the marks of variables out that are not on the map. */
	void ForgetMissing(FString& Text, const TArray<FWorldBuilderVariable>& Variables);
}
