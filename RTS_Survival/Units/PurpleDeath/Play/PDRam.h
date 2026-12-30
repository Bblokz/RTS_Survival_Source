// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "PDContactVehicle.h"
#include "PDRam.generated.h"

/**
 * @brief The Ram: thick in front, soft behind and without a gun. It drives up to a vehicle or building it is ordered to
 * attack and drills into it for as long as its bow is against it.
 * @note Setup in Blueprint: as APDContactVehicle, and a USpikedHullComponent whose ram breaks heavy walls and houses.
 */
UCLASS()
class RTS_SURVIVAL_API APDRam : public APDContactVehicle
{
	GENERATED_BODY()

public:
	APDRam(const FObjectInitializer& ObjectInitializer);

	/** It drags its belly: until there is a slime trail for it, it leaves what a tank leaves. */
	virtual bool GetLeavesTrackRuts() const override { return true; }

protected:
	virtual FPDHull GetHull() const override;
	virtual FPDContact GetContact() const override;
};
