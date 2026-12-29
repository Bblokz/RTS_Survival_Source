// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "CoopParisShaftGuard.h"
#include "CoopParisSnapshot.h"
#include "RTS_Survival/Game/Coop/Paris/Enemy/CoopParisClosedGround.h"
#include "RTS_Survival/Game/Coop/Paris/Metro/CoopParisMetro.h"
#include "RTS_Survival/Game/Coop/Paris/Rules/CoopParisRules.h"
#include "RTS_Survival/Game/Coop/Paris/Speech/CoopParisBridgeWatch.h"
#include "RTS_Survival/Game/Coop/Paris/Speech/CoopParisSpeech.h"

class ACoopParisEnemyController;
class ACoopParisStatus;
class FCoopArrivalDirector;
class UCoopBerlinArrival;
class UCoopParisData;
class UCoopParisFilms;
class UCoopParisGifts;
class UPurpleDeathGrowthSubsystem;
class USkirmishMapDefinition;
struct FCoopParisMap;
struct FRTSMatchStart;

/** What the host works with; the director owns all of it and outlives the host. */
struct FCoopParisHostParts
{
	TWeakObjectPtr<UWorld> World;
	TWeakObjectPtr<UCoopParisData> Data;
	TWeakObjectPtr<UCoopBerlinArrival> ArrivalUnits;
	TWeakObjectPtr<ACoopParisStatus> Status;
	TWeakObjectPtr<UCoopParisFilms> Films;
	TWeakObjectPtr<UCoopParisGifts> Gifts;
	TWeakObjectPtr<UPurpleDeathGrowthSubsystem> Growth;
	// The start positions that the Soviet AI reads.
	TWeakObjectPtr<USkirmishMapDefinition> Definition;
	const FCoopParisMap* Map = nullptr;
};

/**
 * @brief The host's side of the match: looks at the world, lets FCoopParisRules decide, and carries the decisions out.
 * Everything the players see leaves through the status actor.
 */
class FCoopParisHost
{
public:
	~FCoopParisHost();

	/** @return False when the match cannot start; the status then says so on both screens. */
	bool Start(const FCoopParisHostParts& Parts, FRTSMatchStart& Match);
	void Step(FRTSMatchStart& Match, int64 Now);

	/** Ends a running match because the host leaves. */
	void Abandon();
	bool GetIsOver() const { return M_Snapshot.GetIsOver(); }

	const FCoopParisRules& GetRules() const { return M_Rules; }
	ACoopParisEnemyController* GetEnemy() const { return M_Enemy.Get(); }
	const FCoopArrivalDirector* GetArrival() const { return M_Arrival.Get(); }
	/** Tests: takes this many points from the hold at the next step. */
	void DrainHold(const double Points) { M_DrainedPoints += Points; }

private:
	struct FHeadquartersWatch
	{
		float Health = 1.f;
		int64 AttackedUntil = 0;
		// Where it stood last, for the film of its end.
		TOptional<FVector> Location;
	};

	// Health of a nest at the last look; it tells when somebody hurt it.
	struct FNestWatch
	{
		float Health = 0.f;
		float Most = 0.f;
	};

	bool GetHasParts() const;
	bool StartArrival(int64 Now);
	void StepArrival(FRTSMatchStart& Match, int64 Now);
	void StartEnemy();
	void ApplyDifficulty() const;
	void ShareStarts() const;

	void Observe(int64 Now);
	void ObserveCrowns();
	void ObserveHeadquarters(int64 Now);
	void ObserveEnemy(int64 Now);

	FCoopParisFacts MakeFacts(int64 Now) const;
	void Execute(const FCoopParisOrder& Order, int64 Now);
	void WarnNest(ECoopParisCrown Crown) const;
	void BurstNest(ECoopParisCrown Crown);
	/** Opens the nests whose moment in the film has come. */
	void OpenBurstNests(int64 Now);
	void OpenHeart(int64 Now);
	void OpenArtery(ECoopParisCrown Crown) const;
	void OnGrowthKilled(FName Id, int32 KillerPlayer);
	void RequestEndFilm() const;
	bool GetHasReached(ECoopParisFilm Film, int64 OffsetMs, int64 Now) const;

	void RememberFilms(int64 Now);
	void StepEnd(FRTSMatchStart& Match);
	void Publish(int64 Now);
	void PublishSurge(int64 Now);
	uint8 GetGrowthPercent(FName Id) const;
	/** @return How many living root spines feed this nest. */
	uint8 CountRoots(FName NestId) const;
	bool GetHasHazmatInfantry() const;
	void FillGrowthFacts(FCoopParisSpeechFacts& Facts) const;
	/** @return The player whose units hurt this nest since the last call, as a mask; 0 for nobody and for the Soviets. */
	uint8 TakeNestHitter(ECoopParisCrown Crown);
	void Speak(int64 Now);
	void Stop(const FString& Reason);

	FCoopParisHostParts M_Parts;
	FCoopParisRules M_Rules;
	FCoopParisMetro M_Metro;
	FCoopParisSpeech M_Speech;
	FCoopParisBridgeWatch M_BridgeWatch;
	FCoopParisShaftGuard M_ShaftGuard;
	FCoopParisClosedGround M_ClosedGround;
	FCoopParisSnapshot M_Snapshot;
	TSharedPtr<FCoopArrivalDirector> M_Arrival;
	TWeakObjectPtr<ACoopParisEnemyController> M_Enemy;
	FHeadquartersWatch M_Headquarters[2];
	FNestWatch M_NestWatches[CoopParis::CrownCount];
	FDelegateHandle M_KilledHandle;
	FDelegateHandle M_SpawnedHandle;

	// Nests that have burst for the rules and wait for the moment of the film.
	TArray<ECoopParisCrown> M_WaitingBursts;
	ECoopParisFilm M_TurnFilm = ECoopParisFilm::None;
	int64 M_NextObserveAt = 0;
	int64 M_NextEnemyAt = 0;
	int64 M_OpeningOverAt = 0;
	int64 M_TurnOverAt = 0;
	int64 M_BreakOverAt = 0;
	int64 M_HeartOpenedAt = 0;
	double M_DrainedPoints = 0.0;
	int32 M_NestsOpened = 0;
	uint8 M_DeadNests = 0;
	uint8 M_CutArteries = 0;
	uint8 M_GrowthNear = 0;
	bool bM_IsHeartDead = false;
	bool bM_HasStartedEnemy = false;
};
