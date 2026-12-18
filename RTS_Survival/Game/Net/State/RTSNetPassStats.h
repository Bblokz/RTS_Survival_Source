// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Algo/Sort.h"

/**
 * @brief Pure. How long entries waited for room in the send budget, kept per stretch of WindowSeconds so that a
 * reader sees what the last stretch was like and not an average over the whole match. One per class of unit
 * (watched, unseen) and sender.
 * A wait is the time between the pass that first found a unit owed an entry and the pass that sent it; zero for
 * an entry that went out in the pass it became due in.
 * Reads no clock: every time is passed in.
 */
struct FRTSNetWaitWindow
{
	static constexpr double WindowSeconds = 1.0;

	/** What one stretch held. */
	struct FStretch
	{
		// Entries sent in the stretch and the sum and the longest of their waits.
		int32 NumSent = 0;
		double WaitSumSeconds = 0.0;
		double MaxWaitSeconds = 0.0;
		// The shortest wait among the entries sent in passes that could not carry everything: with an even
		// stretch of the send intervals it lies close to the longest.
		double MinWaitWhenShortSeconds = 0.0;
		int32 NumSentWhenShort = 0;
		// The longest time an entry had been owed at the end of a pass without having been sent.
		double MaxUnsentSeconds = 0.0;
		// Entries left unsent, summed over the passes of the stretch.
		int64 NumLeftUnsent = 0;
		// Passes that sent entries of this class and left others of it, and the most by which an entry left
		// had waited longer than one that was sent in the same pass: see NotePassOrder.
		int32 NumPassesWithSentAndLeft = 0;
		double MaxSentAheadSeconds = 0.0;
	};

	/** @brief Closes the running stretch when it is over. Call once per pass, before the notes of the pass. */
	void BeginPass(const double NowSeconds)
	{
		if (not bM_HasStarted)
		{
			bM_HasStarted = true;
			M_StretchStartSeconds = NowSeconds;
			return;
		}
		// Also when the clock went back: a stretch must never stay open for good.
		const double Elapsed = NowSeconds - M_StretchStartSeconds;
		if (Elapsed >= 0.0 && Elapsed < WindowSeconds)
		{
			return;
		}
		M_Last = M_Running;
		M_Running = FStretch();
		M_StretchStartSeconds = NowSeconds;
		++M_NumStretchesClosed;
	}

	/** @param bWasShort Whether the pass could not carry every entry that was owed. */
	void NoteSent(const double WaitSeconds, const bool bWasShort)
	{
		const double Wait = FMath::Max(WaitSeconds, 0.0);
		++M_Running.NumSent;
		M_Running.WaitSumSeconds += Wait;
		M_Running.MaxWaitSeconds = FMath::Max(M_Running.MaxWaitSeconds, Wait);
		M_LongestWaitSeconds = FMath::Max(M_LongestWaitSeconds, Wait);
		if (not bWasShort)
		{
			return;
		}
		M_Running.MinWaitWhenShortSeconds = M_Running.NumSentWhenShort == 0
			                                    ? Wait
			                                    : FMath::Min(M_Running.MinWaitWhenShortSeconds, Wait);
		++M_Running.NumSentWhenShort;
	}

	/** @brief An entry that was owed at the end of a pass and not sent. */
	void NoteUnsent(const double OwedForSeconds)
	{
		const double Owed = FMath::Max(OwedForSeconds, 0.0);
		M_Running.MaxUnsentSeconds = FMath::Max(M_Running.MaxUnsentSeconds, Owed);
		M_LongestUnsentSeconds = FMath::Max(M_LongestUnsentSeconds, Owed);
		++M_Running.NumLeftUnsent;
	}

	/**
	 * @brief One pass that sent entries of this class and left others of it behind: the measure of oldest
	 * first. Within one sender no entry sent waited less long than one left (zero ahead); two senders on one
	 * line may be ahead of each other by FRTSNetMoveScheduleRule::MaxJumpAheadSeconds. A pass that sent
	 * entries which never waited is in order as long as it left none of the class behind, so it is not noted.
	 * @param YoungestSentWaitSeconds The shortest wait among the entries of the class the pass sent.
	 * @param OldestLeftWaitSeconds The longest wait among the entries of the class the pass left.
	 */
	void NotePassOrder(const double YoungestSentWaitSeconds, const double OldestLeftWaitSeconds)
	{
		const double Ahead = FMath::Max(OldestLeftWaitSeconds - YoungestSentWaitSeconds, 0.0);
		++M_Running.NumPassesWithSentAndLeft;
		M_Running.MaxSentAheadSeconds = FMath::Max(M_Running.MaxSentAheadSeconds, Ahead);
		++M_NumPassesWithSentAndLeft;
		M_LongestSentAheadSeconds = FMath::Max(M_LongestSentAheadSeconds, Ahead);
	}

	/** @return Since the start: the passes noted by NotePassOrder and the most an entry was sent ahead in one. */
	int64 GetNumPassesWithSentAndLeft() const { return M_NumPassesWithSentAndLeft; }
	double GetLongestSentAheadSeconds() const { return M_LongestSentAheadSeconds; }

