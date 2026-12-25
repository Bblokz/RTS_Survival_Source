// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "WorldBuilderStatement.h"

struct FWorldBuilderGroup;
struct FWorldBuilderMission;

/** Limits of the triggers on a map; larger lists in a file are refused. */
namespace WorldBuilderTriggerLimits
{
	// Whatever looks at all of them must not look at all of them again for each: FWorldBuilderTriggerIndex helps with that.
	inline constexpr int32 MaxTriggers = 2048;
	// Games from before that refuse a map with more, also one with more variables.
	inline constexpr int32 MaxTriggersBefore = 30;
	inline constexpr int32 MaxFolders = 128;
	inline constexpr int32 MaxFoldersBefore = 12;
	inline constexpr int32 MaxEvents = 8;
	inline constexpr int32 MaxConditions = 10;
	// With the conditions and marks of each If/Then/Else.
	inline constexpr int32 MaxActions = 60;
	inline constexpr int32 MaxNameLength = 40;
	inline constexpr int32 MaxCommentLength = 200;
	inline constexpr int32 MaxMessageLength = 240;
	inline constexpr int32 MaxResource = 2000;
	inline constexpr int32 MaxCreatedUnits = 10;
	// What a condition can ask about a whole side: as many as WorldBuilderUnitLimit lets in.
	inline constexpr int32 MaxSideUnits = 300;
	// Of what the difficulty gives; the game itself takes nothing below a tenth.
	inline constexpr int32 MinIncomePercent = 10;
	inline constexpr int32 MaxIncomePercent = 300;
	// Ids of triggers and folders; the smallest free one is used, so they never come near this.
	inline constexpr int32 MaxId = 100000;
	inline constexpr float RevealSeconds = 60.f;
	// The players cannot do anything meanwhile.
	inline constexpr float MaxHoldSeconds = 60.f;
	// The end screen has room for two lines.
	inline constexpr int32 MaxEndTextLength = 120;
	inline constexpr int32 MaxGivenStrikes = 9;
	// Of a unit; one with fewer ranks gets its highest.
	inline constexpr int32 MaxRank = 6;
	// Of a change of the light. Longer than this nobody sees it move, and it costs a little all the time.
	inline constexpr float MaxLightSeconds = 600.f;
	// Longer than the time between two looks at the triggers, so none runs twice in one look.
	inline constexpr float MinPauseSeconds = 1.f;
	inline constexpr int32 NoMaxRuns = 0;
	inline constexpr int32 MostMaxRuns = 9999;
	// 99:59, the longest time that two boxes of two digits can hold.
	inline constexpr float MaxSeconds = 5999.f;
	inline constexpr float MaxMinutes = MaxSeconds / 60.f;
	inline constexpr float MaxPauseSeconds = MaxSeconds;
}

/** A folder in the list of triggers. The match does not know about it. */
struct FWorldBuilderTriggerFolder
{
	int32 Id = INDEX_NONE;
	FString Name;

	bool operator==(const FWorldBuilderTriggerFolder& Other) const;
};

/** Where in a trigger a list of statements stands. Only the trigger of an objective has more than the first part. */
enum class EWorldBuilderTriggerPart : uint8
{
	// Trigger of an objective: when the objective starts, and what follows from that.
	Main,
	// When the objective is completed, and what follows from that.
	Complete,
	// When it fails, and what follows from that.
	Fail,
	// Keep last: the number of parts.
	Count
};

/** How the trigger of an objective completes it or lets it fail: looked at again and again while the objective is open. */
struct FWorldBuilderTriggerBranch
{
	// Off: one true condition is enough.
	bool bNeedsAllConditions = true;
	TArray<FWorldBuilderStatement> Conditions;
	TArray<FWorldBuilderStatement> Actions;

	bool GetIsEmpty() const { return Conditions.IsEmpty() && Actions.IsEmpty(); }

	bool operator==(const FWorldBuilderTriggerBranch& Other) const = default;
};

/** One of the lists of statements in a trigger. */
struct FWorldBuilderStatementList
{
	EWorldBuilderTriggerPart Part = EWorldBuilderTriggerPart::Main;
	EWorldBuilderStatementRole Role = EWorldBuilderStatementRole::Event;
};

/**
 * @brief Something that can happen in a match, and what follows from it: when one of the events happens and the
 * conditions are true, the actions run one after the other. The trigger of an objective decides that objective instead:
 * it has no events, and the match starts the objective as soon as the conditions are true (WorldBuilderObjectiveTriggers).
 */
struct FWorldBuilderTrigger
{
	// Unique among the triggers of the map; statements name the trigger by it.
	int32 Id = INDEX_NONE;
	FString Name;
	FString Comment;
	// FWorldBuilderTriggerFolder::Id, or INDEX_NONE for the top of the list.
	int32 FolderId = INDEX_NONE;
	// Off: the match and the map check leave the trigger out.
	bool bIsEnabled = true;
	// Off: it waits until another trigger turns it on.
	bool bIsInitiallyOn = true;
	// How often it runs in a match at most, or WorldBuilderTriggerLimits::NoMaxRuns.
	int32 MaxRuns = 1;
	// From one start to the next, for one that runs more than once.
	float PauseSeconds = 10.f;
	// Off: one true condition is enough.
	bool bNeedsAllConditions = true;
	TArray<FWorldBuilderStatement> Events;
	TArray<FWorldBuilderStatement> Conditions;
	TArray<FWorldBuilderStatement> Actions;

	// Never changes: such a trigger decides an objective.
	bool bIsForObjective = false;
	// That objective: a place in the list of objectives. No two triggers have the same.
	int32 Objective = INDEX_NONE;
	FWorldBuilderTriggerBranch Complete;
	FWorldBuilderTriggerBranch Fail;

