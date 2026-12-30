// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

class AActor;

/** Short-lived creatures that abilities bring up, and the classes of our units. */
namespace PDAbilitySpawn
{
	/**
	 * @param BlueprintPath Path under /Game/RTS_Survival/Units/PurpleDeath/, such as "PurpleSwarm/BP_PD_PurpleSwarm".
	 * @return The class, loaded now; null when the Blueprint is not there.
	 */
	UClass* LoadUnitClass(const TCHAR* BlueprintPath);

	/**
	 * @brief Spawns a smaller copy of a unit that dies by itself.
	 * @param Parent Its player owns the new unit.
	 * @param Scale Size of the actor; health and damage are the caller's to set afterwards.
	 * @param LifeSeconds After this it is removed.
	 */
	AActor* SpawnShortLived(AActor& Parent, UClass* UnitClass, const FVector& Location, float Scale, float LifeSeconds);
}
