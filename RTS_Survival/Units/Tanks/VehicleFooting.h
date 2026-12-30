// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

/** What carries a vehicle, see ATankMaster::SetFooting. */
enum class EVehicleFooting : uint8
{
	OnGround,
	// Clings to another vehicle and moves with it.
	RidingOnVehicle,
	UnderGround,
	// Floats over soldiers, vehicles and walls. Weapons find and hit it like any vehicle.
	AboveGround
};

namespace RTSVehicleFooting
{
	/** The slow part of the question below: looks what kind of actor it is. */
	RTS_SURVIVAL_API bool GetIsVehicleUnderGround(const AActor& Actor);

	/**
	 * @brief Whether the actor is a vehicle below the ground, for the target searches that ask it of every unit.
	 * Costs one test of an engine flag for all others: SetFooting switches CanBeDamaged off below the ground. Other
	 * actors have it off for reasons of their own, so the flag alone says nothing.
	 */
	FORCEINLINE bool GetIsUnderGround(const AActor& Actor)
	{
		return UNLIKELY(not Actor.CanBeDamaged()) && GetIsVehicleUnderGround(Actor);
	}
}
