// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatement.h"

#include "WorldBuilderTriggerEffects.generated.h"

class UWorldBuilderTerrain;
enum class ERTSResourceType : uint8;
struct FWorldBuilderMission;
struct FWorldBuilderPoint;

/** An action of a trigger that the players see; the host of a co-op match tells the second player's PC with it. */
USTRUCT()
struct FWorldBuilderShownAction
{
	GENERATED_BODY()

	// Counts up from 1 through the whole match.
	UPROPERTY()
	int32 Serial = 0;

	// Places in the lists of the map.
	UPROPERTY()
	int32 Trigger = INDEX_NONE;

	UPROPERTY()
	int32 Action = INDEX_NONE;

	// What only the host knows: the seconds that a clock or a change of the light has left; or X and Y in centimetres of the place
	// of the action, with the key of the point when it is one of the map; or X and Y of a unit with a mark or of each stop of a route.
	UPROPERTY()
	TArray<int32> Numbers;

	// What stands for each mark in the text.
	UPROPERTY()
	TArray<FString> Words;

	// WorldBuilderNumbers::ListResults: only the host works numbers out.
	UPROPERTY()
	TArray<float> Results;

	bool operator==(const FWorldBuilderShownAction& Other) const = default;
};

/** What the triggers of a custom map do to a running match, apart from the units and the objectives. */
namespace WorldBuilderTriggerEffects
{
	/** @return Whether each person sees or hears the action on their own PC. */
	bool GetIsShown(EWorldBuilderStatementKind Kind);
	/**
	 * @param Kind What the action does.
	 * @param ObjectiveLeft FWorldBuilderObjectiveProgress::Left of its objective before the action; only counts for one that
	 * starts an objective.
	 * @return Whether there is something to show now. An objective that is open or over already does not start again.
	 */
	bool GetIsNews(EWorldBuilderStatementKind Kind, int32 ObjectiveLeft);
	/** @return The action with the words for the marks in its text, and the numbers that the host has worked out. */
	FWorldBuilderStatement Fill(const FWorldBuilderStatement& Action, const FWorldBuilderShownAction& Shown);
	/**
	 * @brief Shows an action to the person at this PC. An objective that starts gets its marks on the ground and the minimap.
	 * @param Action What Fill has made.
	 * @param Shown What came with the action.
	 */
	void Show(UWorld& World, const UWorldBuilderTerrain& Terrain, const FWorldBuilderMission& Mission,
	          const FWorldBuilderStatement& Action, const FWorldBuilderShownAction& Shown);
	/**
	 * @brief Puts the icon of a unit or force on the minimap of this PC, or moves it. Show does not do this for marks that
	 * follow something: call it again and again with where that is.
	 * @param Trigger Place of the trigger in the list of the map; with the action it is the name of the mark.
	 * @param Action FWorldBuilderTrigger::GetActionNumber.
	 * @param Icon What it looks like.
	 * @param Place FWorldBuilderShownAction::Numbers; the icon goes away without them.
	 */
	void ShowMark(const UWorld& World, int32 Trigger, int32 Action, EWorldBuilderMarkIcon Icon, const TArray<int32>& Place);
	/** @return Whether the action still means something to a person who comes later, like a mark on the minimap. */
	bool GetStaysVisible(EWorldBuilderStatementKind Kind);
	/**
	 * @return A number for what an action that stays is about, like the title of an objective or the music: of those only the last
	 * one counts. INDEX_NONE for the others.
	 */
	int32 GetTopic(const FWorldBuilderStatement& Action);

	ERTSResourceType GetGameResource(EWorldBuilderTriggerResource Resource);
	int32 GetResource(const UObject& WorldContext, EWorldBuilderTriggerResource Resource, uint8 Player);
	/** @return Whether the buildings of a player need more energy than there is. */
	bool GetIsShortOfEnergy(const UObject& WorldContext, uint8 Player);
	/** @param Amount Below zero takes, down to an empty storage; what does not fit is lost. */
	void ChangeResource(const UObject& WorldContext, EWorldBuilderTriggerResource Resource, int32 Amount, uint8 Player);
	/** Lets a player see a whole region for a while. Call on the host; the second player gets it with the shared sight. */
	void RevealRegion(UWorld& World, const UWorldBuilderTerrain& Terrain, const FWorldBuilderPoint& Region, float Seconds,
	                  uint8 Player);
}
