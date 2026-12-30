// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Units/Tanks/VehicleAvoidance/RTSVehicleFootprint.h"
#include "RTS_Survival/Weapons/HullWeaponComponent/HullWeaponComponent.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "WeaponStateSting.h"
#include "PDContactWeaponComponent.generated.h"

class USkeletalMeshComponent;

/** What differs between the creatures that have to touch their target; the balance is in PDUnitNumbers.h. */
struct FPDContact
{
	// Name of the weapon's data in EWeaponName.
	FName WeaponName = NAME_None;
	// Gap between the hull and its target.
	float ReachCm = 0.f;
	// To each side of the bow; further round the creature turns on the spot first.
	float YawDegrees = 0.f;
	// Between two stabs; the body lunges for this long.
	float SecondsBetween = 0.f;
	// How far it looks for prey during an attack move; the weapon alone would only see what it touches.
	float HuntRangeCm = 0.f;
};

/** Asked for a target that the creature does more with than stab at it: may it stop here for this one? */
DECLARE_DELEGATE_RetVal_OneParam(TOptional<bool>, FPDAskIsInReach, const AActor& /*Target*/);

/**
 * @brief Tusks, sting or snout of a creature that drives like a vehicle: a hull weapon that has to touch. As for any hull
 * weapon the vehicle drives up to a target that is out of range. Here "in range" means that the hull is beside the
 * target; the creature then turns its bow to it.
 */
UCLASS(ClassGroup = (RTS))
class RTS_SURVIVAL_API UPDContactWeaponComponent : public UHullWeaponComponent
{
	GENERATED_BODY()

public:
	/**
	 * @brief Puts the weapon in the bow and arms it. Call once, when the chassis has its collision.
	 * @param Contact Reach and name of the weapon.
	 * @param Chassis Mesh whose collision tells where the bow is.
	 * @param StabPoint Invisible mesh attached to the chassis that the weapon code measures from.
	 * @param OwningPlayer Player of the vehicle.
	 */
	void InitContactWeapon(const FPDContact& Contact, USkeletalMeshComponent& Chassis, UMeshComponent& StabPoint,
	                       int32 OwningPlayer);

	/** @return Middle of the front of the hull. */
	FVector GetBowLocation() const;

	/** @return Whether the bow would touch the target if the creature faced it from where it stands. */
	bool GetIsBeside(const AActor& Target) const;
	/** @return Gap between the hull, if it faced the target, and the target's surface; below 0 when they touch. */
	float GetGapTo(const AActor& Target) const;

	/** @brief Keeps its target and its place but does not stab, for a creature that is doing something else with it. */
	void SetIsHoldingStab(bool bIsHolding);

	/**
	 * @brief Host: hurts the target without a stab and without asking its armour, for a sting that is already through it.
	 * Kills count as those of this weapon.
	 */
	void HurtThroughArmor(AActor& Target, float Damage);

	/** @return Where it aims; on a guest where its host aims. */
	FVector GetAimPoint() { return GetTargetLocation(0); }

	/** Told at every stab, on guests too. */
	FOnStingStab OnStab;
	/** Unset, or an unset answer: in reach is beside it. */
	FPDAskIsInReach OnAskIsInReach;

	const FWeaponVFX& GetContactVfx() const { return ContactVfx; }

protected:
	virtual UWeaponStateTrace* CreateTraceState() override;

	// Sound of a stab and what it does to each kind of surface.
	UPROPERTY(EditDefaultsOnly, Category = "Purple Death")
	FWeaponVFX ContactVfx;

private:
	UPROPERTY()
	TWeakObjectPtr<USkeletalMeshComponent> M_Chassis;

	UPROPERTY()
	TObjectPtr<UWeaponStateSting> M_Sting;

	FPDContact M_Contact;
	FRTSVehicleFootprint M_Footprint;
	bool bM_IsHoldingStab = false;

	virtual bool GetIsTargetInRange(const FVector& TargetLocation, const FVector& WeaponLocation) const override;

	void PlaceStabPoint(UMeshComponent& StabPoint) const;
	void OnWeaponStab(const FVector& WorldTarget);
};
