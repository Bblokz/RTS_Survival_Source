// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Game/Coop/Paris/Enemy/CoopParisEnemyPlan.h"

class ACoopParisEnemyController;

/**
 * @brief Raids of equal strength on both player bases, so that one player is not left alone while the other fights. The
 * skirmish waves cannot do this: they go to the nearest base they know and turn round when they meet an army.
 */
class FCoopParisRaids
{
public:
	/** @param Targets The bases of player 1 (south) and 2 (north). @param FirstSeconds Wait before the first raid. */
	void Start(const ACoopParisEnemyController& Controller, const FVector (&Targets)[2], float FirstSeconds,
	           float NorthDelaySeconds);

	/** Call once a second. */
	void Step(ACoopParisEnemyController& Controller, const FCoopParisEnemyPace& Pace, const FCoopParisEnemyPlaces& Places);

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

	/** Free units of the base go first, fresh ones fill the raid up. */
	void Send(ACoopParisEnemyController& Controller, const FCoopParisEnemyPlaces& Places, int32 Bank, int32 Units);
	/** Sends idle raiders on, and gives those that have had their time to the army of the base. */
	void KeepGoing(ACoopParisEnemyController& Controller, int32 Bank);

	FVector M_Targets[2] = {FVector::ZeroVector, FVector::ZeroVector};
	double M_NextRaid[2] = {0.0, 0.0};
	double M_NextCheck = 0.0;
	TArray<FRaider> M_Raiders[2];
	bool bM_IsRunning = false;
};
