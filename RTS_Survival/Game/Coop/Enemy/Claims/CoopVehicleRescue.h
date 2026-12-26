#pragma once

#include "CoreMinimal.h"

class AActor;
class AEnemyBattalionMuster;
class ATankMaster;
class UWorld;

/** @brief Keeps co-op attackers on ground that leads somewhere. Needed because a new order alone never frees a tank. */
struct FCoopVehicleRescue
{
	/**
	 * @brief Puts a tank that stands still back on its way.
	 * @param Tank The tank; it is moved only to its own navmesh, clear of other hulls.
	 * @param Goal Next point of its route.
	 * @param bStepOn Whether it may also be moved along a way that is open. Without this only a dead end counts.
	 * @param Try How often it was sent on from here; later tries look at other places.
	 * @return What was done, for the log.
	 */
	static const TCHAR* Free(ATankMaster& Tank, const FVector& Goal, bool bStepOn, int32 Try);

	/**
	 * @brief Puts a tank out of a river or pit on the nearest bank from where the goal can be reached.
	 * @param Tank The tank; it is moved only to its own navmesh, clear of other hulls.
	 * @param Goal A place the bank must lead to, like the base it attacks.
	 * @param MinHeight The bank must lie higher than this.
	 * @param Try How often this was tried from here; later tries look at other places.
	 * @return Whether it was moved.
	 */
	static bool LiftOut(ATankMaster& Tank, const FVector& Goal, double MinHeight, int32 Try);

	/**
	 * @brief At the train station the way out runs between dug-in guards and the yard wall. Attackers turned into the
	 * guards there and stood for a minute.
	 */
	static void KeepClearOfParked(const AActor& Unit);

	/** @brief Puts a physically driven vehicle somewhere else, with its simulated bodies. */
	static bool Move(AActor& Vehicle, const FVector& Location, const FRotator& Rotation);

	/**
	 * @brief Finds a place for the next battalion tank. The spread around a spawn point can lie in the harbour basin.
	 * @param Muster Where the tanks appear and gather.
	 * @return Ground with a way to the muster, or the plain next spawn place if there is none.
	 */
	static FVector FindMusterSpawn(AEnemyBattalionMuster& Muster);
};
