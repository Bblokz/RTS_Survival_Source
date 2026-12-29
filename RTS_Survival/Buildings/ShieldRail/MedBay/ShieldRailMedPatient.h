// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/WeakObjectPtr.h"

class ASquadController;
class ASquadUnit;

/** Questions about the soldiers of a squad. */
namespace ShieldRailMedSquad
{
	/** @return Every soldier who is alive. */
	TArray<ASquadUnit*> GetLiving(const ASquadController& Squad);
	/** @param Share Of the health of one soldier; a squad with a man below it counts as hurt. */
	bool GetIsHurt(const ASquadController& Squad, double Share);
	/** @return Whether everybody who is alive has his full health. Lost men do not count. */
	bool GetIsWhole(const ASquadController& Squad);
	void Heal(const ASquadController& Squad, float HealthPerSoldier);
	/** @return Whether it sits in a bunker, a house or a vehicle. */
	bool GetIsInCargo(const ASquadController& Squad);
	FVector GetMiddle(const ASquadController& Squad);
}

/**
 * @brief One squad that the med bay has sent somewhere. Knows whether that is still its last order, and holds the squad on its
 * places without automatic cover or chases; Free gives both back. The soldiers stay ordinary soldiers all the time: any other
 * order makes them walk off.
 */
class FShieldRailMedPatient
{
public:
	/**
	 * @brief Sends every soldier to a place of his own.
	 * @param Places In the world, at least one for every living soldier. A squad with a team weapon goes to Middle instead.
	 * @param Facing Of the soldiers once they stand there.
	 * @return False when the squad does not take a move order now.
	 */
	bool Send(ASquadController& Squad, const TArray<FVector>& Places, const FVector& Middle, const FVector& Facing);
	/** Keeps it on its places. */
	void Hold();
	/** Gives back what Hold changed. A stance the player has chosen meanwhile stays. */
	void Free();
	/** Free, and forgets the squad. */
	void Reset();

	ASquadController* GetSquad() const { return M_Squad.Get(); }
	bool GetIsAlive() const;
	/** @return Whether the squad got no other order since Send. */
	bool GetIsOrderOurs() const;
	/** @return Whether the squad has stopped walking. */
	bool GetHasStopped() const;
	/** @return Whether every living soldier stands on his place. */
	bool GetIsInPlace(double Tolerance) const;
	/** @return Whether somebody joined the squad who has no place. */
	bool GetHasNewcomer() const;
	bool GetHasTeamWeapon() const;
	double GetSentAt() const { return M_SentAt; }
	/** @return Where the squad was when it was sent. */
	const FVector& GetCameFrom() const { return M_CameFrom; }

private:
	TWeakObjectPtr<ASquadController> M_Squad;
	TArray<TPair<TWeakObjectPtr<ASquadUnit>, FVector>> M_Places;
	FVector M_Middle = FVector::ZeroVector;
	FVector M_CameFrom = FVector::ZeroVector;
	// Of the move order the bay gave; every other order counts on.
	uint64 M_OrderSerial = 0;
	double M_SentAt = 0.0;
	bool bM_IsHeld = false;
	bool bM_WasAggressive = false;
	bool bM_WasCoverBlocked = false;
};
