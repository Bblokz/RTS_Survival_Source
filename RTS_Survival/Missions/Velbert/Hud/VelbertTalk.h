// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Missions/Velbert/Rules/VelbertTypes.h"

struct FVelbertUnits;

/** What the state of the clock does not know: read from the map in every step. */
struct FVelbertTalkFacts
{
	bool bIsHeadquartersHit = false;
	// By units, not by a salvo.
	bool bIsMillHit = false;
	// A unit of the player can see the howitzers.
	bool bAreGunsNear = false;
	// Lies with units of the player inside the ring.
	TSet<EVelbertPlace> LiesWithUnits;
	// Until the next plane; negative when none is on its way.
	float SecondsToFlight = FVelbertState::NotYet;
	// The announced plane sees the lie and the workshop, and the workshop is the brighter target.
	bool bIsLieOutshone = false;
	// Where shells are in the air or falling.
	EVelbertPlace ShellsOn = EVelbertPlace::None;
	// Units of the attacks on the map.
	int32 Attackers = 0;
	// States of VEL_Demeter_1 to 3; empty when the map has none.
	TArray<int32> BasketStates;
	bool bIsColumnOnBridge = false;
	// The first vehicle stands at the third lie; later: it has seen enough.
	bool bIsColumnLooking = false;
	bool bHasColumnLooked = false;
	// The workshop still has a tank to repair, also while it is dark.
	bool bIsTankInWork = false;
};

/**
 * @brief Decides which messages are due; it never plays one. Begin takes the starting state as known, so a checkpoint
 * does not report the past. Delays run on the mission clock, which stands still during a film.
 * @note All names with their words are in cues.json; most are groups of Source/Tools/VelbertMap/cinema/lines.json.
 */
class RTS_SURVIVAL_API FVelbertTalk
{
public:
	void Begin(const FVelbertNumbers& Numbers, const FVelbertState& State, const FVelbertTalkFacts& Facts);
	void Hear(const FVelbertEvent& Event, const FVelbertState& State);
	/** @brief Compares the state and the map with the last call. */
	void Watch(const FVelbertState& State, const FVelbertTalkFacts& Facts);
	/** @return The messages whose time has come and that are still true. */
	TArray<FName> TakeDue(float Clock);
	/** @return False when the state has gone on since the message was due, so that it would tell something wrong. */
	bool GetIsStillTrue(FName Group) const;

	/** @brief Which repaired tanks (1 = the first) are Panthers. Tell it before the event of a tank. */
	void SetPanthers(const TSet<int32>& Numbers) { M_Panthers = Numbers; }
	static TSet<int32> FindPanthers(const FVelbertUnits& Tanks);

	/** @return Which variant a message by number takes now, from 0; INDEX_NONE for all others. */
	int32 GetNumber(FName Group) const;
	/** @return The message that belongs directly behind this one, or None. */
	static FName GetFollowUp(FName Group);

private:
	struct FDue
	{
		FName Group;
		float Clock = 0.f;
	};

	/** @param Group None says nothing. */
	void Say(FName Group, float DelaySeconds = 0.f);
	/** @brief Says <Start><number of the lie, 1 to 3><End>; nothing for a place that is no lie. */
	void SayForLie(const TCHAR* Start, EVelbertPlace Place, const TCHAR* End = TEXT(""));

	bool GetIsStillTrue_Stage(const FString& Name) const;
	bool GetIsStillTrue_Lie(const FString& Name) const;
	bool GetIsStillTrue_Spotter(const FString& Name) const;
	bool GetIsStillTrue_Salvo(const FString& Name) const;

	/** @brief The events of the column, the broken lie and the end. */
	void Hear_End(const FVelbertEvent& Event);
	void Hear_Stage(EVelbertStageId Stage);
	void Hear_Announced(const FVelbertEvent& Event, const FVelbertState& State);
	void Hear_Report(EVelbertPlace Place);
	void Hear_FlightOver(const FVelbertState& State);
	void Hear_Salvo(EVelbertPlace Place);
	void Hear_Blackout(bool bIsDark);
	void Hear_Lie(const FVelbertEvent& Event);
	void Hear_DummyLost(const FVelbertEvent& Event, const FVelbertState& State);
	void Hear_Attack(const FVelbertEvent& Event);
	void Hear_Truck(const FVelbertState& State);
	void Hear_Site(EVelbertSite Site);
	void Hear_Clue(const FVelbertEvent& Event);
	void Hear_Tank(int32 Number);
	/** @return For the last repaired tank: 0 = it was the first, 1 = a Panther, 2 and 3 in turn = any other. */
	int32 GetTankVariant() const;

	void Watch_Start(const FVelbertState& State);
	void Watch_Lie(const FVelbertState& State);
	void Watch_Flight(const FVelbertTalkFacts& Facts);
	void Watch_Blackout(const FVelbertState& State, const FVelbertTalkFacts& Facts);
	void Watch_Column(const FVelbertState& State);
	void Watch_Attacks(const FVelbertTalkFacts& Facts);
	/** @brief The lie is too good: an attack was beaten and nobody believes in a destroyed works. */
	void Watch_TooGood(const FVelbertState& State, const FVelbertTalkFacts& Facts);
	void Watch_Baskets(const FVelbertTalkFacts& Facts);
	void Watch_Ride(const FVelbertState& State, const FVelbertTalkFacts& Facts);

	FVelbertNumbers M_Numbers;
	FVelbertState M_LastState;
	FVelbertTalkFacts M_LastFacts;
	TArray<FDue> M_Due;
	// Clock of the call that runs now.
	float M_Clock = 0.f;
	// Clock at which the valley went dark, or was last called dark for long.
	float M_DarkSince = 0.f;
	// Since then the conviction of the lie has not risen enough.
	float M_NotBelievedSince = 0.f;
	float M_NotBelievedFrom = 0.f;
	float M_AttackBeatenAt = FVelbertState::NotYet;
	int32 M_GrowthsFreed = 0;
	bool bM_KnowsGasometer = false;
	int32 M_LastTank = 0;
	TSet<int32> M_Panthers;
	int32 M_FlightsOver = 0;
	int32 M_TrucksSent = 0;
	bool bM_HasReport = false;
	bool bM_HasGivenOrders = false;
	bool bM_KnowsBlackout = false;
};
