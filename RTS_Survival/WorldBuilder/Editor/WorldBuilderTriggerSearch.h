// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatement.h"

class UWorldBuilderCatalog;
struct FWorldBuilderDocument;
struct FWorldBuilderMission;
struct FWorldBuilderTrigger;
struct FWorldBuilderTriggerChoice;

/** Something of the map that triggers can use, as their fields name it. */
struct FWorldBuilderTriggerUse
{
	// Place for every point, also one with an area; Target for every force and building; Variable for one of any type.
	EWorldBuilderField Field = EWorldBuilderField::Place;
	int32 Key = INDEX_NONE;

	bool operator==(const FWorldBuilderTriggerUse& Other) const = default;
};

/** Finds triggers for the list of the trigger screen. */
namespace WorldBuilderTriggerSearch
{
	/**
	 * @return Whether the words are in the name, the comment or a line of the trigger, as the screen shows them, or in the name
	 * of the objective that it decides. Without words the answer is yes.
	 */
	bool GetHasWords(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog, const FWorldBuilderTrigger& Trigger,
	                 const FString& Words);
	/** @return The thing with its name; its key is INDEX_NONE when it is gone. */
	FWorldBuilderTriggerChoice Describe(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog,
	                                    const FWorldBuilderTriggerUse& Use);
	/** @return Whether a line of the trigger names it, a text shows it, or the trigger decides it. */
	bool GetIsUser(const FWorldBuilderTrigger& Trigger, const FWorldBuilderTriggerUse& Use);
	/** @return The ids of all triggers that use it, in the order of the map. */
	TArray<int32> ListUsers(const FWorldBuilderMission& Mission, const FWorldBuilderTriggerUse& Use);
}
