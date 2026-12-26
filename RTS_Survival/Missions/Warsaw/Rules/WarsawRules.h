// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "WarsawTypes.h"

/**
 * @brief The mission clock of Ger_Warschau without a world: food, convoys, raids, digging, late division and vault.
 * The director tells it what happened (Note...), lets time pass (Advance) and carries out the events it returns.
 * @note Advance walks in fixed steps, so a time-lapse gives the same events in the same order as playing.
 */
class RTS_SURVIVAL_API FWarsawRules
{
public:
	/** @brief Starts from any state: a new mission or a checkpoint. No events are made for what the state already holds. */
	void Start(const FWarsawNumbers& Numbers, const FWarsawState& State);

	void Advance(float Seconds);

	/** @return What was decided since the last call, in order. */
	TArray<FWarsawEvent> TakeEvents();

	const FWarsawState& GetState() const { return M_State; }
	const FWarsawNumbers& GetNumbers() const { return M_Numbers; }

	void NoteHqDeployed();
	void NoteGrainTruckCaptured();
	/** @param Raid The island end nearest to the landing; the first raid goes there. */
	void NoteLandingHeld(EWarsawRaidTarget Raid);
	/** @return False when the pocket has fallen, so the grain is lost. */
	bool NoteTruckDelivered(EWarsawPocket Pocket);
	void NoteConvoyThrough(EWarsawRoad Road);
	/**
	 * @brief A convoy that left was never made. It does not count as sent and comes again at once on the other road.
	 * @return False when it stays lost: it came by console, a later one has left, or it failed before.
	 */
	bool NoteConvoyMissing(int32 Number);
	void SetPocketBlocked(EWarsawPocket Pocket, bool bIsBlocked);
	void NoteSiteDone(EWarsawSite Site);
	void NoteNearCitadel();
	void NoteGateGarrisonDead();
	void NoteCourtGarrisonDead();
	void NoteBreach(bool bIsBySecondWay);
	void NoteVaultReached();
	void NoteHqLost();

	/** @return Seconds until the next convoy leaves, or a negative number when none comes any more. */
	float GetSecondsToConvoy() const;
	/** @return Seconds until the late division enters, or a negative number when it is not on its way. */
	float GetSecondsToLateDivision() const;
	/** @return Seconds after the hunger started at which convoy Index (from 0) leaves. */
	static float GetConvoySeconds(const FWarsawNumbers& Numbers, int32 Index);
	static float GetRaidPairSeconds(const FWarsawNumbers& Numbers, int32 Index);
	static int32 GetRaidPairCount(const FWarsawNumbers& Numbers);

	// Developer shortcuts; they use the same paths as play.
	void SetFood(EWarsawPocket Pocket, float Food);
	void SetVaultLeft(float Seconds);
	/** @param Road None = the road the convoy would take anyway. */
	void SendConvoyNow(EWarsawRoad Road = EWarsawRoad::None);
	void KillPocketNow(EWarsawPocket Pocket);
	void SendRaidNow(EWarsawRaidTarget Target);
	void OpenSecondWayNow();
	/** @brief Fulfils what the running stage waits for. */
	void FinishStage();

private:
	void Step(float Seconds);
	void Step_Stage();
	void Step_Hunger(float Seconds);
	void Step_Food(float Seconds);
	void Step_Dig(float Seconds);
	void Step_Convoys();
	void Step_Raids();
	void Step_LateDivision();
	void Step_Vault(float Seconds);

	void StartHunger();
	void StartStage(EWarsawStageId Stage);
	void End(bool bIsWon);
	void Feed(EWarsawPocket Pocket);
	void Fall(EWarsawPocket Pocket);
	void TryCallLateDivision();
	EWarsawRoad ChooseRoad();
	void SendRaidPair();
	/** @brief Draws one raid by weight. @param FarFrom Keeps the pair's distance to this row; null for the first raid. */
	const FWarsawRaidRow* DrawRaid(const FWarsawRaidRow* FarFrom);
	bool GetCanRaid(EWarsawRaidTarget Target) const;
	int32 GetRaidWeight(EWarsawRaidTarget Target) const;
	void Raid(EWarsawRaidTarget Target);
	float Roll();
	FWarsawEvent& Tell(EWarsawEventType Type);

	FWarsawNumbers M_Numbers;
	FWarsawState M_State;
	TArray<FWarsawEvent> M_Events;
	// Time that did not fill a whole step yet.
	float M_Rest = 0.f;
	// Number of the last convoy that got a second try.
	int32 M_LastMissingConvoy = 0;
};
