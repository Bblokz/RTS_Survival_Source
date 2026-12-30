// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Units/PurpleDeath/Play/WeaponStateSting.h"
#include "RTS_Survival/Units/Tanks/VehicleAvoidance/RTSVehicleFootprint.h"
#include "RTS_Survival/Weapons/HullWeaponComponent/HullWeaponComponent.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "PDWormBiteComponent.generated.h"

class UPDWormBiteState;
class USkeletalMeshComponent;
class UStaticMeshComponent;

/** What differs between the bites of the worms. */
struct FPDWormBite
{
	// As in the weapon table.
	FName Weapon;
	// From the hull to the surface of the target.
	float ReachCm = 0.f;
	// To each side of the bow.
	float YawDegrees = 180.f;
	// From the start of a strike until it lands; 0 lands at once.
	float WindUpSeconds = 0.f;
	// A strike does nothing until the worm says that its mouth touches, see SetMouthTouches. Needs a wind-up.
	bool bWaitsForMouth = false;
};

/**
 * @brief The mouth of a worm: a hull weapon that has to touch. As for any hull weapon the vehicle drives up to a target
 * that is out of range; here "in range" means that the hull is beside it. The worm can hold its bite back.
 */
UCLASS(ClassGroup = (RTS))
class RTS_SURVIVAL_API UPDWormBiteComponent : public UHullWeaponComponent
{
	GENERATED_BODY()

public:
	/**
	 * @brief Puts the bite in the bow and arms it. Call once, when the chassis has its collision.
	 * @param Chassis Mesh whose collision tells where the bow is.
	 * @param OwningPlayer Player of the vehicle.
	 * @param Bite Its numbers.
	 */
	void InitBite(USkeletalMeshComponent& Chassis, int32 OwningPlayer, const FPDWormBite& Bite);

	/** @return Middle of the front of the hull. */
	FVector GetBowLocation() const;
	/** @return Whether the mouth reaches the target from where the worm is, whatever way it faces. */
	bool GetIsBeside(const AActor& Target) const;
	/** @return What it aims at, when that is beside it. */
	AActor* GetPreyBeside() const;

	/** @return Where a strike that starts now goes: the surface of the target, or for a drill a place inside a vehicle. */
	FVector FindBiteGoal();
	/** @return Whether a strike that started a moment ago still finds its target there. */
	bool GetStillReachesTarget() const;

	/**
	 * @brief For a mouth that has to be there before the bite lands.
	 * @param Neck Where the head begins.
	 * @param Mouth Its other end.
	 * @return From the mouth to what the bite hits now: exact for a soldier, for a vehicle the first of the distances of
	 * FPDDrillTouch that it is within. A very large number when it is farther off, or without a target.
	 */
	float GetGapToPrey(const FVector& Neck, const FVector& Mouth) const;
	/** For a worm whose bite waits for its mouth, on every machine: whether the mouth is on what it strikes. */
	void SetMouthTouches(const bool bTouches) { bM_MouthTouches = bTouches; }
	/** @return Whether a strike may land now. */
	bool GetMayLand() const { return bM_MouthTouches || not M_Bite.bWaitsForMouth; }

	/** It keeps looking for prey, but does not strike. */
	void SetHoldsBack(bool bHoldsBack);
	/** @brief Host: hurts the target without a strike and without asking its armour; kills count as those of the bite. */
	void HurtThroughArmor(AActor& Target, float Damage);
	/** Forgets a strike that has not landed yet. */
	void CancelBite();

	/** Told on every machine when a strike starts, and when it lands. */
	FOnStingStab OnStrike;
	FOnStingStab OnHit;

protected:
	virtual UWeaponStateTrace* CreateTraceState() override;

	// Sound of a strike and what it does to each kind of surface.
	UPROPERTY(EditDefaultsOnly, Category = "Purple Death")
	FWeaponVFX BiteVfx;

private:
	// Shows nothing: the weapon code measures from a mesh.
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> M_BitePoint;

	UPROPERTY()
	TWeakObjectPtr<USkeletalMeshComponent> M_Chassis;

	UPROPERTY()
	TWeakObjectPtr<UPDWormBiteState> M_State;

	FRTSVehicleFootprint M_Footprint;
	FPDWormBite M_Bite;
	bool bM_HoldsBack = false;
	bool bM_MouthTouches = false;

	virtual bool GetIsTargetInRange(const FVector& TargetLocation, const FVector& WeaponLocation) const override;
	void CreateBitePoint(USkeletalMeshComponent& Chassis);
	/** @return From the middle of the hull to the nearest surface of the target. */
	float FindGap(const AActor& Target, const FVector& From, FVector& OutSurface) const;
	/** Also right for a place inside the vehicle, where the lines of FindGap hit nothing: a drill bores its way in. */
	bool GetIsWithin(const AActor& Vehicle, const FVector& Place, float DistanceCm) const;
	FVector GetMiddle() const;
	void OnStateWindsUp(const FVector& Goal) { OnStrike.ExecuteIfBound(Goal); }
	void OnStateHits(const FVector& Goal) { OnHit.ExecuteIfBound(Goal); }
};
