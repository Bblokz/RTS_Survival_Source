// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * @brief Pure. When a client asks the host for the whole squad roster again, and how often the host answers.
 * The roster reaches a client as reliable messages, so it only loses track when it cannot read one (a message
 * is taken over whole or not at all). It notices at once when a message is refused, and otherwise when
 * movement keeps arriving for squads or slots it does not hold: such a batch is not acknowledged, so without a
 * repair the host would send its soldiers again for the rest of the match.
 */
struct FRTSNetRosterResyncRule
{
	// Movement for unknown slots must keep coming for this long before the client asks: a roster message that
	// is still under way explains a moment of it.
	static constexpr double UnknownSlotSeconds = 3.0;
	// Two batches with an unknown slot further apart than this are not one stretch.
	static constexpr double UnknownSlotGapSeconds = 1.0;
	// The client asks at most this often; an answer takes a round trip and a few frames.
	static constexpr double MinRequestIntervalSeconds = 5.0;
	// The host answers one client at most this often, whatever it is sent.
	static constexpr double MinAnswerIntervalSeconds = 4.0;

	/** One squad whose movement arrives for slots the client does not hold: since when, and until when so far. */
	struct FUnknownStretch
	{
		double FirstSeconds = 0.0;
		double LastSeconds = 0.0;
	};

	/** What the client remembers between two frames. */
	struct FClientState
	{
		// By squad id: movement for one squad that ends and movement for another that begins are not one stretch.
		TMap<uint32, FUnknownStretch> UnknownOfSquad;
		double LastRequestSeconds = 0.0;
		bool bHasRequested = false;
		bool bWantsRoster = false;
	};

	/** @brief A roster message could not be read. */
	static void NoteRefusedMessage(FClientState& InOutState)
	{
		InOutState.bWantsRoster = true;
	}

	/** @brief A movement batch named a slot of this squad that the client does not hold. */
	static void NoteUnknownSlot(FClientState& InOutState, const uint32 SquadId, const double NowSeconds)
	{
		// Stretches of other squads that ended are of no use any more.
		for (auto Iterator = InOutState.UnknownOfSquad.CreateIterator(); Iterator; ++Iterator)
		{
			if (NowSeconds - Iterator.Value().LastSeconds > UnknownSlotGapSeconds)
			{
				Iterator.RemoveCurrent();
			}
		}
		FUnknownStretch* Stretch = InOutState.UnknownOfSquad.Find(SquadId);
		if (Stretch == nullptr)
		{
			Stretch = &InOutState.UnknownOfSquad.Add(SquadId);
			Stretch->FirstSeconds = NowSeconds;
		}
		Stretch->LastSeconds = NowSeconds;
		InOutState.bWantsRoster = InOutState.bWantsRoster || NowSeconds - Stretch->FirstSeconds >= UnknownSlotSeconds;
	}

	/** @brief The host's reset record arrived: what was wrong is being repaired. */
	static void NoteReset(FClientState& InOutState)
	{
		InOutState.bWantsRoster = false;
		InOutState.UnknownOfSquad.Reset();
	}

	/** @return Whether the client sends a request now; counted as sent then. */
	static bool TryTakeRequest(FClientState& InOutState, const double NowSeconds)
	{
		const bool bIsDue = InOutState.bWantsRoster
			&& (not InOutState.bHasRequested || NowSeconds - InOutState.LastRequestSeconds >= MinRequestIntervalSeconds);
		if (not bIsDue)
		{
			return false;
		}
		InOutState.bHasRequested = true;
		InOutState.LastRequestSeconds = NowSeconds;
		return true;
	}

	/** @return Whether the host answers a request that arrives now. */
	static bool GetIsAnswerDue(const bool bHasAnswered, const double SecondsSinceLastAnswer)
	{
		return not bHasAnswered || SecondsSinceLastAnswer >= MinAnswerIntervalSeconds;
	}
};
