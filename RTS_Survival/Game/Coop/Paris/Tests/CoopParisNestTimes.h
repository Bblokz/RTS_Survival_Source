// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "CoreMinimal.h"
#include "UObject/WeakObjectPtr.h"
#include "UObject/WeakObjectPtrTemplates.h"

class AActor;
class APurpleDeathTarget;
class ASquadUnit;
class UCoopParisDirector;
struct FMapTestDamageReport;

/**
 * @brief Times how long one unit alone needs for a living nest (-RTSParisTest=NestTimes), on the host: a flamethrower squad, a
 * flame tank and a Panzer IV, twice each, every time from another side. Each starts inside the range of its shortest weapon,
 * because units stop at the range of their longest one and a flame tank then only fires its machine guns. The second time the
 * squad walks in from outside the growth, as a player would send it.
 * Logs RTS_PARIS_NEST; the WAR_HURT lines between start and end name the weapons (Tools/ParisMap/mission/nest_times.py).
 */
class FCoopParisNestTimes
{
public:
	FCoopParisNestTimes() = default;
	~FCoopParisNestTimes();
	FCoopParisNestTimes(const FCoopParisNestTimes&) = delete;
	FCoopParisNestTimes& operator=(const FCoopParisNestTimes&) = delete;

	void Step(UWorld& World, const UCoopParisDirector& Director, double Seconds);
	/** @return Whether every unit has had its turns and each of them brought the nest down in time. */
	bool GetHasPassed() const;

private:
	enum class EStage : uint8
	{
		Clear,
		Order,
		Shoot,
		Done
	};

	void StepClear(UWorld& World, const APurpleDeathTarget& Nest, double Seconds);
	void StepOrder(APurpleDeathTarget& Nest, double Seconds);
	void StepShoot(APurpleDeathTarget& Nest, double Seconds);
	/** Everything else near the nest would shoot at it or at the unit that is timed. */
	void DestroyOthers(const UWorld& World, const FVector& Place) const;
	bool TrySpawnUnit(UWorld& World, const FVector& NestPlace);
	void Listen();
	/** Where each soldier stands and how it is: a squad can fire for minutes and cost the nest nothing. */
	void LogSoldiers(const APurpleDeathTarget& Nest, double Seconds);
	/** Follows both rays of a flamethrower tick: a level one and one that ends a fifth of the range lower. */
	void LogFlame(const FVector& Muzzle, const FVector& Direction, float RangeCm) const;
	void LogDeath(const FMapTestDamageReport& Report) const;
	ASquadUnit* FindSoldierAt(const FVector& Place) const;
	void EndTurn(const APurpleDeathTarget& Nest, double Seconds, bool bIsNestDown);
	int32 CountTurns() const;

	EStage M_Stage = EStage::Clear;
	TWeakObjectPtr<AActor> M_Unit;
	TWeakObjectPtr<APurpleDeathTarget> M_Nest;
	FDelegateHandle M_FlameHandle;
	FDelegateHandle M_DeathHandle;
	int32 M_Turn = 0;
	int32 M_NestsDown = 0;
	// Health of a nest in the match. The timed nest gets twice as much, so it never dies between two turns.
	float M_NestHealth = 0.f;
	double M_StageSeconds = 0.0;
	double M_FirstHitSeconds = 0.0;
	double M_NextOrderSeconds = 0.0;
	double M_NextSoldiersSeconds = 0.0;
};

#endif
