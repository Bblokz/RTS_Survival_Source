// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatement.h"

class UW_Portrait;
class UWorldBuilderCatalog;
struct FWorldBuilderDocument;

/** A piece of a sentence: plain words, or the value of a field that the player can click. */
struct FWorldBuilderSentencePart
{
	FText Text;
	TOptional<EWorldBuilderField> Field;
	// The field has no value yet, or names something that does not fit.
	bool bIsEmpty = false;
};

/** Writes the statements of triggers out for the player. */
namespace WorldBuilderStatementTexts
{
	/** @return The name of one value of a field of the type Choice. */
	FText GetChoiceName(EWorldBuilderField Field, uint8 Value);
	FText GetAmbienceName(EWorldBuilderAmbience Ambience);
	/** @return The owners that have a base on the map, in the order of their start positions. */
	TArray<EWorldBuilderOwner> ListBases(const FWorldBuilderDocument& Document);
	/** @return Whether the field needs a value, or what it names is not on the map or does not fit. */
	bool GetIsMissing(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog,
	                  const FWorldBuilderStatement& Statement, EWorldBuilderField Field);
	/** @return The value of a field, or words that ask for one. */
	FText GetValue(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog,
	               const FWorldBuilderStatement& Statement, EWorldBuilderField Field);
	TArray<FWorldBuilderSentencePart> GetParts(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog,
	                                           const FWorldBuilderStatement& Statement);
	/** @return The whole sentence on one line; a long message is cut off. */
	FText GetSentence(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog,
	                  const FWorldBuilderStatement& Statement);
	/** @return The portrait of the game's interface, which knows every speaker, or null; the class default object. */
	const UW_Portrait* GetPortraits();
	/** @return The speakers with a picture, in the order of the game. */
	TArray<ERTSPortraitTypes> ListSpeakers();
}
