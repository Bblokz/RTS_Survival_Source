// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Game/Net/Keyframes/RTSKeyframeSendDecision.h"

/**
 * @brief Pure. When a client asks the host for the whole squad roster again, and how often the host answers.
 * The roster reaches a client as reliable messages, so it only loses track when it cannot read one (a message
 * is taken over whole or not at all). It notices at once when a message is refused, and otherwise when
 * movement keeps arriving for squads or slots it does not hold: such a batch is not acknowledged, so without a
 * repair the host would send its soldiers again for the rest of the match. The same goes for movement that
 * keeps arriving ahead of the roster (FRTSNetRosterGeneration) with none in step: the two sides no longer count
 * the roster messages alike, and only the host's reset record, which carries its count, brings them together.
 * A stretch is measured in the host's resends: a soldier that stands is sent again only once per
 * FRTSKeyframeSendRules::MaxResendWaitSeconds, so nothing here may take a pause of that length for an end.
 */
struct FRTSNetRosterResyncRule
{
	// Movement for unknown slots must keep coming for this long before the client asks: a roster message that
	// is still under way explains a moment of it.
	static constexpr double UnknownSlotSeconds = 3.0;
	// Two batches with an unknown slot further apart than this are not one stretch. Longer than the host's
	// longest wait between two sends of a soldier that stands: its batches are the only ones there are then.
	static constexpr double UnknownSlotGapSeconds = FRTSKeyframeSendRules::MaxResendWaitSeconds + 1.0;
	static_assert(UnknownSlotGapSeconds > FRTSKeyframeSendRules::MaxResendWaitSeconds,
	              "a stretch of unknown slots must outlast the pause between two resends of a standing soldier");
	// The first soldier batch ahead of the roster must be this old before the client asks: a roster message
	// that is sent again after a lost packet explains a moment of it, and no soldier moves meanwhile.
	static constexpr double AheadOfRosterSeconds = 3.0;
	// And this many batches must have been ahead since: one alone may be a stray that was long under way.
	static constexpr int32 MinAheadOfRosterBatches = 2;
	// Entries for a soldier that is not hidden must have been passed over as "of an earlier roster" for this
	// long, in this many batches or more, before the client asks: one that was under way while the roster
	// changed explains a moment of it. Longer means the two sides count the roster messages differently in a
	// way the generation byte cannot show (this side ahead, or half a turn of the byte apart).
	static constexpr double PassedOverSeconds = 3.0;
	static constexpr int32 MinPassedOverBatches = 2;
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
		// Since when, and until when so far, every soldier batch that arrived was ahead of the roster.
		FUnknownStretch Ahead;
		// How many batches of that stretch.
		int32 NumAhead = 0;
		double LastRequestSeconds = 0.0;
		bool bIsAhead = false;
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

	/** @brief A soldier batch was built under a roster message the client has not counted yet. */
	static void NoteAheadOfRoster(FClientState& InOutState, const double NowSeconds)
	{
		// Only a batch in step ends the stretch, however far apart the batches ahead are: soldiers that stand
		// are sent seconds apart.
		if (not InOutState.bIsAhead)
		{
			InOutState.Ahead.FirstSeconds = NowSeconds;
			InOutState.NumAhead = 0;
		}
		InOutState.bIsAhead = true;
		InOutState.Ahead.LastSeconds = NowSeconds;
		++InOutState.NumAhead;
		const bool bLastsTooLong = InOutState.NumAhead >= MinAheadOfRosterBatches
			&& NowSeconds - InOutState.Ahead.FirstSeconds >= AheadOfRosterSeconds;
		InOutState.bWantsRoster = InOutState.bWantsRoster || bLastsTooLong;
	}

	/**
	 * @return Whether entries for one soldier that is not hidden were passed over for so long that the client
	 * asks for the roster.
	 * @param NumBatches Batches in a row whose entry for the soldier was passed over.
	 * @param FirstSeconds When the first of them arrived.
	 */
	static bool GetIsPassedOverTooLong(const int32 NumBatches, const double FirstSeconds, const double NowSeconds)
	{
		return NumBatches >= MinPassedOverBatches && NowSeconds - FirstSeconds >= PassedOverSeconds;
	}

	/**
	 * @return The same for a soldier that took no entry at all since its slot got it or it was shown again: one
	 * passed-over entry is enough then. The host takes a passed-over entry for delivered, so a soldier that
	 * stands is not sent a second one, and a frame, not a batch, must notice.
	 * @param FirstSeconds When its first passed-over entry arrived.
	 */
	static bool GetIsNeverTakenTooLong(const double FirstSeconds, const double NowSeconds)
	{
		return NowSeconds - FirstSeconds >= PassedOverSeconds;
	}

	/** @brief A soldier batch was not ahead of the roster: the two sides count alike, a message was only late. */
	static void NoteInStepWithRoster(FClientState& InOutState)
	{
		InOutState.bIsAhead = false;
		InOutState.NumAhead = 0;
	}

	/** @brief The host's reset record arrived: what was wrong is being repaired. */
	static void NoteReset(FClientState& InOutState)
	{
		InOutState.bWantsRoster = false;
		InOutState.bIsAhead = false;
		InOutState.NumAhead = 0;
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
