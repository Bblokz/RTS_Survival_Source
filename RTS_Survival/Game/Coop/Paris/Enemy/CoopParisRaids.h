// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "UObject/WeakObjectPtr.h"
#include "UObject/WeakObjectPtrTemplates.h"
#include "RTS_Survival/Game/Coop/Paris/Enemy/CoopParisEnemyPlan.h"

class ACoopParisEnemyController;

/**
 * @brief Raids of equal strength on both player bases, so that one player is not left alone while the other fights. The
 * skirmish waves cannot do this: they go to the nearest base they know and turn round when they meet an army.
 */
class FCoopParisRaids
{
public:
	static constexpr int32 Banks = 2;
	/** A raider this near to its base has arrived and gets no more orders. */
	static constexpr double ArrivedCm = 4000.0;

	/** @param Targets The bases of player 1 (south) and 2 (north). @param FirstSeconds Wait before the first raid. */
	void Start(const ACoopParisEnemyController& Controller, const FVector (&Targets)[2], float FirstSeconds,
	           float NorthDelaySeconds);

	/** Call once a second. */
	void Step(ACoopParisEnemyController& Controller, const FCoopParisEnemyPace& Pace, const FCoopParisEnemyPlaces& Places);

	/**
	 * @brief A raid beside the usual ones, never larger than they are.
	 * @param Spared The crown that is not attacked; its owner gets the raid. For the Tower the two bases take turns.
	 * @return False when nobody left.
	 */
	bool TrySendExtra(ACoopParisEnemyController& Controller, const FCoopParisEnemyPace& Pace, const FCoopParisEnemyPlaces& Places,
	                  ECoopParisCrown Spared);

	/** @return 0 for the south, 1 for the north: the base that an extra raid goes to. */
	static int32 GetExtraBank(ECoopParisCrown Spared, int32 ExtraRaids);

	/** @return The raiders that are out for this base, dead ones included until the next check. */
	TArray<TWeakObjectPtr<AActor>> GetRaiders(int32 Bank) const;
	const FVector& GetTarget(const int32 Bank) const { return M_Targets[Bank]; }

	/** The retreat takes every unit along. */
	void Dismiss();

	/** For the callback of the spawner. @param Bank 0 for the south, 1 for the north. */
	void AddUnit(ACoopParisEnemyController& Controller, int32 Bank, AActor& Unit);

private:
	struct FRaider
	{
		TWeakObjectPtr<AActor> Unit;
		double LeavesPoolAt = 0.0;
	};

	/** @brief Free units of the base go first, fresh ones fill the raid up. @return How many leave or are on their way. */
	int32 Send(ACoopParisEnemyController& Controller, const FCoopParisEnemyPlaces& Places, int32 Bank, int32 Units);
	/** Sends idle raiders on, and gives those that have had their time to the army of the base. */
	void KeepGoing(ACoopParisEnemyController& Controller, int32 Bank);

	FVector M_Targets[2] = {FVector::ZeroVector, FVector::ZeroVector};
	double M_NextRaid[2] = {0.0, 0.0};
	double M_LastRaid[2] = {0.0, 0.0};
	int32 M_ExtraRaids = 0;
	double M_NextCheck = 0.0;
	TArray<FRaider> M_Raiders[2];
	bool bM_IsRunning = false;
};
