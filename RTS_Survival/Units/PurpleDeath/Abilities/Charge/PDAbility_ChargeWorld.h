// Copyright (C) Bas Blokzijl - All rights reserved.
// What the Charge asks the map: how far the Ram can rush and where a struck vehicle can land.

#pragma once

#include "CoreMinimal.h"
#include "PDAbility_ChargeRules.h"

class AActor;
class ATankMaster;

namespace PDAbilityChargeWorld
{
	/** @return The ground rectangle of the hull of a vehicle whose actor has this transform. */
	FPDRamRect GetHullRectAt(const ATankMaster& Vehicle, const FTransform& At);

	/** @return Where the hull is now; for one that rolls, where it will land. */
	FPDRamRect GetTakenRect(const ATankMaster& Vehicle);

	/** @return False when there is no ground within a few metres above and below the place. */
	bool TraceGround(const AActor& Asker, const FVector& Place, FVector& OutPoint, FVector& OutNormal);

	/**
	 * @return How far the Ram can rush straight on before a wall, a house, a drop or ground it cannot drive on. Vehicles
	 * do not count here; they are struck on the way.
	 */
	float GetClearRushCm(ATankMaster& Ram, const FVector& Direction, float WantedCm);

	/**
	 * @brief Chooses, before anything moves, where a struck vehicle lands: on its own navmesh, hull free of vehicles,
	 * soldiers and obstacles, on the ground, with no wall between.
	 * @param RushDirection Flat and normalized.
	 * @param Way Ground the Ram still crosses; a landing keeps out of it when it can.
	 * @return False when nothing fits: the vehicle stays.
	 */
	bool FindRollPath(ATankMaster& Victim, const ATankMaster& Ram, const FVector& RushDirection, const FPDRamRect& Way,
	                  FPDRamRollPath& OutPath);
}
