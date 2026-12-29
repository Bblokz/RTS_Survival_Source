// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Templates/Function.h"
#include "UObject/SoftObjectPtr.h"

class AActor;
class ACPPTurretsMaster;
class AVelbertDirector;
class UGameUnitManager;
class UWorld;
struct FEnemyPlacementUnit;

/** @brief Making, finding out about and removing units the mission commands itself (Shield groups). */
namespace VelbertUnits
{
	// Gets null when the unit could not be made.
	using FOnArrived = TFunction<void(AActor*)>;

	/**
	 * @brief Asks the unit spawner for a Shield unit; the enemy director picks the exact version.
	 * @param Owner The answer is dropped when it is gone.
	 * @param Place Ground under the unit, used as given.
	 */
	void RequestShield(const AVelbertDirector& Director, UObject& Owner, const FEnemyPlacementUnit& Unit,
	                    const FVector& Place, float Yaw, FOnArrived OnArrived);

	/** @brief Loads an exact class and makes it for a player, for units that are no training option (pits). */
	void RequestClass(UObject& Owner, const TSoftClassPtr<AActor>& Class, const FTransform& Transform, int32 Player,
	                  FOnArrived OnArrived);

	bool GetIsLiving(AActor* Unit);
	/** @return False while a squad still loads its soldiers: it refuses orders until then. */
	bool GetIsReady(AActor& Unit);

	/**
	 * @brief Hides the units of Shield from their first moment on, until the fog shows them. The fog takes a new unit in only
	 * after some seconds; before that it would stand in the last picture that the tactical map takes of the ground, for good.
	 * Does nothing without a picture, where no fog could show them again.
	 */
	void HideUntilSeen(const UWorld& World);
	void HideUntilSeen(AActor& Unit);
	/**
	 * @brief Leaves the units of Shield out of the picture that the tactical map takes of the ground, or lets them in again.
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

	/** @return Where the unit is on its march: for a squad the soldier in the middle of the others, never a place between two parts. */
	FVector GetMarchPlace(AActor& Unit);

	/**
	 * @brief Gives soldiers far from their squad a way of their own. A squad copies the way of its first soldier to all, a little
	 * sideways: beside a ramp one of them stays on the ground below, and every new order sends him against the hill again.
	 * @param Goal Where the squad was just ordered to.
	 * @param FarCm Soldiers further than this from the march place of the squad.
	 */
	void BringStragglers(AActor& Unit, const FVector& Goal, double FarCm);

	/** @brief The skirmish AI must not order this unit, and the player sees it only once a unit does. */
	void TakeForMission(AActor& Unit);
	/** @param bGoesAfterEnemies True: leaves its place for enemies it notices. False: fights what comes in range. */
	void SetStance(AActor& Unit, bool bGoesAfterEnemies);
	/** @brief The player cannot select the unit. Call it every step: a squad makes its soldiers selectable again. */
	void KeepFromPlayer(AActor& Unit);

	/**
	 * @brief Nobody fires at the vehicle by itself any more: it leaves the lists of the unit manager, the only place where
	 * weapons look for targets. An attack order does not ask the lists, so the player can still give one.
	 * Call it again now and then: a change of owner puts the vehicle back.
	 * @param bIsLeftAlone False puts it back into the list of its owner.
	 */
	void SetLeftAlone(AActor& Unit, bool bIsLeftAlone);
	/** @brief Silences every weapon of a vehicle whatever its orders are, or lets it fight again. @param Source Who holds the lock. */
	void SetWeaponsLocked(AActor& Unit, UObject& Source, bool bIsLocked);
	/**
	 * @brief Lets a vehicle drive no faster than this; it can only get slower than its type.
	 * @param Cms 0 = as fast as it can.
	 */
	void SetTopSpeed(AActor& Unit, UObject& Source, float Cms);
	/** @brief Lifts a vehicle to another place and lets it stand there without orders. */
	void PlaceVehicle(AActor& Unit, const FVector& Ground, float Yaw);
	/** @return True when the fog does not hide the unit, or for a squad one of its soldiers, from the player. */
	bool GetIsSeenByPlayer(AActor& Unit);
	/** @return Health from 0 to 1; 1 for a unit without health. */
	float GetHealthShare(const AActor& Unit);
	/**
	 * @brief While harmless, hits take nothing from the unit, whoever fired them. To be repeated: a new vehicle gets the values of its type late.
	 * @param KeptShare Keeps the damage share of the type meanwhile.
	 */
	void SetHarmless(const AActor& Unit, bool bIsHarmless, TOptional<float>& KeptShare);
	/**
	 * @return The unit of the player that has the order to attack one of them or to fire or throw at a place beside them, or his mine
	 * that lies before them; null while no act of his is meant for them.
	 */
	const AActor* FindWhoMeans(const UGameUnitManager& Manager, const TArray<AActor*>& Vehicles);
	/** @brief A hit that takes this share of the full health. */
	void Hurt(AActor& Unit, float Share);
	/** @brief Lets Shield aim at a building of the map that nobody owns: its weapons drop a target they do not see. */
	void ShowToShield(AActor& Building);

	/** @return True when vehicles have a whole way over the navmesh; also right for long ways, which one search cannot finish. */
	bool GetHasWay(const UObject& Context, const FVector& From, const FVector& To);

	/** @brief Takes the unit off the map without a death, its soldiers, gun and dug wall with it. */
	void Remove(AActor& Unit);

	/** @return Every turret of a pit, vehicle or team weapon squad. */
	TArray<ACPPTurretsMaster*> GetTurrets(AActor& Unit);
}
