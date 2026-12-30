// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "PDAbility_ChargeHold.h"
#include "PDAbility_ChargeRules.h"
#include "RTS_Survival/Units/PurpleDeath/Abilities/Core/PDAbilityComponent.h"
#include "PDAbility_Charge.generated.h"

class ATankMaster;

/**
 * @brief The Ram's Charge: it turns its bow to the clicked place, then rushes straight at it. Soldiers are thrown
 * aside. A hostile vehicle is hurt and rolled over out of the way; one that cannot be moved, or has nowhere to land,
 * is hurt and stops the Ram. A new order ends the rush where it is.
 */
UCLASS()
class RTS_SURVIVAL_API UPDAbility_Charge : public UPDAbilityComponent
{
	GENERATED_BODY()

public:
	UPDAbility_Charge();

	virtual EPDAbility GetAbility() const override { return EPDAbility::Charge; }
	virtual EPDAbilityTarget GetTargeting() const override { return EPDAbilityTarget::Point; }
	virtual FText GetDisplayName() const override;
	virtual FText GetDescription() const override;
	virtual int32 GetCooldownSeconds() const override;
	virtual float GetRangeCm() const override;
	virtual bool CanActivate(const FVector& Point, const AActor* Target) const override;

	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
	                           FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual bool DoAbility(const FVector& Point, AActor* Target) override;
	virtual void OnDeactivated() override;

private:
	FPDRamVehicleHold M_Hold;
	FDelegateHandle M_DeathHandle;
	// What this rush has struck already.
	TSet<TWeakObjectPtr<AActor>> M_Struck;
	FVector M_Start = FVector::ZeroVector;
	FVector M_Direction = FVector::ForwardVector;
	float M_Length = 0.f;
	float M_Travelled = 0.f;
	float M_Speed = 0.f;
	float M_Elapsed = 0.f;
	float M_WindupSeconds = 0.f;
	float M_StartYaw = 0.f;
	// Time it still stands after a blow that threw something.
	float M_PauseSeconds = 0.f;
	// Height of its origin above the ground.
	float M_RideHeight = 0.f;

	void OnRamDies();
	void TickWindup(ATankMaster& Ram);
	void TickRush(ATankMaster& Ram, float DeltaTime);
	/** @return False when the Ram has to stop where it is. */
	bool StrikeVehicles(ATankMaster& Ram, const FPDRamRect& Bow);
	bool StrikeVehicle(ATankMaster& Ram, ATankMaster& Victim);
	bool StrikeAircraft(ATankMaster& Ram, const FPDRamRect& Bow);
	void StrikeSoldiers(ATankMaster& Ram, const FPDRamRect& Bow);
	void Hurt(ATankMaster& Ram, AActor& Target, float Damage) const;
};
