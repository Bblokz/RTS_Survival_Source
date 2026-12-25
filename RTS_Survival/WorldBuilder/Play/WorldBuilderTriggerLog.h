// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderTrigger.h"

struct FWorldBuilderDocument;
struct FWorldBuilderMission;

enum class EWorldBuilderTriggerLogKind : uint8
{
	Ran,
	// Its event came, but a condition was false.
	Held,
	// These three are about the objective that the trigger decides.
	Started,
	Completed,
	Failed,
	// An action did not run, because the match did not know a value that it needs.
	Skipped
};

struct FWorldBuilderTriggerLogLine
{
	EWorldBuilderTriggerLogKind Kind = EWorldBuilderTriggerLogKind::Ran;
	// Place in the list of triggers.
	int32 Trigger = INDEX_NONE;
	// Of Held: place of the first condition that was false. Of Ran: place of the event that set it off, or INDEX_NONE. Of
	// Skipped: FWorldBuilderTrigger::GetActionNumber.
	int32 Statement = INDEX_NONE;
	// Time of the match, without the intro and pauses.
	float Seconds = 0.f;
	// When the same happened again soon after.
	int32 Times = 1;
	float LastSeconds = 0.f;
};

/**
 * @brief What the triggers did in one match that was started from the builder. Every match reads its map from the file, where
 * forces and points get other keys; so the log knows triggers and conditions by their place, and has those of the builder itself.
 */
class FWorldBuilderTriggerLog
{
public:
	static constexpr int32 MaxLines = 200;
	// So many lines back the same thing only counts up, so that triggers that run by turns do not fill the log.
	static constexpr int32 RepeatLines = 12;

	/** @param FirstTrigger Place of a trigger that runs at the start of the match, or INDEX_NONE. */
	FWorldBuilderTriggerLog(const TSharedRef<FWorldBuilderDocument>& Map, int32 FirstTrigger);
	/** @return The same plan without lines, for the next match. */
	FWorldBuilderTriggerLog MakeEmpty() const;

	/** @return Whether this is news; false when it only happened again. */
	bool Add(EWorldBuilderTriggerLogKind Kind, int32 Trigger, float Seconds, int32 Statement = INDEX_NONE);

	const TArray<FWorldBuilderTriggerLogLine>& GetLines() const { return M_Lines; }
	/** @return How many of the oldest lines had no room. */
	int32 GetDropped() const { return M_Dropped; }
	/** @return The trigger as it was when the match started, or null. */
	const FWorldBuilderTrigger* FindTrigger(const FWorldBuilderTriggerLogLine& Line) const;
	/** @return The condition that was false, or null for a line about something else. */
	const FWorldBuilderStatement* FindCondition(const FWorldBuilderTriggerLogLine& Line) const;
	/** @return The event that set the trigger off, or null for another line and when another trigger ran it. */
	const FWorldBuilderStatement* FindEvent(const FWorldBuilderTriggerLogLine& Line) const;
	/** @return The action that was skipped, or null for a line about something else. */
	const FWorldBuilderStatement* FindAction(const FWorldBuilderTriggerLogLine& Line) const;
	/** Remembers which triggers were deleted: a new one can get the number of such a trigger. Call it after every change of the map. */
	void Follow(const FWorldBuilderMission& Mission);
	/** @return The trigger of the map that the line is about, also when it was changed since, or null when it is gone. */
	const FWorldBuilderTrigger* FindPresent(const FWorldBuilderMission& Mission, const FWorldBuilderTriggerLogLine& Line) const;
	int32 GetFirstTrigger() const { return M_FirstTrigger; }
	const FGuid& GetMapId() const { return M_MapId; }
	/** @return Whether the match played this very map; one that was loaded again has other keys. */
	bool GetIsOf(const FWorldBuilderDocument& Map) const;

private:
	/** @return The line that says the same already, or null when there is none or when it is too long ago. */
	FWorldBuilderTriggerLogLine* FindSame(EWorldBuilderTriggerLogKind Kind, int32 Trigger, int32 Statement);

	TArray<FWorldBuilderTriggerLogLine> M_Lines;
	int32 M_Dropped = 0;
	TArray<FWorldBuilderTrigger> M_Triggers;
	// Ids of those that were missing on the map at some time after the match.
	TSet<int32> M_Deleted;
	TWeakPtr<FWorldBuilderDocument> M_Map;
	FGuid M_MapId;
	int32 M_FirstTrigger = INDEX_NONE;
};

/**
 * @brief The way of "Save and play the map" from the builder to the match and back. The lobby can be closed or start another
 * map, and the faction selection comes before the match, so the plan waits here until the match of that map begins.
 */
class FWorldBuilderTestMatch
{
public:
	/** The player opens the lobby for this map. @param FirstTrigger Id of a trigger that runs at the start, or INDEX_NONE. */
	void Plan(const TSharedRef<FWorldBuilderDocument>& Map, int32 FirstTrigger);
	/** The match of a map begins. @return Its log, or null for a normal match, which must not notice any of this. */
	TSharedPtr<FWorldBuilderTriggerLog> Begin(const FGuid& MapId);
	/**
	 * @brief A level has opened. The plan ends unless that is the way to the match or the match itself, which can be restarted.
	 * @param bIsOnTheWay The level is the faction selection.
	 */
	void HandleLevelOpened(bool bIsOnTheWay);

	/** @return What happened in the newest match that was started from the builder, or null. */
	const TSharedPtr<FWorldBuilderTriggerLog>& GetNewest() const { return M_Newest; }
	/** @return Once true after each match. */
	bool TakeIsUnseen();

private:
	TSharedPtr<FWorldBuilderTriggerLog> M_Next;
	TSharedPtr<FWorldBuilderTriggerLog> M_Newest;
	bool bM_HasBegun = false;
	bool bM_IsUnseen = false;
};
