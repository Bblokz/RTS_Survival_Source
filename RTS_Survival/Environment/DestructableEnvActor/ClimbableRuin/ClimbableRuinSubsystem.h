// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "ClimbableRuinSubsystem.generated.h"

class ANavigationData;
class UClimbableRuinComponent;

/** @brief Knows the climbable ruins of the world, so that squads find their own way over the narrow stairs. */
UCLASS()
class UClimbableRuinSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	void RegisterRuin(const UClimbableRuinComponent& Ruin);
	void UnregisterRuin(const UClimbableRuinComponent& Ruin);

	/** @return Whether this place is on a floor or on the stairs of a climbable ruin that still stands. */
	bool GetIsUpstairs(const FVector& Place) const;

	/** @return Whether this place is on the steps between two floors: who takes cover there blocks the way of all others. */
	bool GetIsOnSteps(const FVector& Place) const;

	/**
	 * @return Whether stairs lie between these places: who was sent to a floor of a ruin does not leave it by himself for
	 * cover right below him, nor does a soldier in the street run up.
	 */
	bool GetIsOnOtherFloor(const FVector& Feet, const FVector& Place) const;

	/**
	 * @brief Soldiers on a floor also shoot from places that are no cover point, where nothing keeps them from hitting their own wall:
	 * one Panzerfaust man brought his own floor down in a minute.
	 * @param Muzzle Where the shot starts.
	 * @param Direction Where it goes.
	 * @return The ruin the shooter stands in, or null when he does not stand on one of its floors.
	 */
	AActor* FindRuinShotFrom(const FVector& Muzzle, const FVector& Direction) const;

	/** @return About where the feet of a soldier are whose shot leaves this muzzle, standing or kneeling. */
	static FVector GetFeetOfShooter(const FVector& Muzzle, const FVector& Direction);

	/** @return The ground under a place upstairs, for units that cannot take stairs; any other place as it is. */
	FVector GetStreetLevel(const FVector& Place) const;

	/**
	 * @brief Navmesh place on the same floor. The engine looks for the nearest place seen from above, so right beside a wall,
	 * where the floor's navmesh ends, it would return the street below.
	 * @param Place Any place, such as where the player clicked.
	 * @param Navmesh Navmesh to look on; none is the default one.
	 * @param OutPlace The place found.
	 * @return False when Place is not upstairs, or nobody can stand near it.
	 */
	bool TryGetPlaceOnFloor(const FVector& Place, const ANavigationData* Navmesh, FVector& OutPlace) const;

private:
	TArray<TWeakObjectPtr<const UClimbableRuinComponent>> M_Ruins;
};
