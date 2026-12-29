// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Game/Coop/Paris/CoopParisTypes.h"

/** The numbers of the match that the rules need; UCoopParisData fills them for the chosen difficulty. */
struct FCoopParisTuning
{
	double Hold = 800.0;
	// Points per second for two and for three crowns.
	double LossOfTwo = 1.0;
	double LossOfThree = 2.0;
	double LossOfHeadquarters = 200.0;
	// Share of the hold at which each nest wakes.
	double Thresholds[CoopParis::CrownCount] = {0.75, 0.5, 0.25};
	int64 WarningMs = 30000;
	// Nests never burst closer together than this, however fast the hold falls.
	int64 SpacingMs = 60000;
	// Off by default. Points per second for two crowns when one of them only counts because its nest has been open too long.
	bool bDrainsBesideOldNest = false;
	int64 OldNestMs = 240000;
	double LossBesideOldNest = 0.5;
};

/** What the host sees at one moment. Masks hold a bit per ECoopParisCrown. */
struct FCoopParisFacts
{
	// Simulation milliseconds.
	int64 Now = 0;
	// Crowns whose flag belongs to the players, swallowed or not.
	uint8 PlayerFlags = 0;
	uint8 Swallowed = 0;
	uint8 DeadNests = 0;
	uint8 CutArteries = 0;
	uint8 LivingHeadquarters = CoopParis::BothPlayers;
	bool bHasArrived = false;
	// A film holds both screens, so nobody can defend a crown: the hold waits.
	bool bIsFilmRunning = false;
	bool bIsSovietHeadquartersGone = false;
	// The ground under the Tower may break now, and the film of it is over.
	bool bMayOpenHeart = false;
	bool bIsBreakOver = false;
	bool bIsHeartDead = false;
	bool bIsMetroFreed = false;
	// Extra loss since the last step, for tests and cheats.
	double DrainedPoints = 0.0;
};

enum class ECoopParisCommand : uint8
{
	WarnNest,
	BurstNest,
	// The Soviets stop fighting and leave.
	BreakSoviets,
	OpenArtery,
	OpenHeart,
	// Its last artery is cut, so the mother nest can be hurt.
	ExposeHeart,
	LoseMetro,
	Win,
	Lose
};

struct FCoopParisOrder
{
	ECoopParisCommand Command = ECoopParisCommand::WarnNest;
	// The nest or artery that is meant.
	ECoopParisCrown Crown = ECoopParisCrown::Tower;
};

struct FCoopParisNest
{
	ECoopParisNestPhase Phase = ECoopParisNestPhase::Waiting;
	ECoopParisCrown Crown = ECoopParisCrown::Tower;
	// Zero until the hold has passed the threshold of this nest.
	int64 BurstAt = 0;
};

/**
 * @brief The whole course of the match without a world: feed it facts every frame and carry out its orders.
 * It runs on simulation time only, so a pause or a returning guest cannot shift a nest.
 */
class FCoopParisRules
{
public:
	explicit FCoopParisRules(const FCoopParisTuning& Tuning = FCoopParisTuning());

	void Step(const FCoopParisFacts& Facts, TArray<FCoopParisOrder>& OutOrders);

	ECoopParisPhase GetPhase() const { return M_Phase; }
	ECoopParisResult GetResult() const { return M_Result; }
	double GetHold() const { return M_Hold; }
	const FCoopParisTuning& GetTuning() const { return M_Tuning; }
	/** @return Points per second for the crowns of the last step. */
	double GetLoss() const { return M_Loss; }
	/** @return Crowns that count for the players: their flag, and not swallowed. */
	uint8 GetCountedCrowns() const { return M_Counted; }
	/** @param Ordinal 0 for the nest at 75 percent, 2 for the last one. */
	const FCoopParisNest& GetNest(int32 Ordinal) const { return M_Nests[Ordinal]; }
	/** @return Arteries that keep the mother nest safe, or will once it opens. */
	uint8 GetLivingArteries() const;
	bool GetIsHeartExposed() const { return bM_IsHeartExposed; }
	/** @return 1 or 2 for the headquarters that lost the match; 0 while both stand. */
	uint8 GetLostHeadquarters() const { return M_LostHeadquarters; }
	ECoopParisStageState GetStage(ECoopParisStage Stage) const;

	static int32 CountCrowns(uint8 Mask);

private:
	void StepHold(const FCoopParisFacts& Facts, int64 PassedMs);
	/** @return Points per second for the crowns of the players now. */
	double FindLoss(const FCoopParisFacts& Facts) const;
	/** @return Overgrown crowns whose nest has lived so long that the players would wait for ever. */
	uint8 GetCrownsOfOldNests(int64 Now) const;
	void StepNests(const FCoopParisFacts& Facts, TArray<FCoopParisOrder>& OutOrders);
	void ScheduleNests(int64 Now);
	void Warn(FCoopParisNest& Nest, TArray<FCoopParisOrder>& OutOrders);
	void Burst(int32 Ordinal, TArray<FCoopParisOrder>& OutOrders);
	void StepBreak(const FCoopParisFacts& Facts, TArray<FCoopParisOrder>& OutOrders);
	void StepHeart(const FCoopParisFacts& Facts, TArray<FCoopParisOrder>& OutOrders);
	/** @return The unused entrance beside the crown that the players have held longest. */
	ECoopParisCrown PickEntrance() const;
	ECoopParisStageState GetNestStage(int32 Ordinal) const;
	ECoopParisStageState GetMetroStage() const;

	FCoopParisTuning M_Tuning;
	FCoopParisNest M_Nests[CoopParis::CrownCount];
	int64 M_HeldMs[CoopParis::CrownCount] = {};
	double M_Hold = 0.0;
	double M_Loss = 0.0;
	int64 M_Now = 0;
	ECoopParisPhase M_Phase = ECoopParisPhase::Arriving;
	ECoopParisResult M_Result = ECoopParisResult::Running;
	uint8 M_Counted = 0;
	uint8 M_CutArteries = 0;
	uint8 M_LostHeadquarters = 0;
	bool bM_HasStarted = false;
	bool bM_HasTakenHeadquarters = false;
	bool bM_IsHeartOpen = false;
	bool bM_IsHeartExposed = false;
	bool bM_IsMetroFreed = false;
	bool bM_IsMetroLost = false;
};
