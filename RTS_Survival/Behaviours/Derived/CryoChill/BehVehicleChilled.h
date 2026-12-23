// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Behaviours/Behaviour.h"

#include "BehVehicleChilled.generated.h"

class ATankMaster;

/**
 * @brief A vehicle under a cold spray: it drives slower and its armour is brittle, but it still moves and fires, unlike
 * UBehVehicleFrozen of the freeze strike. Added through FCryoChill::ApplyToActor; every spray hit restarts it.
 */
UCLASS()
class UBehVehicleChilled : public UBehaviour
{
	GENERATED_BODY()

public:
	UBehVehicleChilled();

	/** @param NewSpeedMultiplier Share of its speed the vehicle keeps; set before the behaviour is added. */
	void SetSpeedMultiplier(float NewSpeedMultiplier);

protected:
	virtual void OnAdded(AActor* BehaviourOwner) override;
	virtual void OnRemoved(AActor* BehaviourOwner) override;

private:
	float M_SpeedMultiplier = 1.f;

	// The vehicle this behaviour slowed; empty while nothing was changed.
	UPROPERTY()
	TWeakObjectPtr<ATankMaster> M_SlowedVehicle;
};
