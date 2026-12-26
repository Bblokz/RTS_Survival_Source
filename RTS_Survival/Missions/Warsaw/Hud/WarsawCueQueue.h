// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Math/RandomStream.h"
#include "RTS_Survival/Missions/Warsaw/Rules/WarsawTypes.h"

struct FWarsawCue;
struct FWarsawSaying;

/** What became of a message. */
enum class EWarsawCueAnswer : uint8
{
	Queued,
	NoRow,
	// Once per match, or too short a time ago.
	AlreadySaid,
	// Only for a silence, and there is none.
	LeftOut
};

/** Who speaks at the moment. */
enum class EWarsawSpeaker : uint8
{
	Nobody,
	// A line this queue started; only that one may be cut off.
	Mission,
	Other
};

/** One line to play. */
struct FWarsawCuePick
{
	FName Group;
	int32 Variant = 0;
};

/**
 * @brief The order of the messages, by the play rules of WarsawVoiceLines.md: 1 cuts in, 2 goes to the front, 3 to the
 * back, 4 only fills a silence. Ask Take in every step and play what it returns. It needs no world and no sound.
 */
class RTS_SURVIVAL_API FWarsawCueQueue
{
public:
	using FCues = TMap<FName, FWarsawCue>;

	/** @param Seed Picks the variants of the messages that choose at random. */
	void Start(int32 Seed) { M_Random.Initialize(Seed); }

	/** @param Now World seconds; lateness and pauses are about what the player hears, not about the mission clock. */
	EWarsawCueAnswer Add(const FCues& Cues, const FWarsawSaying& Saying, double Now, EWarsawSpeaker Speaker);

	/** @brief The answer to a line that starts now: it comes directly behind it and is never late. */
	EWarsawCueAnswer AddFollowUp(const FCues& Cues, FName Group, double Now);

	/**
	 * @param bIsHeld Nothing starts during a film.
	 * @return The line to start now; it replaces the mission's own line when one is playing.
	 */
	TOptional<FWarsawCuePick> Take(double Now, EWarsawSpeaker Speaker, bool bIsHeld);

	/** @brief A fallen pocket says nothing more; its waiting messages go, except the one about the fall. */
	void DropPocket(EWarsawPocket Pocket);

	void Clear() { M_Waiting.Reset(); }

private:
	struct FWaiting
	{
		FWarsawCuePick Pick;
		int32 Priority = 0;
		double At = 0.0;
		bool bIsFollowUp = false;
		// Put back when the line comes too late: nobody heard it.
		TOptional<double> SaidBefore;
	};

	bool GetMaySay(const FWarsawCue& Cue, FName Group, double Now) const;
	int32 PickVariant(const FWarsawCue& Cue, const FWarsawSaying& Saying);
	void Insert(const FWarsawCue& Cue, const FWarsawSaying& Saying, double Now, bool bIsFollowUp);
	void DropLate(double Now);

	// Sorted by priority, equal ones in the order in which they came; a follow-up lies before its equals.
	TArray<FWaiting> M_Waiting;
	TMap<FName, double> M_SaidAt;
	TMap<FName, int32> M_Turns;
	FRandomStream M_Random;
	// Of the line this queue gave out last.
	int32 M_PlayingPriority = 0;
};