	/** @return Every list that a trigger can have, in the order in which they are read. */
	static TConstArrayView<FWorldBuilderStatementList> GetLists();
	TArray<FWorldBuilderStatement>& GetStatements(EWorldBuilderStatementRole Role,
	                                              EWorldBuilderTriggerPart Part = EWorldBuilderTriggerPart::Main);
	const TArray<FWorldBuilderStatement>& GetStatements(EWorldBuilderStatementRole Role,
	                                                    EWorldBuilderTriggerPart Part = EWorldBuilderTriggerPart::Main) const;
	bool GetNeedsAll(EWorldBuilderTriggerPart Part) const;
	void SetNeedsAll(EWorldBuilderTriggerPart Part, bool bNeedsAll);
	void ForEachStatement(TFunctionRef<void(FWorldBuilderStatement&)> Visitor);
	/** @return Whether an action of this kind that the match looks at names the key, in any part; false for a trigger that is off. */
	bool GetHasAction(EWorldBuilderStatementKind Kind, EWorldBuilderField Field, int32 Key) const;
	bool GetHasActionIn(EWorldBuilderTriggerPart Part, EWorldBuilderStatementKind Kind, EWorldBuilderField Field, int32 Key) const;
	/** @return One number for an action of any part; in the first part it is its place in the list. */
	static int32 GetActionNumber(EWorldBuilderTriggerPart Part, int32 Index);
	/** @return The action with that number, or null: numbers also come over the net. */
	const FWorldBuilderStatement* FindAction(int32 Number) const;
	/** @return Whether any statement names this point, force, building, objective, trigger or variable. */
	bool GetNames(EWorldBuilderField Field, int32 Key) const;

	/** @return Whether it can run more than once in a match. */
	bool GetCanRunAgain() const { return MaxRuns != 1; }
	/** @return Whether it does not run any more after this many runs. */
	bool GetIsThrough(const int32 Runs) const { return MaxRuns > 0 && Runs >= MaxRuns; }

	bool operator==(const FWorldBuilderTrigger& Other) const;

	static int32 GetLimit(EWorldBuilderStatementRole Role);
};

/** What the triggers of a map mean for its forces and objectives. */
namespace WorldBuilderTriggers
{
	/** @return Whether a trigger sends this force, so it does not come by itself. */
	bool GetIsForceHeld(const FWorldBuilderMission& Mission, int32 GroupKey);
	/** @return Whether the force is on the map when the match begins. */
	bool GetStandsAtStart(const FWorldBuilderMission& Mission, const FWorldBuilderGroup& Group);
	/** @return Whether a trigger starts this objective, so it waits for that. */
	bool GetIsObjectiveHeld(const FWorldBuilderMission& Mission, int32 Objective);
	/**
	 * @brief Works out which triggers can happen at all: one can wait for an objective that only another one starts.
	 * @return For every trigger of the map whether it can happen, in the same order. Behind those come the Complete parts of
	 * all triggers, and then the Fail parts: GetIsPartPossible.
	 */
	TArray<bool> ListPossible(const FWorldBuilderMission& Mission);
	/** @param Trigger Place of the trigger in the list. @return Whether the actions of a part can run. */
	bool GetIsPartPossible(const FWorldBuilderMission& Mission, const TArray<bool>& Possible, int32 Trigger, EWorldBuilderTriggerPart Part);
	/** @return Whether an objective starts at once or by a trigger that can happen. */
	bool GetCanObjectiveStart(const FWorldBuilderMission& Mission, const TArray<bool>& Possible, int32 Objective);

	const FWorldBuilderTrigger* Find(const FWorldBuilderMission& Mission, int32 Id);
	/** @return The smallest number that no trigger has as its id. */
	int32 GetFreeId(const FWorldBuilderMission& Mission);
	int32 GetFreeFolderId(const FWorldBuilderMission& Mission);

	/** Calls the visitor for every field of every trigger that names something of the map, and for the objective it decides. */
	void ForEachKey(FWorldBuilderMission& Mission, TFunctionRef<void(EWorldBuilderField Field, int32& Key)> Visitor);
	/** Keeps the triggers on their objectives when one of those is taken out of the list. */
	void ForgetObjective(FWorldBuilderMission& Mission, int32 Objective);
	/** Empties what names a point, trigger, folder, objective or variable that is not on the map. */
	void ForgetMissing(FWorldBuilderMission& Mission);
	/** @return Whether the triggers have anything that games from before the variables and the If/Then/Else cannot play. */
	bool GetNeedsNewGame(const FWorldBuilderMission& Mission);
	/** @return Whether a trigger uses what came after that: how the map looks and sounds, care for units, supplies. */
	bool GetNeedsNewestGame(const FWorldBuilderMission& Mission);
	/** @return Whether it uses what came with version 7 of the file: films, gifts, capture points, new strikes and flights. */
	bool GetNeedsFilmGame(const FWorldBuilderMission& Mission);
	/** @return Whether it has more triggers, folders or variables than version 7 of the file could hold. */
	bool GetNeedsLongListGame(const FWorldBuilderMission& Mission);
	/** @return Whether an action finds its place in another way than by a point, which came with version 10 of the file. */
	bool GetNeedsPlaceGame(const FWorldBuilderMission& Mission);
	/**
	 * @return Whether they have what came with version 11 of the file: more values of events, what an action takes instead of one,
	 * variables that are no numbers, or a maximum number of runs.
	 */
	bool GetNeedsValueGame(const FWorldBuilderMission& Mission);
	/** @return About how much memory the triggers take. */
	int64 GetMemoryBytes(const FWorldBuilderMission& Mission);
}
