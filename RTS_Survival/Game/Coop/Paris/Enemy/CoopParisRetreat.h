// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "UObject/WeakObjectPtr.h"

class AActor;
class ACoopParisEnemyController;

/**
 * @brief Ends the Soviet side: stops everything that makes units and drives the living ones off the map. It keeps
 * watching, because a unit that was still loading or in the air can appear later; that one leaves as well.
 */
struct FCoopParisRetreat
{
	void Begin(ACoopParisEnemyController& Controller, const FVector& Destination);

	/** Call once a second after Begin. */
	void Step(ACoopParisEnemyController& Controller);

	bool GetHasBegun() const { return bM_HasBegun; }
	int32 GetRemovedUnits() const { return M_RemovedUnits; }

	/** @return Whether a unit that stands this far from the way out, this long after it was told to go, disappears. */
	static bool GetMustRemove(double DistanceCm, double SecondsSinceSeen);

private:
	struct FLeaver
	{
		double SeenAt = 0.0;
		// Unset until the first order.
		TOptional<double> OrderedAt;
	};

	/** Safe to repeat: callbacks that were under way can start a producer again. */
	static void StopProducers(ACoopParisEnemyController& Controller);
	static void StopBuilding(const AActor& Building);
	/** @return Whether the order cost a path search. */
	bool SendOff(AActor& Unit, FLeaver& Leaver, double Now) const;

	TMap<TWeakObjectPtr<AActor>, FLeaver> M_Leavers;
	FVector M_Destination = FVector::ZeroVector;
	int32 M_RemovedUnits = 0;
	bool bM_HasBegun = false;
};
