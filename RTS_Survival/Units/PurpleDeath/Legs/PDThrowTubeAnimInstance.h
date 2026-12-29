// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "PDLegsThrow.h"
#include "RTS_Survival/Weapons/Turret/TurretAnimInstance/TurretAnimInstance.h"
#include "PDThrowTubeAnimInstance.generated.h"

struct FAnimInstanceProxy;

/**
 * @brief Set as the anim class of a throwing tube (Mortar Bloom), without an Animation Blueprint. Aim it with SetYaw and
 * SetPitch like any turret; the pitch is the angle of the tube above the horizon.
 * Bones: B_Turret turns, B_Gun tips, B_Barrel is the mouth that is drawn in and snaps out.
 */
UCLASS(Blueprintable, BlueprintType)
class RTS_SURVIVAL_API UPDThrowTubeAnimInstance : public UTurretAnimInstance
{
	GENERATED_BODY()

public:
	UPDThrowTubeAnimInstance();

	/**
	 * @brief Draws its mouth in and throws. Call it together with PlayThrow of the legs, with the same time.
	 * @param Seconds The whole throw; the pod leaves at GetThrowReleaseFraction of it.
	 */
	UFUNCTION(BlueprintCallable, Category = "Purple Death|Legs")
	void PlayThrow(float Seconds);

	const FPDLegsThrow& GetThrow() const { return M_Throw; }

	// Angle at which the mesh was modelled.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Purple Death", meta = (Units = "deg"))
	float ModelledPitch = 50.f;

	// How far the mouth is drawn in before a throw.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Purple Death", meta = (Units = "cm"))
	float DrawnIn = 34.f;

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;

private:
	FPDLegsThrow M_Throw;
};
