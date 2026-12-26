// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RTS_Survival/Weapons/Turret/Embedded/EmbededTurretInterface.h"
#include "ShieldRailLauncherMount.generated.h"

class ACPPTurretsMaster;
class USkeletalMeshComponent;
class UTurretAnimInstance;

/**
 * @brief Carries a turret that was made as a part of a vehicle, such as the rocket launcher of the BM-13. Such a turret asks
 * its vehicle to turn and raise it. A wagon has more than one of them, so every one has a mount of its own.
 */
UCLASS()
class RTS_SURVIVAL_API UShieldRailLauncherMount : public UActorComponent, public IEmbeddedTurretInterface
{
	GENERATED_BODY()

public:
	/**
	 * @brief Gives a turret its mount, when it is one that needs it.
	 * @param Train Owns the mount.
	 * @param Turret Any turret of a wagon.
	 * @return Null for a turret that turns by itself.
	 */
	static UShieldRailLauncherMount* MountIfNeeded(AActor& Train, ACPPTurretsMaster& Turret);

	virtual float GetCurrentTurretAngle_Implementation() const override;
	virtual void SetTurretAngle_Implementation(float NewAngle) override;
	virtual void UpdateTargetPitch_Implementation(float NewPitch) override;
	virtual bool TurnBase_Implementation(float Degrees) override;
	virtual void PlaySingleFireAnimation_Implementation(int32 WeaponIndex) override;
	virtual void PlayBurstFireAnimation_Implementation(int32 WeaponIndex) override;

private:
	UTurretAnimInstance* FindAnimation() const;

	TWeakObjectPtr<USkeletalMeshComponent> M_Mesh;
	// The animation can start later than the turret.
	float M_Yaw = 0.f;
};
