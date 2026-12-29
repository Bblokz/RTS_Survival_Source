// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Math/RandomStream.h"

struct FVelbertCue;

/** What became of a message. */
enum class EVelbertCueAnswer : uint8
{
	Queued,
	NoRow,
	// Once per match, or too short a time ago.
	AlreadySaid,
	// Only for a silence, and there is none.
	LeftOut
};

/** Who speaks at the moment. */
enum class EVelbertSpeaker : uint8
{
	Nobody,
	// A line this queue started; only that one may be cut off.
	Mission,
	Other
};

/** One line to play. */
struct FVelbertCuePick
{
	FName Group;
	int32 Variant = 0;
};

/**
 * @brief The order of the messages: 1 cuts in, 2 goes to the front, 3 to the back, 4 only fills a silence. Ask Take in
 * every step and play what it returns. It needs no world and no sound.
 */
class RTS_SURVIVAL_API FVelbertCueQueue
{
public:
	using FCues = TMap<FName, FVelbertCue>;

	/** @param Seed Picks the variants of the messages that choose at random. */
	void Start(int32 Seed) { M_Random.Initialize(Seed); }

	/**
	 * @param Now World seconds; lateness and pauses are about what the player hears, not about the mission clock.
	 * @param Number Which variant a message by number takes, from 0; others ignore it.
	 */
	EVelbertCueAnswer Add(const FCues& Cues, FName Group, double Now, EVelbertSpeaker Speaker, int32 Number = INDEX_NONE);

	/** @brief The answer to a line that starts now: it comes directly behind it and may come later than others. */
	EVelbertCueAnswer AddFollowUp(const FCues& Cues, FName Group, double Now);

	/** @brief Drops the lines that are no longer true. They count as never said. */
	void DropUnless(TFunctionRef<bool(FName)> GetIsStillTrue);

	/**
	 * @param bIsHeld Nothing starts during a film. Urgent lines and answers do not grow older meanwhile.
	 * @return The line to start now; it replaces the mission's own line when one is playing.
	 */
	TOptional<FVelbertCuePick> Take(double Now, EVelbertSpeaker Speaker, bool bIsHeld);

	/** @brief Drops everything that waits; it counts as never said. */
	void Clear();

private:
	struct FWaiting
	{
		FVelbertCuePick Pick;
		int32 Priority = 0;
		double At = 0.0;
		bool bIsFollowUp = false;
		// Put back when the line is dropped: nobody heard it.
		TOptional<double> SaidBefore;

		bool GetMayWaitLonger() const;
	};

	bool GetMaySay(const FVelbertCue& Cue, FName Group, double Now) const;
	int32 PickVariant(const FVelbertCue& Cue, FName Group, int32 Number);
	void Insert(const FVelbertCue& Cue, const FVelbertCuePick& Pick, double Now, bool bIsFollowUp);
	void DropLate(double Now);
	void Drop(int32 Index);
	/** @brief The seconds of a film do not count for lines that may wait longer. */
	void HoldAge(double Now);

	// Sorted by priority, equal ones in the order in which they came; a follow-up lies before its equals.
	TArray<FWaiting> M_Waiting;
	TMap<FName, double> M_SaidAt;
	TMap<FName, int32> M_Turns;
	FRandomStream M_Random;
	// Of the line this queue gave out last.
	int32 M_PlayingPriority = 0;
	double M_LastTake = 0.0;
};
