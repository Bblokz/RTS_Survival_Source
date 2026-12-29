// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Weapons/Turret/EmbeddedInfantry/EmbeddedTurretMountComponent.h"

#include "ShieldRailHatch.generated.h"

class ANomadicVehicle;

/** @brief One soldier in the sandbagged hatch on the Rotunda. He stands and fights like every embedded infantry gunner. */
UCLASS()
class UShieldRailHatchPost : public UEmbeddedTurretMountComponent
{
	GENERATED_BODY()

public:
	/**
	 * @param Soldier Class of the gunner.
	 * @param Place Where he stands, in the axes of the hatch.
	 */
	void SetUp(const TSubclassOf<ACPPTurretsMaster>& Soldier, const FVector& Place);
};

namespace ShieldRailHatch
{
	/**
	 * @brief Puts the soldiers of the settings into the hatch of an HQ that stands, on every machine. They belong to the HQ
	 * and are lost with it. Safe to call again.
	 */
	void Man(ANomadicVehicle& Headquarters);
}
