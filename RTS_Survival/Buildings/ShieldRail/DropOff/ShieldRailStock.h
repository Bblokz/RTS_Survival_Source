// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Resources/ResourceDropOff/ResourceDropOff.h"
#include "ShieldRailStock.generated.h"

/**
 * @brief A drop-off whose resources are not always the player's to spend: those on a cart that still has to bring them home, and
 * those in a crane yard that cut rails keep from the base. Harvesters deliver to it all the same.
 */
UCLASS()
class UShieldRailStock : public UResourceDropOff
{
	GENERATED_BODY()

public:
	/** Before InitResourceDropOff: nothing in it counts for the player until SetHoldsPlayerResources says so. */
	void StartInTransit() { bM_HoldsPlayerResources = false; }
	/** Adds what lies here, and the room for it, to what the player has, or takes it away from that. */
	void SetHoldsPlayerResources(bool bHoldsPlayerResources);
	/** Sets how much more of a resource fits. */
	void SetRoom(ERTSResourceType Resource, int32 Room);

	virtual bool GetHoldsPlayerResources() const override { return bM_HoldsPlayerResources; }

private:
	bool bM_HoldsPlayerResources = true;
};
