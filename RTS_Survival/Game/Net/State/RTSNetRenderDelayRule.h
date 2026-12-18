// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * @brief Pure. Client side: how far behind the host's clock the client should draw, from how late the host's
 * batches arrive. The host clock estimate follows the fastest packet of the last seconds; a batch that took
 * longer than that one is late by the difference. A batch that is later than the client draws behind tells of a
 * change of course after the client drew past its start, and every unit in it is drawn with a correction.
 * So the client draws behind by what covers nearly all batches of the last seconds plus a margin, and never by
 * less than the delay of a clean line: on a line without jitter the answer is that delay and nothing changes.
 * The answer only says what is wanted: FRTSHostClockEstimate::SetInterpolationDelay moves the delay in use
 * there gradually, so the picture slows down or speeds up by a tenth while it changes and never jumps.
 * Reads no clock: every time is passed in. Never allocates.
 */
struct FRTSNetRenderDelayRule
{
	// The delay of a line without jitter: that of FRTSHostClockSettings.
	static constexpr double MinDelaySeconds = 0.1;
	// Drawing further behind than this is felt as slow orders: a line that needs more shows corrections.
	static constexpr double MaxDelaySeconds = 0.3;
	// Added to the lateness that is covered: a frame of the client, and room for a batch a little later still.
	static constexpr double MarginSeconds = 0.05;
	// The share of the batches of the window that must arrive before the client draws their time.
	static constexpr double CoveredShare = 0.95;
	// A late batch counts for this long; the delay falls again this long after the line became steady.
	static constexpr double WindowSeconds = 5.0;
	static constexpr double DecideIntervalSeconds = 0.25;
	// The answer moves in steps of this size, and falls only when it can fall by two: it does not flutter.
	static constexpr double StepSeconds = 0.01;
	// Fewer batches than this in the window say nothing about the line.
	static constexpr int32 MinSamples = 8;
	// Later than this is no jitter but a stall or a clock that changed its base: not followed.
	static constexpr double MaxLatenessSeconds = 1.0;

	/** @param bIsAdaptive False: the answer is MinDelaySeconds whatever arrives (the fixed delay of before). */
	void SetIsAdaptive(const bool bIsAdaptive)
	{
		bM_IsAdaptive = bIsAdaptive;
		M_WantedDelaySeconds = bIsAdaptive ? M_WantedDelaySeconds : MinDelaySeconds;
	}

	bool GetIsAdaptive() const { return bM_IsAdaptive; }

	/**
	 * @brief One batch that arrived.
	 * @param LatenessSeconds How much longer it took than the fastest batch the clock estimate holds: the
	 * estimate's target offset minus this batch's own (host stamp minus local arrival time).
	 * @param LocalNowSeconds Local arrival time.
	 * @param OwnFrameSeconds Local hitch time to discount for batches queued during a long frame.
	 */
	void AddSample(const double LocalNowSeconds, const double LatenessSeconds, const double OwnFrameSeconds = 0.0)
	{
		if (not FMath::IsFinite(LocalNowSeconds) || not FMath::IsFinite(LatenessSeconds)
			|| not FMath::IsFinite(OwnFrameSeconds))
		{
			return;
		}
		const double LineLatenessSeconds = LatenessSeconds - FMath::Max(OwnFrameSeconds, 0.0);
		if (LineLatenessSeconds > MaxLatenessSeconds)
		{
			return;
		}
		FTimeBucket& Bucket = GetArrivalBucket(LocalNowSeconds);
		const int32 Bin = FMath::Clamp(FMath::CeilToInt32(FMath::Max(LineLatenessSeconds, 0.0) / BinSeconds
		                                                - StepTolerance), 0, NumBins - 1);
		++Bucket.Counts[Bin];
		++Bucket.NumSamples;
		Bucket.LastArrival = LocalNowSeconds;
	}

	/**
	 * @brief Call once per frame of the client, with the frame's local time, before AddSampleOfFrame is used.
	 */
	void NoteFrame(const double LocalNowSeconds)
	{
		if (not FMath::IsFinite(LocalNowSeconds))
		{
			return;
		}
		M_FrameBeforeLastSeconds = M_LastFrameSeconds;
		M_LastFrameSeconds = LocalNowSeconds;
		M_NumFramesNoted = FMath::Min(M_NumFramesNoted + 1, 2);
	}

	/**
	 * @brief One batch that arrived, for a caller that notes its frames: the client's own share is taken from
	 * them. Measured from the frame before the last one, not from the last: the socket is read at the start of
	 * a frame and NoteFrame is called later in it, so a batch read now may have lain there since the read of
	 * the frame before, which was before the last NoteFrame; only the one before that is certain to be older.
	 * Before two frames were noted nothing is known of the client's own share and the batch is left out: a
	 * client that joins reads the socket several times, seconds apart, while it finishes loading the map, and
	 * each such read finds batches up to a second old. Counted as the line's lateness they put a clean line at
	 * the largest delay for the first seconds of the match (smoke run s5_small).
	 */
	void AddSampleOfFrame(const double LocalNowSeconds, const double LatenessSeconds)
	{
		if (M_NumFramesNoted < 2)
		{
			return;
		}
		// Ordinary frame spacing is part of the delay the player needs. Discount a hitch only when
		// one of the two intervals alone exceeds the threshold, including a hitch before the last tick.
		constexpr double HitchSeconds = 0.1;
		const double LastInterval = M_LastFrameSeconds - M_FrameBeforeLastSeconds;
		const double CurrentInterval = LocalNowSeconds - M_LastFrameSeconds;
		const double Discount = (LastInterval > HitchSeconds ? LastInterval : 0.0)
			+ (CurrentInterval > HitchSeconds ? CurrentInterval : 0.0);
		AddSample(LocalNowSeconds, LatenessSeconds, Discount);
	}

