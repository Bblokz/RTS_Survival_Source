// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Behaviours/Behaviour.h"
#include "RTS_Survival/Weapons/WeaponData/RTSDamageTypes/RTSDamageTypes.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"

#include "MoltenMetalBehaviour.generated.h"

class ATankMaster;
class UArmorCalculation;
class URTSFireSubsystem;

/**
 * @brief Put on a vehicle by a shell with FWeaponData::MoltenMetal (SU-122 "Kovsh"): the vehicle burns and all its
 * armour is weaker until the metal has cooled. A new hit starts the effect over; it never stacks.
 */
UCLASS()
class UMoltenMetalBehaviour : public UBehaviour
{
	GENERATED_BODY()

public:
	UMoltenMetalBehaviour();

	/**
	 * @brief The one entry for weapons, so every hit follows the same refresh rule.
	 * @param HitActor Actor that was hit; ignored unless it is a vehicle with a behaviour component.
	 * @param Settings Burn damage, duration and armour multiplier of the weapon.
	 */
	static void ApplyToVehicle(AActor* HitActor, const FMoltenMetalSettings& Settings);

protected:
	virtual void OnAdded(AActor* BehaviourOwner) override;
	virtual void OnRemoved(AActor* BehaviourOwner) override;
	virtual void OnTick(const float DeltaTime) override;
	virtual void OnRefreshed(UBehaviour* RefreshingBehaviour) override;

private:
	void StartBurning();
	void SetVehicleArmorMultiplier(float ArmorMultiplier) const;
	void StartFireEffect();
	void StopFireEffect();
	bool GetIsValidTankMaster() const;

	FMoltenMetalSettings M_Settings;

	UPROPERTY()
	TWeakObjectPtr<ATankMaster> M_TankMaster;

	UPROPERTY()
	TWeakObjectPtr<URTSFireSubsystem> M_FireSubsystem;

	FDamageEvent M_DamageEvent;
	// Caps the damage at the weapon's total, also when the component ticks after the effect ended.
	float M_RemainingDamage = 0.f;
	int32 M_FireHandle = INDEX_NONE;
};
