// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "CoreMinimal.h"
#include "CoopParisAttackWatch.h"
#include "CoopParisRaidWatch.h"
#include "CoopParisBlindAttack.h"
#include "CoopParisFactoryWatch.h"
#include "CoopParisHeartStorm.h"
#include "CoopParisLossWatch.h"
#include "CoopParisNestStorm.h"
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
		Rescue,
		// Stays at home and repairs the tanks there.
		Mechanic
	};

	/** One goal of a side: a place to fight for, or something to shoot. */
	struct FGoal
	{
		FString Name;
		FVector Place = FVector::ZeroVector;
		TWeakObjectPtr<AActor> Target;
		// Units stop this far from the place: outside the growth when they still have to find a nest.
		double StandCm = 700.0;
		// Set for a nest and its roots, with the place of the nest.
		TOptional<FVector> Nest;
		// A place to fire from: driven to without stopping for anything on the way.
		bool bIsPlainMove = false;
		// The mother nest, seen or not.
		bool bIsHeart = false;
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
		// On the way out of the growth, which was about to take it.
		bool bIsLeaving = false;
		// One of the group that attacks a nest together.
		bool bIsInStorm = false;
		// A tank that goes home until it is repaired.
		bool bIsMending = false;
		// Called home because the headquarters is under fire.
		bool bDefendsHome = false;
		// Where it shoots from in the attack on a nest, and at what.
		TOptional<FVector> FirePlace;
		TWeakObjectPtr<AActor> FireTarget;
		// It has reached that place and got its attack order there.
		bool bHasOpenedFire = false;
		// The last wave against the mother nest that it belonged to.
		int32 HeartWave = 0;
	};

	/** A unit with the goal it would get for itself. */
	struct FPlan
	{
		AActor* Unit = nullptr;
		FSoldierJob* Job = nullptr;
		FGoal Goal;
		int32 Index = 0;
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
		FCoopParisNestStorm Storm;
		// Where its units wait before they attack the mother nest, how many are ready, and the wave they were chosen for.
		TOptional<FVector> HeartGathering;
		FCoopParisHeartCount HeartCount;
		int32 HeartWave = 0;
		float HomeHealth = 1.f;
		// Zero while nothing has hit the headquarters.
		double HomeHitAt = 0.0;
		bool bIsHomeAlarmed = false;
	};

	void Command(UWorld& World, const UCoopParisDirector& Director, uint8 Player);
	/** @brief The units of a side with their own goals; mechanics get their orders here. */
	TArray<FPlan> MakePlans(const UWorld& World, const UCoopParisDirector& Director, uint8 Player);
	/** @brief Changes the goals of all units that would attack a nest, so that they do it together. */
	void StepStorm(UWorld& World, const FVector& Home, uint8 Player, TArray<FPlan>& Plans);
	static FCoopParisStormCount CountStorm(const FCoopParisNestStorm& Storm, const FVector& Home, const TArray<FPlan>& Plans);
	/** @brief Gives the first attack on the crown of this side to the test of orders that end out of sight, if it is asked for. */
	void StepBlindAttack(const UWorld& World, const UCoopParisDirector& Director, uint8 Player, const TArray<FPlan>& Plans);
	/** @brief Who belongs to the group from now on. */
	static void ChooseStormUnits(const FCoopParisNestStorm& Storm, ECoopParisStormStage Before, const FVector& Home,
	                             const TArray<FPlan>& Plans);
	static FGoal GetStormGoal(const FCoopParisNestStorm& Storm, const FVector& Home, const FPlan& Plan);
	/** @brief Gives every tank of the attack a place side by side with the others, from which it can hit the target. */
	void ChooseFirePlaces(const UWorld& World, const FCoopParisNestStorm& Storm, uint8 Player, const TArray<FPlan>& Plans) const;
	/** @brief The way to its fire place, or the target once it stands there. */
	static FGoal GetFireGoal(const FPlan& Plan);
	/** @return Whether both sides attack the mother nest together: -ParisHeartStorm. */
	static bool GetGathersForHeart();
	/** @brief Changes the goals of all units that would attack the mother nest, so that both sides do it at the same time. */
	void StepHeartStorm(UWorld& World, const FVector& Home, uint8 Player, TArray<FPlan>& Plans);
	/** @return The mother nest while it can be hurt, else null. */
	AActor* FindOpenHeart(const UWorld& World) const;
	/** @brief Begins or ends a wave; the host's side does it for both, so that both choose their units in the same step. */
	void StepHeartWave(const FVector& Heart);
	FCoopParisHeartCount CountHeart(const FSide& Side, const FVector& Heart, const TArray<FPlan>& Plans) const;
	bool GetIsInHeartWave(const FSoldierJob& Job) const;
	void ChooseHeartWave(const UWorld& World, const AActor& Heart, uint8 Player, const TArray<FPlan>& Plans);
	/** @return Places with a clear line to the mother nest that the other side does not use. */
	TArray<FVector> FindHeartFirePlaces(const UWorld& World, const AActor& Heart, uint8 Player, int32 Count) const;
	FGoal GetHeartGoal(const FSide& Side, const FVector& Home, const FPlan& Plan) const;
	/**
	 * @brief Pulls a tank out in time for its way out, and keeps it outside until its clock has run back.
	 * @return Whether the unit is on its way out or rests there, and gets no other order.
	 */
	bool GetIsLeavingHeart(const UWorld& World, AActor& Unit, FSoldierJob& Job, uint8 Player) const;
	/** @brief Calls the nearest units home while something hits the headquarters, as a player would. */
	void StepHomeGuard(const UWorld& World, const FVector& Home, uint8 Player);
	void ChooseHomeGuards(const FVector& Home, uint8 Player);
	/** @return The nearest Soviets that the side can see at its headquarters, or the headquarters itself. */
	static FGoal FindHomeGoal(const UWorld& World, const FVector& Home, uint8 Player);
	/** @brief Orders a squad that can repair to the most damaged tank at home. */
	void CommandMechanic(AActor& Squad, FSoldierJob& Job, const FVector& Home, uint8 Player);
	/** @return Whether the side has nobody left who repairs. */
	bool GetNeedsMechanic(uint8 Player) const;
	/** @return Whether a nest waits for more tanks than the side has. */
	bool GetNeedsTanks(uint8 Player) const;
	/** @return Whether this side never pulls a vehicle out of the growth: -ParisCareless=north or south. */
	static bool GetIsCareless(uint8 Player);
	/**
	 * @brief A player pulls a vehicle back before the growth takes it, until it is well clear.
	 * @return Whether the unit is on its way out and gets no other order.
	 */
	static bool GetIsLeavingGrowth(const UWorld& World, AActor& Unit, FSoldierJob& Job, const FVector& Home);
	void EnlistUnits(const UWorld& World, uint8 Player);
	void Recruit(UWorld& World, uint8 Player);
	FGoal ChooseGoal(const UWorld& World, const UCoopParisDirector& Director, uint8 Player, EJob Job) const;
	/** @return False when no part of the growth can be shot at now. */
	bool TryFindGrowth(const UWorld& World, const UCoopParisDirector& Director, const FVector& From, FGoal& OutGoal) const;
	static int32 Order(AActor& Unit, const FGoal& Goal, EJob Job, int32 Index);
	void WatchMatch(const UWorld& World, const UCoopParisDirector& Director);
	void WatchContact(const UWorld& World, const UCoopParisDirector& Director);
	void WatchTick(UWorld& World, const FCoopParisSnapshot& Snapshot);
	/** @brief Profiles the whole match into a CSV file and logs every slow frame, so that its cause can be looked up. */
	void WatchSlowFrames(UWorld& World, const FCoopParisSnapshot& Snapshot, double BusyMs);
	void WatchCrowns(const FCoopParisSnapshot& Snapshot, float DeltaTime);
	/** One block of totals: crowns, losses and frame times. */
	void ReportTotals(const UWorld& World);
	/** @brief What the refinery has given the Soviets so far; all balance before it was measured without one. */
	void ReportSovietEconomy(const UWorld& World) const;
	void ReleaseGroup(uint8 Player);
	/** Where units go that their own crown can spare. */
	ECoopParisCrown ChooseCrownAway(const FCoopParisSnapshot& Snapshot, uint8 Player) const;
	void RecordDamage(const FMapTestDamageReport& Report);
	void ReportGrowthDamage();
	/** One line per side with where its units are and what they do. */
	void WatchUnits(uint8 Player) const;

	FSide M_Sides[2];
	FCoopParisHeartStorm M_HeartStorm;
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
	bool bM_IsProfiling = false;
	bool bM_HasProfiled = false;
	double M_NextTotals = 0.0;
	double M_DrainStartedAt = 0.0;
	double M_DrainEndedAt = 0.0;
	FCrownTime M_CrownTimes[CoopParis::CrownCount];
	FLosses M_Losses[FGrowthDamage::PlayerSlots];
	FCoopParisLossWatch M_LossWatch;
	FCoopParisStandWatch M_StandWatch;
	FCoopParisAttackWatch M_AttackWatch;
	FCoopParisRaidWatch M_RaidWatch;
	FCoopParisFactoryWatch M_FactoryWatch;
	FCoopParisBlindAttack M_BlindAttack;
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
