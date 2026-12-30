// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Behaviours/Derived/BehaviourTurretRotation/BehaviourTurretRotation.h"
#include "PDRustBehaviour.generated.h"

class UArmorCalculation;

/**
 * @brief Put on a vehicle by a Rust Swarm: its armour is thinner and its turrets turn slowly until the swarm has been off
 * it for a while. Several swarms do not add up.
 */
UCLASS()
class RTS_SURVIVAL_API UPDRustBehaviour : public UTurretRotationBehaviour
{
	GENERATED_BODY()

public:
	UPDRustBehaviour();

	/** @brief Starts it or keeps it going. Does nothing to what is no vehicle. */
	static void ApplyTo(AActor& Unit);

protected:
	virtual void OnAdded(AActor* BehaviourOwner) override;
	virtual void OnRemoved(AActor* BehaviourOwner) override;

private:
	static void ThinArmor(const AActor* Vehicle, float Share);
};
