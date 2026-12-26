// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WarsawCheckpointRules.h"

#include "RTS_Survival/Missions/Warsaw/WarsawEngine.h"

#include "RTS_Survival/Missions/Warsaw/Data/WarsawData.h"
#include "RTS_Survival/Missions/Warsaw/Rules/WarsawRules.h"

namespace WarsawCheckpointRulesPrivate
{
	/** @return How many entries of a rising schedule are due at Seconds. */
	int32 CountDue(const int32 Count, const float Seconds, const TFunctionRef<float(int32)> GetDueSeconds)
	{
		int32 Due = 0;
		while (Due < Count && GetDueSeconds(Due) <= Seconds)
		{
			++Due;
		}
		return Due;
	}

	float GetHungerClock(const FWarsawNumbers& Numbers, const FWarsawCheckpoint& Checkpoint)
	{
		const float Start = Checkpoint.LandingHeldAt >= 0.f
			? FMath::Min(Checkpoint.LandingHeldAt, Numbers.LatestHungerSeconds) : Numbers.LatestHungerSeconds;
		return Checkpoint.Clock >= Start ? Checkpoint.Clock - Start : FWarsawState::NotYet;
	}

	void FillSchedule(const FWarsawNumbers& Numbers, FWarsawState& State)
	{
		if (State.HungerClock < 0.f)
		{
			return;
		}
		const int32 Convoys = CountDue(Numbers.ConvoyCount, State.HungerClock,
			[&Numbers](const int32 Index) { return FWarsawRules::GetConvoySeconds(Numbers, Index); });
		State.RaidPairsSent = CountDue(FWarsawRules::GetRaidPairCount(Numbers), State.HungerClock,
			[&Numbers](const int32 Index) { return FWarsawRules::GetRaidPairSeconds(Numbers, Index); });
		// The clock itself rolls the roads, so the history obeys its own rules.
		FWarsawRules Rules;
		Rules.Start(Numbers, State);
		for (int32 Index = 0; Index < Convoys; ++Index)
		{
			Rules.SendConvoyNow();
		}
		State.Roads = Rules.GetState().Roads;
		State.Seed = Rules.GetState().Seed;
		State.ConvoysSent = Convoys;
	}

	/** In play the division is called when a garrison of the Citadel falls, so at the breach at the latest. */
	void FillLateDivision(const FWarsawNumbers& Numbers, const float BurnedSeconds, FWarsawState& State)
	{
		if (not State.bIsGateGarrisonDead && not State.bIsCourtGarrisonDead)
		{
			return;
		}
		const float Delay = State.GetIsSiteDone(EWarsawSite::RailJunction)
			? Numbers.LateDivisionWithoutJunctionSeconds : Numbers.LateDivisionSeconds;
		State.LateDivisionCalledAt = State.Clock - BurnedSeconds;
		State.bIsLateDivisionIn = BurnedSeconds >= Delay;
	}

	void FillCitadel(const FWarsawNumbers& Numbers, const FWarsawCheckpoint& Checkpoint, FWarsawState& State)
	{
		State.bIsGateGarrisonDead = Checkpoint.DeadGarrisons.Contains(TEXT("g_gate"));
		State.bIsCourtGarrisonDead = Checkpoint.DeadGarrisons.Contains(TEXT("g_court"));
		if (not Checkpoint.bIsBreached)
		{
			return;
		}
		State.bIsBreached = true;
		State.bIsBreachedBySecondWay = Checkpoint.bIsBreachedBySecondWay;
		State.VaultTotal = Numbers.VaultSeconds + Numbers.VaultSecondsPerPocket * State.CountFriends();
		State.VaultLeft = FMath::Max(0.f, State.VaultTotal - Checkpoint.BurnedSeconds);
		State.bIsGateGarrisonInCourt = State.bIsBreachedBySecondWay && Checkpoint.BurnedSeconds >= Numbers.GateGarrisonSeconds;
		State.bIsNearCitadel = true;
		FillLateDivision(Numbers, Checkpoint.BurnedSeconds, State);
	}
}

FWarsawState WarsawCheckpointRules::MakeFreshState(const FWarsawNumbers& Numbers, const int32 Seed)
{
	FWarsawState State;
	State.Seed = Seed;
	for (FWarsawPocketState& Pocket : State.Pockets)
	{
		Pocket.Food = Numbers.FoodAtStart;
	}
	return State;
}

FWarsawState WarsawCheckpointRules::MakeState(const FWarsawNumbers& Numbers, const FWarsawCheckpoint& Checkpoint,
                                              const int32 Seed)
{
	using namespace WarsawCheckpointRulesPrivate;
	FWarsawState State = MakeFreshState(Numbers, Seed);
	State.Stage = Checkpoint.Stage;
	State.Clock = Checkpoint.Clock;
	State.bIsHqDeployed = Checkpoint.bIsHqDeployed;
	State.bIsGrainTruckCaptured = Checkpoint.bIsGrainTruckCaptured;
	State.LandingHeldAt = Checkpoint.LandingHeldAt;
	State.HungerClock = GetHungerClock(Numbers, Checkpoint);
	State.bIsLandingRaidSent = Checkpoint.LandingHeldAt >= 0.f
		&& Checkpoint.Clock >= Checkpoint.LandingHeldAt + Numbers.LandingRaidSeconds;
	State.bIsPragaProbeSent = Checkpoint.Clock >= Numbers.PragaProbeSeconds;
	for (int32 Index = 0; Index < FMath::Min(FWarsawState::PocketCount, Checkpoint.Pockets.Num()); ++Index)
	{
		State.Pockets[Index] = Checkpoint.Pockets[Index];
		State.Pockets[Index].bIsStarving = State.Pockets[Index].Food <= Numbers.StarvingFood;
	}
	State.Sites = Checkpoint.Sites;
	State.DugSeconds = Checkpoint.DugSeconds;
	State.bIsSecondWayOpen = Checkpoint.DugSeconds >= Numbers.DigSeconds
		&& Checkpoint.Clock >= Numbers.SecondWayEarliestSeconds;
	FillSchedule(Numbers, State);
	FillCitadel(Numbers, Checkpoint, State);
	return State;
}
