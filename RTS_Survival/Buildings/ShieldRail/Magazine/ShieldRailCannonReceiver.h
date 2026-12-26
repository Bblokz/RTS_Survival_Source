// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "ShieldRailShellReceiver.h"
#include "ShieldRailCannonReceiver.generated.h"

class UShieldRailAmmoComponent;

/**
 * @brief The receiver of a heavy gun with an ammunition car of its own. The shell cart needs the dead end of that car: while it
 * comes, the car stays loaded at the HQ. Its shells are also the reload of the gun. The car comes by itself when the cart is
 * late or lost, so the gun never waits for a magazine.
 */
UCLASS()
class UShieldRailCannonReceiver : public UShieldRailShellReceiver
{
	GENERATED_BODY()

public:
	virtual bool GetWantsShells(EShieldRailShellKind Kind) const override;
	virtual bool GetWantsShellsSoon(EShieldRailShellKind Kind) const override;
	/** @return Unset until its own car left the dead end. */
	virtual TOptional<FVector> FindUnloadPlace(
		const UShieldRailTrafficComponent& Traffic, double ReachCentimetres) const override;
	virtual bool GetIsHeavy() const override { return true; }
	virtual void SetIsCartComing(bool bIsComing) override;
	virtual void Receive(EShieldRailShellKind Kind) override;

private:
	bool bM_IsCartComing = false;

	UShieldRailAmmoComponent* GetAmmo() const;
};
