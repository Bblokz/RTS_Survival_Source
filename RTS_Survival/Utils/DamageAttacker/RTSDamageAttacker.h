// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

/**
 * @brief Who deals the damage that is applied right now, for whoever wants to know where an attack comes from. Weapons,
 * shells and bombs name themselves with FRTSDamageAttackerScope around the call that applies the damage. Game thread only.
 */
namespace RTSDamageAttacker
{
	/** @return The vehicle, soldier, aircraft or building that attacks, or null when nobody has said so. */
	RTS_SURVIVAL_API AActor* Get();
	/** @param Source The weapon state, shell, bomb or turret that deals damage. @return The unit that it belongs to, or null. */
	RTS_SURVIVAL_API AActor* FindUnit(const UObject* Source);
}

/** Names the attacker for all damage that is applied while it is alive; scopes nest and restore the outer one. */
class RTS_SURVIVAL_API FRTSDamageAttackerScope
{
public:
	/** @param Source See RTSDamageAttacker::FindUnit; it is only looked up when somebody asks. */
	explicit FRTSDamageAttackerScope(const UObject* Source);
	~FRTSDamageAttackerScope();

	FRTSDamageAttackerScope(const FRTSDamageAttackerScope&) = delete;
	FRTSDamageAttackerScope& operator=(const FRTSDamageAttackerScope&) = delete;

private:
	TWeakObjectPtr<const UObject> M_Outer;
};
