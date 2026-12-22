// Copyright (c) Bas Blokzijl. All rights reserved.
#pragma once

#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "EmplacedDShK.generated.h"

class UBulletStreamComponent;

/** @brief A fortification DShK keeps its normal trace, damage and impact response.
 * Each resolved round drives one muzzle flash, tracer and report, including on replay.
 */
UCLASS()
class UEmplacedDShK : public UWeaponStateTrace
{
	GENERATED_BODY()

public:
	void SetupPresentation(FInitWeaponStatTrace& Parameters);

protected:
	virtual void FireTracerProjectile(const FVector& LaunchLocation, const FVector& EndLocation,
	                                  float ProjectileLaunchTime) const override;

private:
	TWeakObjectPtr<UBulletStreamComponent> M_Emitter;
};
