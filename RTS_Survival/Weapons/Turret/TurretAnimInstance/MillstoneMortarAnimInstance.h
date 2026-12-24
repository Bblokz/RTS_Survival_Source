// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Buildings/BuildingExpansion/GunPit/GunPitAnimInstance.h"
#include "MillstoneMortarAnimInstance.generated.h"

/**
 * @brief Barrel of the KV-2 Millstone. The turret aims in a straight line although the shell flies in an arc, so this
 * shows a fixed elevation instead: low at rest and under the crane, high with a loaded gun and a target.
 * @note The clearance check of the meshes covered a shown pitch of 8 to 40 degrees.
 */
UCLASS()
class UMillstoneMortarAnimInstance : public UGunPitAnimInstance
{
	GENERATED_BODY()

protected:
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Millstone", meta = (ClampMin = "8", ClampMax = "40"))
	float RestPitchDegrees = 14.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Millstone", meta = (ClampMin = "8", ClampMax = "40"))
	float FiringPitchDegrees = 32.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Millstone", meta = (ClampMin = "1"))
	float ElevationDegreesPerSecond = 25.f;

private:
	// Negative until the first update, which starts at the rest pitch.
	float M_ShownPitch = -1.f;

	bool GetIsReadyToFire() const;
};
