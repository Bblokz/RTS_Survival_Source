// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "CoreMinimal.h"
#include "CoopParisLossWatch.h"
#include "CoopParisStandWatch.h"
#include "RTS_Survival/Game/Coop/Paris/Match/CoopParisSnapshot.h"
#include "RTS_Survival/Units/TeamWeapons/Tests/TeamWeaponStateWatch.h"

class APurpleDeathTarget;
struct FMapTestDamageReport;
class UCoopParisDirector;

/**
 * @brief Two scripted commanders for the long test match (-RTSParisTest=Long), on the host. They only give the orders a
 * player can give: attack-move, move and attack. Nothing is captured or killed by command. Each side gets one new unit
 * every 45 seconds beside its headquarters in place of a player's production, and attacks in groups.
 */
class FCoopParisBots
{
public:
	FCoopParisBots() = default;
	~FCoopParisBots();
	FCoopParisBots(const FCoopParisBots&) = delete;
	FCoopParisBots& operator=(const FCoopParisBots&) = delete;

	void Step(UWorld& World, const UCoopParisDirector& Director, float DeltaTime);
	/** Leaves the nests alive, so that the arteries have to be cut at their weak spots. */
	void SpareNests() { bM_SparesNests = true; }
	/** Lets the units attack nests again. */
	void HuntNests() { bM_SparesNests = false; }

private:
	/** What one unit is there for; it keeps the job for life. */
	enum class EJob : uint8
	{
		Guard,
		Strike,
		Rescue
	};

	/** One goal of a side: a place to fight for, or something to shoot. */
	struct FGoal
	{
		FString Name;
		FVector Place = FVector::ZeroVector;
		TWeakObjectPtr<AActor> Target;
		// Units stop this far from the place: outside the growth when they still have to find a nest.
		double StandCm = 700.0;
	};

	struct FSoldierJob
	{
		EJob Job = EJob::Strike;
		FString Goal;
		FVector Place = FVector::ZeroVector;
		// ECommandQueueError of the last order.
		int32 Answer = 0;
		// Waits at home until the group is complete.
		bool bIsReleased = false;
	};

	/** Health that each player shot off one part of the growth: the growth itself does not know who fired a shell. */
	struct FGrowthDamage
	{
		static constexpr int32 PlayerSlots = 5;
		// By player slot; 0 is damage without a known player.
		float ByPlayer[PlayerSlots] = {};
		bool bIsNews = false;
		bool bIsDead = false;
		double FirstHitAt = 0.0;
	};

	struct FLosses
	{
		int32 Soldiers = 0;
		int32 Vehicles = 0;
		// Vehicles that no weapon killed: the growth, a fire or a wreck.
		int32 VehiclesWithoutShooter = 0;
	};

	/** Seconds that a crown belonged to somebody. */
	struct FCrownTime
	{
		double Players = 0.0;
		double Soviets = 0.0;
		double Swallowed = 0.0;
		int32 Changes = 0;
		bool bWasPlayers = false;
	};

	struct FSide
	{
		TMap<TWeakObjectPtr<AActor>, FSoldierJob> Units;
		int32 Recruits = 0;
		bool bHasContact = false;
		int32 Rescuers = 0;
		bool bHasSetOut = false;
	};

	void Command(UWorld& World, const UCoopParisDirector& Director, uint8 Player);
	void EnlistUnits(const UWorld& World, uint8 Player);
	void Recruit(UWorld& World, uint8 Player);
	FGoal ChooseGoal(const UWorld& World, const UCoopParisDirector& Director, uint8 Player, EJob Job) const;
	/** @return False when no part of the growth can be shot at now. */
	bool TryFindGrowth(const UWorld& World, const UCoopParisDirector& Director, const FVector& From, FGoal& OutGoal) const;
	static int32 Order(AActor& Unit, const FGoal& Goal, EJob Job, int32 Index);
	void WatchMatch(const UWorld& World, const UCoopParisDirector& Director);
	void WatchContact(const UWorld& World, const UCoopParisDirector& Director);
	void WatchTick(UWorld& World, const FCoopParisSnapshot& Snapshot);
	void WatchCrowns(const FCoopParisSnapshot& Snapshot, float DeltaTime);
	/** One block of totals: crowns, losses and frame times. */
	void ReportTotals(const UWorld& World);
	void ReleaseGroup(uint8 Player);
	/** Where units go that their own crown can spare. */
	ECoopParisCrown ChooseCrownAway(const FCoopParisSnapshot& Snapshot, uint8 Player) const;
	void RecordDamage(const FMapTestDamageReport& Report);
	void ReportGrowthDamage();
	/** One line per side with where its units are and what they do. */
	void WatchUnits(uint8 Player) const;

	FSide M_Sides[2];
	double M_Seconds = 0.0;
	double M_NextCommand = 0.0;
	double M_NextRecruit = 0.0;
	double M_NextReport = 0.0;
	double M_NextUnits = 0.0;
	// Work of the game thread since the last report, without the wait for the next frame.
	double M_BusyMs = 0.0;
	double M_LongestMs = 0.0;
	int32 M_Frames = 0;
	bool bM_SparesNests = false;
	bool bM_HasProfiled = false;
	double M_NextTotals = 0.0;
	double M_DrainStartedAt = 0.0;
	double M_DrainEndedAt = 0.0;
	FCrownTime M_CrownTimes[CoopParis::CrownCount];
	FLosses M_Losses[FGrowthDamage::PlayerSlots];
	FCoopParisLossWatch M_LossWatch;
	FCoopParisStandWatch M_StandWatch;
	FTeamWeaponStateWatch M_GunStates;
	// Set with every step; damage arrives between two of them.
	TWeakObjectPtr<const UCoopParisDirector> M_Director;
	// Work per frame of the whole match, and of the time in which nests live.
	TArray<float> M_AllFrames;
	TArray<float> M_GrowthFrames;
	FCoopParisSnapshot M_Last;
	TMap<FString, FGrowthDamage> M_GrowthDamage;
	FDelegateHandle M_DamageHandle;
};

#endif