	/** @return The last stretch that is over; empty before the first one ended. */
	const FStretch& GetLast() const { return M_Last; }
	/** @return How many stretches are over: a reader that saw this number before has seen the last stretch. */
	int64 GetNumStretchesClosed() const { return M_NumStretchesClosed; }
	/** @return The longest wait of an entry that was sent, and the longest an entry was ever owed unsent, since the start. */
	double GetLongestWaitSeconds() const { return M_LongestWaitSeconds; }
	double GetLongestUnsentSeconds() const { return M_LongestUnsentSeconds; }

private:
	FStretch M_Running;
	FStretch M_Last;
	double M_StretchStartSeconds = 0.0;
	double M_LongestWaitSeconds = 0.0;
	double M_LongestUnsentSeconds = 0.0;
	double M_LongestSentAheadSeconds = 0.0;
	int64 M_NumPassesWithSentAndLeft = 0;
	int64 M_NumStretchesClosed = 0;
	bool bM_HasStarted = false;
};

/**
 * @brief Pure. What a piece of work cost per frame, kept per stretch of WindowSeconds: how often it ran, the mean,
 * the 95th percentile and the longest. Holds the samples of the running stretch inline (up to MaxSamples; a
 * stretch with more frames keeps every sample for the mean and the longest and the first MaxSamples for the
 * percentile) and never allocates.
 * Reads no clock: the time and the cost are passed in.
 */
struct FRTSNetCostWindow
{
	static constexpr double WindowSeconds = 1.0;
	static constexpr int32 MaxSamples = 256;

	struct FStretch
	{
		int32 NumSamples = 0;
		double MeanSeconds = 0.0;
		double Percentile95Seconds = 0.0;
		double MaxSeconds = 0.0;
	};

	/** @param CostSeconds What the work cost in the frame that ends at NowSeconds; negative counts as zero. */
	void Add(const double NowSeconds, const double CostSeconds)
	{
		if (not bM_HasStarted)
		{
			bM_HasStarted = true;
			M_StretchStartSeconds = NowSeconds;
		}
		const double Elapsed = NowSeconds - M_StretchStartSeconds;
		if (Elapsed < 0.0 || Elapsed >= WindowSeconds)
		{
			CloseStretch();
			M_StretchStartSeconds = NowSeconds;
		}
		const double Cost = FMath::Max(CostSeconds, 0.0);
		if (M_NumRunning < MaxSamples)
		{
			M_Samples[M_NumRunning] = static_cast<float>(Cost);
		}
		++M_NumRunning;
		M_RunningSumSeconds += Cost;
		M_RunningMaxSeconds = FMath::Max(M_RunningMaxSeconds, Cost);
		M_TotalSeconds += Cost;
		++M_NumTotal;
		M_LongestSeconds = FMath::Max(M_LongestSeconds, Cost);
	}

	/** @return The last stretch that is over; empty before the first one ended. */
	const FStretch& GetLast() const { return M_Last; }
	int64 GetNumStretchesClosed() const { return M_NumStretchesClosed; }
	/** @return Sum, count and longest of every sample since the start. */
	double GetTotalSeconds() const { return M_TotalSeconds; }
	int64 GetNumTotal() const { return M_NumTotal; }
	double GetLongestSeconds() const { return M_LongestSeconds; }

private:
	void CloseStretch()
	{
		M_Last = FStretch();
		M_Last.NumSamples = M_NumRunning;
		M_Last.MaxSeconds = M_RunningMaxSeconds;
		M_Last.MeanSeconds = M_NumRunning > 0 ? M_RunningSumSeconds / M_NumRunning : 0.0;
		const int32 NumHeld = FMath::Min(M_NumRunning, MaxSamples);
		if (NumHeld > 0)
		{
			// Once per stretch: sorting 256 floats costs less than one frame's work that is measured here.
			Algo::Sort(MakeArrayView(M_Samples, NumHeld));
			// The sample below which 95% of the stretch lies: the last one of a stretch of fewer than 20.
			const int32 Index = FMath::Clamp(FMath::CeilToInt32(0.95 * NumHeld) - 1, 0, NumHeld - 1);
			M_Last.Percentile95Seconds = static_cast<double>(M_Samples[Index]);
		}
		M_NumRunning = 0;
		M_RunningSumSeconds = 0.0;
		M_RunningMaxSeconds = 0.0;
		++M_NumStretchesClosed;
	}

	float M_Samples[MaxSamples] = {};
	FStretch M_Last;
	double M_StretchStartSeconds = 0.0;
	double M_RunningSumSeconds = 0.0;
	double M_RunningMaxSeconds = 0.0;
	double M_TotalSeconds = 0.0;
	double M_LongestSeconds = 0.0;
	int64 M_NumTotal = 0;
	int64 M_NumStretchesClosed = 0;
	int32 M_NumRunning = 0;
	bool bM_HasStarted = false;
};

/**
 * @brief The host's cost of the state stream per frame, in the parts it is made of. Wall time of the game thread
 * inside ARTSNetStateChannel::Tick; what the engine spends afterwards to put the batches into packets is not in it.
 */
struct FRTSNetHostCost
{
	// The whole host tick of the channel.
	FRTSNetCostWindow Tick;
	// Reading every vehicle and aircraft pawn into its sender (FRTSNetHostUnits::ReadInto).
	FRTSNetCostWindow ReadUnits;
	// Bringing the roster up to date and reading every soldier into its sender (FRTSNetHostSquads::Update).
	FRTSNetCostWindow ReadSquads;
	// Deciding every unit that is due, ordering and sending the batches (both senders).
	FRTSNetCostWindow SendPasses;
	FRTSNetCostWindow Events;
};
