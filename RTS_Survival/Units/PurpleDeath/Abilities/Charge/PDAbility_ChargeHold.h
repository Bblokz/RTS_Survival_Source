// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineTypes.h"

class ATankMaster;
class UPrimitiveComponent;

/** How a held vehicle is given back. */
enum class EPDRamRelease : uint8
{
	// It drives, fires and carries out its orders again.
	Alive,
	// Only its body goes back to physics, as the death and wreck code expect it.
	Dead,
	// The growth took it: it stays without physics and collision.
	Swallowed
};

/**
 * @brief Takes a vehicle off its own drive so that something else can place it every frame: orders wait in their queue,
 * weapons are off, hull without physics and not solid to others (weapons still hit it), no cut in the navmesh.
 * Host and single player only.
 */
class FPDRamVehicleHold
{
public:
	/** @param Source Names this hold to the vehicle; has to live as long as the hold. */
	void Take(ATankMaster& Vehicle, UObject& Source);
	/** Safe to call when nothing is held. Place the vehicle first. */
	void Release(EPDRamRelease How);
	/** Drops the hold without touching the vehicle, for one that is being destroyed. */
	void Forget() { M_Vehicle.Reset(); }
	bool GetIsHolding() const { return M_Vehicle.IsValid(); }

private:
	struct FSolidPart
	{
		TWeakObjectPtr<UPrimitiveComponent> Part;
		ECollisionEnabled::Type Collision = ECollisionEnabled::NoCollision;
	};

	TWeakObjectPtr<ATankMaster> M_Vehicle;
	TWeakObjectPtr<UObject> M_Source;
	TArray<FSolidPart> M_SolidParts;
	bool bM_WasSimulating = false;

	void Take_StopOrdersAndWeapons(ATankMaster& Vehicle, UObject& Source);
	void Take_StopBody(ATankMaster& Vehicle);
	void Release_Body(ATankMaster& Vehicle);
};
