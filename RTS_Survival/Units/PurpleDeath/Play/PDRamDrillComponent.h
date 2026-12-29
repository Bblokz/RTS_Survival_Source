// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Units/Tanks/VehicleAvoidance/RTSVehicleFootprint.h"
#include "RTS_Survival/Weapons/HullWeaponComponent/HullWeaponComponent.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "WeaponStateSting.h"
#include "PDRamDrillComponent.generated.h"

class USkeletalMeshComponent;

/**
 * @brief The tusks of the Ram: a hull weapon that has to touch. As for any hull weapon the vehicle drives up to a target
 * that is out of range, and here "in range" means that the bow is against the target's surface.
 */
UCLASS(ClassGroup = (RTS))
class RTS_SURVIVAL_API UPDRamDrillComponent : public UHullWeaponComponent
{
	GENERATED_BODY()

public:
	/**
	 * @brief Puts the drill in the bow and arms it. Call once, when the chassis has its collision.
	 * @param Chassis Mesh whose collision tells where the bow is.
	 * @param DrillPoint Invisible mesh attached to the chassis that the weapon code measures from.
	 * @param OwningPlayer Player of the vehicle.
	 */
	void InitDrill(USkeletalMeshComponent& Chassis, UMeshComponent& DrillPoint, int32 OwningPlayer);

	/** @return Middle of the front of the hull. */
	FVector GetBowLocation() const;

	/** Told at every stab, on clients too. */
	FOnStingStab OnStab;

protected:
	virtual UWeaponStateTrace* CreateTraceState() override;

	// Sound of a stab and what it does to each kind of surface.
	UPROPERTY(EditDefaultsOnly, Category = "Purple Death")
	FWeaponVFX DrillVfx;

private:
	UPROPERTY()
	TWeakObjectPtr<USkeletalMeshComponent> M_Chassis;

	FRTSVehicleFootprint M_Footprint;

	virtual bool GetIsTargetInRange(const FVector& TargetLocation, const FVector& WeaponLocation) const override;

	void PlaceDrillPoint(UMeshComponent& DrillPoint) const;
	void OnDrillStab(const FVector& WorldTarget);
};
