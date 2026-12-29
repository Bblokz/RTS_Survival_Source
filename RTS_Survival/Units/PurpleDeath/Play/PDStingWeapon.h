// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Weapons/InfantryWeapon/InfantryWeaponMaster.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "PDStingWeapon.generated.h"

/**
 * @brief The sting of a Crawler: an infantry weapon without a visible mesh that has to touch. It sets itself up; a
 * Blueprint child only chooses effects and sounds. Damage, reach and poison are in PDUnitNumbers.h.
 */
UCLASS(Blueprintable)
class RTS_SURVIVAL_API APDStingWeapon : public AInfantryWeaponMaster
{
	GENERATED_BODY()

public:
	APDStingWeapon();

protected:
	virtual void BeginPlay() override;
	virtual UWeaponStateTrace* CreateTraceState(const EWeaponName WeaponName) override;
	virtual double GetSquaredDistanceToTarget(const FVector& From, const FVector& TargetLocation) override;

	// Sound of a stab and what it does to each kind of surface.
	UPROPERTY(EditDefaultsOnly, Category = "Purple Death")
	FWeaponVFX StabVfx;

private:
	// Invisible. The weapon code measures from it and needs one.
	UPROPERTY(VisibleDefaultsOnly, Category = "Purple Death")
	TObjectPtr<UStaticMeshComponent> M_StingPoint;
};
