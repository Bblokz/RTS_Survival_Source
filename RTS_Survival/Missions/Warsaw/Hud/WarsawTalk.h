// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Missions/Warsaw/Rules/WarsawTypes.h"

/*
 * Who says what when. A name is a group of Source/Tools/WarsawMap/cinema/lines.json and a row of DA_Warschau_Cues.
 *
 * Said by FWarsawTalk, from the events, the state and what stands on the map. <Pocket> = Brewery, Power, OldTown:
 *   Warsaw_Contact_1 (_2, _3 follow), Warsaw_GrainTruck_Reminder, Warsaw_GrainTruck_Taken
 *   Warsaw_River_Island, Warsaw_LandingRaid, Warsaw_Crossing_Raided, Warsaw_Crossing_Guns, Warsaw_Boats
 *   Warsaw_Convoy_South, Warsaw_Convoy_River, Warsaw_Convoy_Lost, Warsaw_Convoys_Over
 *   Warsaw_Weigh_Taken, Warsaw_Weigh_NextSouth, Warsaw_Weigh_NextRiver
 *   Warsaw_Truck_To_<Pocket> (captured, and where it drives), Warsaw_Truck_Blocked, Warsaw_Truck_Lost, Warsaw_RoadClear
 *   Warsaw_Delivered_<Pocket>, Warsaw_Hungry_<Pocket>, Warsaw_Starving_<Pocket>, Warsaw_Attack_<Pocket>,
 *   Warsaw_DugIn_<Pocket>
 *   Warsaw_Trust_1, _2, _3, Warsaw_PalmHint, Warsaw_PalmHouse_1 (_2 follows), Warsaw_Dump_Blown, Warsaw_Junction_Blown
 *   Warsaw_Praga_Probe, Warsaw_HQ_Attacked, Warsaw_Division_Called, _Delayed, _Arrived
 *   Warsaw_Director_Ration, _Alive, _Fallen, _Count
 *   Warsaw_Citadel_Warning (Warsaw_Citadel_Buckets follows), Warsaw_SecondWay_Digging
 *   Warsaw_Burn_Go, Warsaw_GateGarrison, Warsaw_Silo_1, _2, _3
 *   Warsaw_Bloom_First        the first bloom on spilled grain. NOT in lines.json yet.
 *
 * Left for others through UWarsawScreenPart::Say:
 *   Stage Blueprints          Warsaw_Orders, Warsaw_River_Go, Warsaw_Grain_HowTo (Warsaw_Grain_Why follows)
 *   Films, by radio           Warsaw_Joined_<Pocket>, Warsaw_Fallen_<Pocket>, Warsaw_SecondWay_Open
 *   Citadel battery           Warsaw_Battery when it opens fire (Warsaw_Battery_HowTo comes 8 s later by itself,
 *                             or before that: 8 s after the assault begins or the first unit nears the Citadel)
 */

/** A message that is due. */
struct FWarsawSaying
{
	FName Group;
	// Trucks of the pocket, for a message that picks its variant by them.
	int32 Number = 0;
};

/** What the state of the clock does not know: read from the map in every step. */
struct FWarsawTalkFacts
{
	// Captured trucks on the map by object id, and the pocket each one drives to.
	TMap<uint32, EWarsawPocket> Trucks;
	// Those that a raid on their road holds up.
	TSet<uint32> TrucksAtBlockedRoads;
	// Units of the Harvest at the goal of each raid; a post may stand there all the time.
	TMap<EWarsawRaidTarget, int32> EnemiesAt;
	// Goals within reach of the guns on the power station.
	TSet<EWarsawRaidTarget> UnderPowerGuns;
	int32 RunningConvoys = 0;
	// Convoys of this match that brought grain to the Citadel.
	int32 EscapedConvoys = 0;
	bool bHasIslandPost = false;
	bool bIsHeadquartersHit = false;
};

/**
 * @brief Decides which messages are due; it never plays one. Begin takes the starting state as known, so a checkpoint
 * does not report the past. Delays run on the mission clock, which stands still during a film.
 */
class RTS_SURVIVAL_API FWarsawTalk
{
public:
	void Begin(const FWarsawNumbers& Numbers, const FWarsawState& State, const FWarsawTalkFacts& Facts);
	void Hear(const FWarsawEvent& Event, const FWarsawState& State);
	/** @brief The next trucks were captured before the checkpoint; they come without a message. */
	void ExpectTrucks(const int32 Trucks) { M_ExpectedTrucks = Trucks; }
	/** @brief Compares the state and the map with the last call. */
	void Watch(const FWarsawState& State, const FWarsawTalkFacts& Facts);
	/** @brief Somebody else had a message queued that has a late answer. */
	void NoteSaid(FName Group, const FWarsawState& State);
	TArray<FWarsawSaying> TakeDue(float Clock);

	/** @return The message that belongs directly behind this one, or None. */
	static FName GetFollowUp(FName Group, const FWarsawState& State);
	static FName ForPocket(const TCHAR* Start, EWarsawPocket Pocket);

private:
	struct FDue
	{
		FWarsawSaying Saying;
		float Clock = 0.f;
	};

	struct FRaid
	{
		// Clock at which it left.
		float LeftAt = 0.f;
		// At its goal since then. More than that means the raid is there.
		int32 FewestAtGoal = 0;
	};

	void Say(const TCHAR* Group, float DelaySeconds = 0.f);
	void SayForPocket(const TCHAR* Start, EWarsawPocket Pocket, int32 Number = 0);
	void Hear_Convoy(const FWarsawEvent& Event, const FWarsawState& State);
	void Hear_Raid(const FWarsawEvent& Event, const FWarsawState& State);
	void Hear_Site(EWarsawSite Site);
	void Hear_Silo(int32 Silo);
	void Watch_Praga(const FWarsawState& State, const FWarsawTalkFacts& Facts);
	void Watch_Trucks(const FWarsawState& State, const FWarsawTalkFacts& Facts);
	void Watch_NewTruck(const FWarsawState& State, EWarsawPocket Pocket);
	void Watch_Convoys(const FWarsawState& State, const FWarsawTalkFacts& Facts);
	void Watch_Pockets(const FWarsawState& State);
	void Watch_Food(const FWarsawState& State, EWarsawPocket Pocket);
	void Watch_Raids(const FWarsawState& State, const FWarsawTalkFacts& Facts);
	void Watch_Trust(const FWarsawState& State);
	void Watch_Citadel(const FWarsawState& State);

	FWarsawNumbers M_Numbers;
	FWarsawState M_LastState;
	FWarsawTalkFacts M_LastFacts;
	TArray<FDue> M_Due;
	// Clock of the call that runs now.
	float M_Clock = 0.f;

	// Raids that have not reached their goal.
	TMap<EWarsawRaidTarget, FRaid> M_Raids;
	bool M_HasSaidHungry[FWarsawState::PocketCount] = {};
	bool M_HasSaidStarving[FWarsawState::PocketCount] = {};
	int32 M_TrucksCaptured = 0;
	int32 M_CapturedSinceConvoy = 0;
	int32 M_ExpectedTrucks = 0;
	// The convoy the weigh station announced; it leaves without a second message.
	int32 M_ForetoldConvoy = 0;
	bool bM_HasMadeContact = false;
	bool bM_HasReminded = false;
	bool bM_HasConvoyTruck = false;
	bool bM_AreConvoysOver = false;
};