	/**
	 * @brief Call once per frame. Decides anew a few times a second.
	 * @return Whether GetWantedDelaySeconds changed.
	 */
	bool Update(const double LocalNowSeconds)
	{
		if (not bM_IsAdaptive || not FMath::IsFinite(LocalNowSeconds))
		{
			return false;
		}
		const double SinceDecided = LocalNowSeconds - M_LastDecideSeconds;
		if (bM_HasDecided && SinceDecided >= 0.0 && SinceDecided < DecideIntervalSeconds)
		{
			return false;
		}
		bM_HasDecided = true;
		M_LastDecideSeconds = LocalNowSeconds;
		if (not UpdateCoveredLateness(LocalNowSeconds))
		{
			// Nothing is known of the line as it is now: what was wanted stays.
			return false;
		}
		const double Needed = FMath::Clamp(M_CoveredLatenessSeconds + MarginSeconds, MinDelaySeconds, MaxDelaySeconds);
		// Up to the next step; a hair above a step (rounding error) is that step.
		const double Stepped = FMath::Min(FMath::CeilToDouble(Needed / StepSeconds - 1.0e-3) * StepSeconds, MaxDelaySeconds);
		const bool bRises = Stepped > M_WantedDelaySeconds + 0.5 * StepSeconds;
		const bool bFalls = Stepped < M_WantedDelaySeconds - 1.5 * StepSeconds;
		if (not bRises && not bFalls)
		{
			return false;
		}
		M_WantedDelaySeconds = Stepped;
		return true;
	}

	/** @return How far behind the host's clock the client should draw. */
	double GetWantedDelaySeconds() const { return M_WantedDelaySeconds; }
	/** @return The lateness the last decision covered: CoveredShare of the window's batches were no later. */
	double GetLatenessSeconds() const { return M_CoveredLatenessSeconds; }

private:
	// Keep both partial ends of the window. Four bins per delay step preserve every decision boundary.
	static constexpr int32 NumBuckets = static_cast<int32>(WindowSeconds / DecideIntervalSeconds) + 1;
	static constexpr double BinSeconds = StepSeconds / 4.0;
	static constexpr double StepTolerance = 1.e-8;
	static constexpr int32 NumBins = static_cast<int32>(MaxLatenessSeconds / BinSeconds) + 1;
	struct FTimeBucket
	{
		double FirstArrival = 0.0;
		double LastArrival = 0.0;
		uint32 Counts[NumBins] = {};
		uint32 NumSamples = 0;
	};

	FTimeBucket& GetArrivalBucket(const double NowSeconds)
	{
		const FTimeBucket& Current = M_Buckets[M_CurrentBucket];
		const double Age = NowSeconds - Current.FirstArrival;
		if (Current.NumSamples > 0 && Age >= 0.0 && Age < DecideIntervalSeconds)
		{
			return M_Buckets[M_CurrentBucket];
		}
		M_CurrentBucket = (M_CurrentBucket + 1) % NumBuckets;
		FTimeBucket& Next = M_Buckets[M_CurrentBucket];
		Next = FTimeBucket();
		Next.FirstArrival = NowSeconds;
		return Next;
	}

	bool UpdateCoveredLateness(const double NowSeconds)
	{
		uint64 Counts[NumBins] = {};
		uint64 Total = 0;
		for (const FTimeBucket& Bucket : M_Buckets)
		{
			const double Age = NowSeconds - Bucket.LastArrival;
			if (Bucket.NumSamples == 0 || Age < 0.0 || Age > WindowSeconds)
			{
				continue;
			}
			Total += Bucket.NumSamples;
			for (int32 Bin = 0; Bin < NumBins; ++Bin)
			{
				Counts[Bin] += Bucket.Counts[Bin];
			}
		}
		if (Total < MinSamples)
		{
			return false;
		}
		const uint64 Rank = static_cast<uint64>(FMath::CeilToDouble(CoveredShare * static_cast<double>(Total)));
		uint64 Cumulative = 0;
		for (int32 Bin = 0; Bin < NumBins; ++Bin)
		{
			Cumulative += Counts[Bin];
			if (Cumulative >= Rank)
			{
				M_CoveredLatenessSeconds = Bin * BinSeconds;
				return true;
			}
		}
		return false;
	}

	FTimeBucket M_Buckets[NumBuckets];
	int32 M_CurrentBucket = 0;
	double M_WantedDelaySeconds = MinDelaySeconds;
	double M_CoveredLatenessSeconds = 0.0;
	double M_LastDecideSeconds = 0.0;
	double M_LastFrameSeconds = 0.0;
	double M_FrameBeforeLastSeconds = 0.0;
	int32 M_NumFramesNoted = 0;
	bool bM_HasDecided = false;
	bool bM_IsAdaptive = true;
};
