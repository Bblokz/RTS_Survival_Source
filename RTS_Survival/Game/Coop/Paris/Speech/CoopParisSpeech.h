// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Game/Coop/Paris/Match/CoopParisSnapshot.h"
#include "RTS_Survival/Game/Coop/Paris/Speech/CoopParisCues.h"
#include "RTS_Survival/Game/Coop/Paris/Speech/CoopParisRootAdvice.h"

/** What the host knows beyond the snapshot when it picks the next line. Masks as in FCoopParisSnapshot. */
struct FCoopParisSpeechFacts
{
	int64 Now = 0;
	const FCoopParisSnapshot* Snapshot = nullptr;
	bool bIsFilmRunning = false;
	// Simulation time at which each film ended or was skipped; 0 before that.
	int64 OpeningOverAt = 0;
	int64 TurnOverAt = 0;
	int64 BreakOverAt = 0;
	// The front has come within 15 m of a crown that is not swallowed.
	uint8 GrowthNearCrowns = 0;
	uint8 StrikeRecharged = 0;
	int32 SurgeCount = 0;
	bool bHasLostInfantryToGrowth = false;
	bool bHasHazmatInfantry = false;
	bool bHasGrowthOnTanks = false;
	bool bHasHeartImmuneHits = false;
	bool bHasArteryBeenHit = false;
	bool bHasHarvestLostPost = false;
	bool bHasRetreatLeftMap = false;
	bool bHasLivingBurrowers = false;
	// Players who, since the last step, sent a medium or heavy vehicle where only the cracked Concorde bridge leads.
	uint8 ConcordeOrders = 0;
	// Per nest row, the players whose units hurt that nest since the last step.
	uint8 NestHitters[CoopParis::CrownCount] = {};
};

struct FCoopParisSpokenCue
{
	uint16 Cue = 0;
	uint8 Audience = CoopParis::BothPlayers;
};

/**
 * @brief Picks the spoken lines on the host by comparing the match with how it was a moment ago. Triggers, priorities and
 * pauses are those of Docs/Campaign/ParisCoopVoiceLines.md; line numbers are its Id column.
 */
class FCoopParisSpeech
{
public:
	void Step(const FCoopParisSpeechFacts& Facts, TArray<FCoopParisSpokenCue>& OutCues);

private:
	/** When a group last spoke, for its pause and for the variant that is next. */
	struct FGroupClock
	{
		int64 LastAt = 0;
		int32 Spoken = 0;
	};

	/**
	 * @brief Speaks the next variant of a group unless its pause or its one time forbids it.
	 * @param Line First line of the group.
	 * @param Audience A bit per player; a player's pause does not hold back a line for the other one.
	 * @param bTakesTurns False always takes the first variant.
	 * @return Whether the line was added.
	 */
	bool Speak(ECoopParisLine Line, uint8 Audience = CoopParis::BothPlayers, bool bTakesTurns = true);
	bool GetMaySpeak(const FCoopParisLineGroup& Group, const FGroupClock& Clock) const;
	FGroupClock& GetClock(ECoopParisLine Line, uint8 Audience);
	int64 GetSpokenAt(ECoopParisLine Line) const;
	/** @return Whether this much time has passed since a moment that has come at all. */
	bool GetIsDue(int64 Since, int64 DelaySeconds) const;

	void StepStart(const FCoopParisSpeechFacts& Facts);
	void StepCrowns(const FCoopParisSpeechFacts& Facts);
	void StepCrown(const FCoopParisSpeechFacts& Facts, ECoopParisCrown Crown);
	void StepContested(const FCoopParisSnapshot& Snapshot, ECoopParisCrown Crown);
	void StepGift(ECoopParisCrown Crown);
	void StepHeldCount(const FCoopParisSnapshot& Snapshot);
	void StepHold(const FCoopParisSnapshot& Snapshot);
	void StepStrikes(const FCoopParisSpeechFacts& Facts);
	void StepHeadquarters(const FCoopParisSnapshot& Snapshot);
	void StepNests(const FCoopParisSnapshot& Snapshot);
	void StepNestWarnings(const FCoopParisSnapshot& Snapshot);
	void StepGrowth(const FCoopParisSpeechFacts& Facts);
	/** Says that the roots come first: once some time after the film, and to whoever shoots a rooted nest. */
	void StepRootAdvice(const FCoopParisSpeechFacts& Facts);
	void StepMetro(const FCoopParisSpeechFacts& Facts);
	void StepMetroCalls(const FCoopParisSpeechFacts& Facts);
	void StepMetroDoor(const FCoopParisSnapshot& Snapshot);
	void StepArteries(const FCoopParisSpeechFacts& Facts);
	void StepHeart(const FCoopParisSpeechFacts& Facts);
	/** Announces each surge of the mother nest shortly before it comes. */
	void StepSurge(const FCoopParisSpeechFacts& Facts);

	TArray<FCoopParisSpokenCue>* M_Out = nullptr;
	// Key: first line of the group and the audience.
	TMap<uint32, FGroupClock> M_Clocks;
	// The match at the end of the last step without a film, so that a film only delays what happened during it.
	FCoopParisSnapshot M_Last;
	int64 M_Now = 0;
	int64 M_ContestedSince[CoopParis::CrownCount] = {};
	int64 M_FirstHeldAt[CoopParis::CrownCount] = {};
	int64 M_ArteriesToldAt = 0;
	int64 M_FreedAt = 0;
	// Number of the surge that was announced last, counted from 1.
	int32 M_AnnouncedSurge = 0;
	// Crowns that the players held last, before the Soviets or nobody had them.
	uint8 M_LastHeldByPlayers = 0;
	uint8 M_LastGrowthNear = 0;
	// Nests whose warning has been spoken, a bit per row.
	uint8 M_WarnedNests = 0;
	uint8 M_LastArteries = 0;
	FCoopParisRootAdvice M_RootAdvice;
	bool bM_HasLast = false;
};
