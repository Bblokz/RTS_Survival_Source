// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

struct FSkirmishPerceptionTuning;

/** What a skirmish AI keeps evidence of, per hostile player. */
enum class ESkirmishPerceivedThreat : uint8
{
	// Air strikes and aircraft attacking over the AI. Events add up.
	AirAttack,
	// Armour points of the tanks seen at once (all weight classes). The highest sighting is held.
	Armour,
	// Heavy tanks seen at once; part of Armour too, kept apart for the log.
	HeavyArmour,
	// Infantry squads seen at once.
	Infantry,
	// Artillery pieces seen at once, plus barrages aimed at the AI.
	Artillery,
	Count
};

/** What the evidence asks the AI for. */
enum class ESkirmishPerceivedNeed : uint8
{
	AntiAir,
	AntiTank,
	AntiInfantry,
	// Recorded and logged only: nothing reacts to it yet.
	CounterArtillery,
	Count
};

namespace SkirmishPerception
{
	const TCHAR* GetThreatName(ESkirmishPerceivedThreat Threat);
	const TCHAR* GetNeedName(ESkirmishPerceivedNeed Need);
}

/** One decaying score: it halves every half-life since it was last written. */
struct FSkirmishDecayingScore
{
	float GetAt(double Now, float HalfLifeSeconds) const;
	/** Events (one more air strike): the decayed score plus the amount. */
	void Add(float Amount, double Now, float HalfLifeSeconds);
	/** Sightings (five tanks in view): the larger of the decayed score and the amount. */
	void HoldPeak(float Amount, double Now, float HalfLifeSeconds);

private:
	float M_Score = 0.f;
	double M_WrittenAt = 0.0;
};

/**
 * @brief The decaying record of what one skirmish AI perceived of each hostile player, and the needs it derives.
 * Plain data with the game time passed in, so tests drive it without a world.
 */
struct FSkirmishPerceptionRecord
{
	/**
	 * @brief Adds an event (an air strike, a barrage) to a hostile player's score.
	 * @param HostilePlayer The player the evidence is about.
	 * @param Threat What was perceived.
	 * @param Amount Evidence added on top of what is left of the earlier evidence.
	 * @param Now Game seconds.
	 * @param Tuning Gives the half-life.
	 */
	void AddEvidence(int32 HostilePlayer, ESkirmishPerceivedThreat Threat, float Amount, double Now,
	                 const FSkirmishPerceptionTuning& Tuning);

	/**
	 * @brief Notes how much of something is in view now; the score never drops below what is seen.
	 * @param HostilePlayer The player the units belong to.
	 * @param Threat What was seen.
	 * @param Amount How much is in view at this moment.
	 * @param Now Game seconds.
	 * @param Tuning Gives the half-life.
	 */
	void ObserveStrength(int32 HostilePlayer, ESkirmishPerceivedThreat Threat, float Amount, double Now,
	                     const FSkirmishPerceptionTuning& Tuning);

	/** @return The threat's score summed over the hostile players. */
	float GetThreatScore(ESkirmishPerceivedThreat Threat, double Now, const FSkirmishPerceptionTuning& Tuning) const;
	float GetThreatScoreOfPlayer(int32 HostilePlayer, ESkirmishPerceivedThreat Threat, double Now,
	                             const FSkirmishPerceptionTuning& Tuning) const;

	float GetNeedScore(ESkirmishPerceivedNeed Need, double Now, const FSkirmishPerceptionTuning& Tuning) const;
	/** @return How many of the need's thresholds its score has reached: 0 = no need. */
	int32 GetNeedLevel(ESkirmishPerceivedNeed Need, double Now, const FSkirmishPerceptionTuning& Tuning) const;

	/** Drops what was recorded of players that are no longer hostile (defeated, or allied by the match setup). */
	void KeepOnlyPlayers(uint8 HostilePlayerMask);

	static int32 CountThresholdsReached(const TArray<float>& Thresholds, float Score);
	static float GetHalfLife(ESkirmishPerceivedThreat Threat, const FSkirmishPerceptionTuning& Tuning);
	static const TArray<float>& GetThresholds(ESkirmishPerceivedNeed Need, const FSkirmishPerceptionTuning& Tuning);

private:
	struct FPlayerScores
	{
		FSkirmishDecayingScore Scores[static_cast<int32>(ESkirmishPerceivedThreat::Count)];
	};

	TMap<int32, FPlayerScores> M_Players;
};
