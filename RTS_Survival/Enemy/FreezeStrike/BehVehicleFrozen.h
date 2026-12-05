// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Behaviours/Derived/BehaviourVehicleStunned/BehVehicleStunned.h"

#include "BehVehicleFrozen.generated.h"

class UCommandData;

/**
 * @brief A vehicle frozen in place by the Soviet freeze strike: the crew-stun behaviour (no movement, weapons locked,
 * slow turrets, move abilities hidden) plus a command hold, so orders given meanwhile wait until the vehicle thaws
 * instead of driving it off. Added by UFreezeStrikeSubsystem with AddBehaviourWithDuration; takes no damage.
 */
UCLASS()
class RTS_SURVIVAL_API UBehVehicleFrozen : public UBehVehicleStunned
{
	GENERATED_BODY()

public:
	UBehVehicleFrozen();

protected:
	virtual void OnAdded(AActor* BehaviourOwner) override;
	virtual void OnRemoved(AActor* BehaviourOwner) override;

private:
	// Silent when the owner has no command data: the stun parent already reported a bad owner.
	UCommandData* GetCommandDataOfOwner(AActor* BehaviourOwner) const;
	void HoldOwnerOrders(AActor* BehaviourOwner);
	void ReleaseOwnerOrders(AActor* BehaviourOwner);
};
