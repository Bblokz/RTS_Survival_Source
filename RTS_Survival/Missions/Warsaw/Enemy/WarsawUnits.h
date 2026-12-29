// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Templates/Function.h"
#include "UObject/SoftObjectPtr.h"

class AActor;
class ACPPTurretsMaster;
class AWarsawDirector;
class UWorld;
struct FEnemyPlacementUnit;

/** @brief Making, finding out about and removing units the mission commands itself (Harvest groups and Poles). */
namespace WarsawUnits
{
	// Gets null when the unit could not be made.
	using FOnArrived = TFunction<void(AActor*)>;

	/**
	 * @brief Asks the unit spawner for a Harvest unit; the enemy director picks the exact version.
	 * @param Owner The answer is dropped when it is gone.
	 * @param Place Ground under the unit, used as given.
	 */
	void RequestHarvest(const AWarsawDirector& Director, UObject& Owner, const FEnemyPlacementUnit& Unit,
	                    const FVector& Place, float Yaw, FOnArrived OnArrived);

	/** @brief Loads an exact class and makes it for a player, for units that are no training option (pits, Poles). */
	void RequestClass(UObject& Owner, const TSoftClassPtr<AActor>& Class, const FTransform& Transform, int32 Player,
	                  FOnArrived OnArrived);

	bool GetIsLiving(AActor* Unit);
	/** @return False while a squad still loads its soldiers: it refuses orders until then. */
	bool GetIsReady(AActor& Unit);

	/**
	 * @brief Hides the units of the Harvest from their first moment on, until the fog shows them. The fog takes a new unit in only
	 * after some seconds; before that it would stand in the last picture that the tactical map takes of the ground, for good.
	 * Does nothing without a picture, where no fog could show them again.
	 */
	void HideUntilSeen(const UWorld& World);
	void HideUntilSeen(AActor& Unit);
	/**
	 * @brief Leaves the units of the Harvest out of the picture that the tactical map takes of the ground, or lets them in again.
	 * The opening film lifts the fog over all its places at once, so the fog alone does not keep them out. The player's own view
	 * does not change.
	 */
	void SetInMapPicture(const UWorld& World, bool bIsIn);
	bool GetIsFighting(const AActor& Unit);
	bool GetIsIdle(AActor& Unit);
	/** @return True while a tank stands behind its dug wall or builds it. */
	bool GetIsDugIn(AActor& Unit);

	/** @return Where the hull of a vehicle or the gun of a crew points, in degrees. */
	double GetFacing(AActor& Unit);

	/** @return The place on the navmesh near it, or the place itself. */
	FVector Project(const UObject& Context, const FVector& Place);

	/** @return True in the first seconds of a map, while the navmesh is still built: units made now would find no way. */
	bool GetIsGroundUnfinished(const UObject& Context);

	/**
	 * @return The nearest place within 10 m whose surroundings can be walked in every direction, so that the soldiers of a
	 * squad and the guards of a gun do not appear in a wall. The best place found when none is quite free.
	 */
	FVector FindRoom(const UObject& Context, const FVector& Place);
	/** @brief The same with more ground around it: beside a gun and its crew stand guards. */
	FVector FindGunRoom(const UObject& Context, const FVector& Place);
	/**
	 * @param Reach The place must have a way to here; else the answer is Reach itself. At the edge of the map lie scraps of
	 * navmesh that lead nowhere.
	 */
	FVector FindRoomWithWay(const UObject& Context, const FVector& Place, const FVector& Reach);

	/** @brief Once a squad is complete, puts every soldier who stands off the navmesh on ground from where he reaches the others. */
	void PutOnWalkableGround(AActor& Unit);
	/** @param Reach The soldiers must have a way to here, for example the road their convoy takes. */
	void PutOnWalkableGround(AActor& Unit, const FVector& Reach);

	/** @brief The skirmish AI must not order this unit, and the player sees it only once a unit does. */
	void TakeForMission(AActor& Unit);
	/** @param bGoesAfterEnemies True: leaves its place for enemies it notices. False: fights what comes in range. */
	void SetStance(AActor& Unit, bool bGoesAfterEnemies);
	/** @brief The player cannot select the unit. Call it every step: a squad makes its soldiers selectable again. */
	void KeepFromPlayer(AActor& Unit);

	/** @brief Takes the unit off the map without a death, its soldiers, gun and dug wall with it. */
	void Remove(AActor& Unit);

	/** @return Every turret of a pit, vehicle or team weapon squad. */
	TArray<ACPPTurretsMaster*> GetTurrets(AActor& Unit);
}
