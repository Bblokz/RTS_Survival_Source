// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "PDHornBowMotion.h"
#include "RTS_Survival/Weapons/Turret/TurretAnimInstance/TurretAnimInstance.h"
#include "PDHornBowAnimInstance.generated.h"

struct FAnimInstanceProxy;

/**
 * @brief Set as the anim class of SK_PD_HornBow, without an Animation Blueprint. It bends the bow into the pose of FPDHornBowMotion.
 * Bones: Beam tips, HornA and HornB swing, EndA and EndB are the horn tips and never turn, Nock slides, MidA, MidB and MidPull keep
 * the cords straight, Spine grows.
 */
UCLASS(Blueprintable, BlueprintType)
class RTS_SURVIVAL_API UPDHornBowAnimInstance : public UTurretAnimInstance
{
	GENERATED_BODY()

public:
	void SetPose(const FPDHornBowPose& NewPose) { M_Pose = NewPose; }
	const FPDHornBowPose& GetPose() const { return M_Pose; }

	// How far the middle of the cords slides back at the full draw.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Purple Death", meta = (Units = "cm"))
	float DrawLength = 520.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Purple Death", meta = (Units = "deg"))
	float HornSwing = 31.f;

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;

	FPDHornBowPose M_Pose;
};

/** The bow of a dead Kiln: it lies as it fell. For the husk. */
UCLASS()
class RTS_SURVIVAL_API UPDHornBowFallenAnimInstance : public UPDHornBowAnimInstance
{
	GENERATED_BODY()

public:
	UPDHornBowFallenAnimInstance();
};
