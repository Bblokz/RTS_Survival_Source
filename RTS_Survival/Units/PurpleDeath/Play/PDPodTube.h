// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "PDPodTube.generated.h"

class APDLandingMark;
class AProjectile;
class UMaterialInterface;
class USkeletalMeshComponent;
class USoundBase;
class UStaticMesh;

DECLARE_DELEGATE_OneParam(FOnPodThrow, const FVector& /*Direction*/);

/**
 * @brief The tube on the back of the Mortar Bloom: a turret that lobs a pod in a high arc. While the pod flies a mark on
 * the ground shows where it comes down. The numbers are in PDUnitNumbers.h.
 * @note Setup in Blueprint: mesh of TubeMesh with the anim class UPDThrowTubeAnimInstance and the muzzle socket, FlyingPod,
 * MarkMaterial, DescentSound and the effects.
 */
UCLASS(Blueprintable)
class RTS_SURVIVAL_API APDPodTube : public ACPPTurretsMaster
{
	GENERATED_BODY()

public:
	APDPodTube();

	/** Told when a throw starts, on guests too. The pod leaves a moment later. */
	FOnPodThrow OnThrow;

	/** @return The mark of the last pod; null when that pod is down. */
	APDLandingMark* GetLastMark() const { return M_LastMark.Get(); }
	int32 GetNumMarks() const { return M_NumMarks; }

protected:
	virtual void PostInitializeComponents() override;
	virtual void BeginPlay() override;

	/** It lobs high: what stands near is under the arc. */
	virtual float GetMinimumTargetRange() const override;
	virtual void PlayWeaponAnimation(const int32 WeaponIndex, const EWeaponFireMode FireMode,
	                                 const int32 WeaponCalibre) override;
	virtual void UpdateTargetPitchCPP(float NewPitch) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Purple Death")
	TObjectPtr<USkeletalMeshComponent> TubeMesh;

	// The pod that flies. Also drawn on the machine of a co-op guest.
	UPROPERTY(EditDefaultsOnly, Category = "Purple Death")
	TObjectPtr<UStaticMesh> FlyingPod;

	UPROPERTY(EditDefaultsOnly, Category = "Purple Death")
	FName MuzzleSocket = TEXT("Muzzle");

	UPROPERTY(EditDefaultsOnly, Category = "Purple Death")
	FWeaponVFX PodVfx;

	// Heard while the pod comes down.
	UPROPERTY(EditDefaultsOnly, Category = "Purple Death")
	TObjectPtr<USoundBase> DescentSound;

	// Drawn on a flat plane, like the target areas of the global abilities.
	UPROPERTY(EditDefaultsOnly, Category = "Purple Death")
	TObjectPtr<UMaterialInterface> MarkMaterial;

private:
	TWeakObjectPtr<APDLandingMark> M_LastMark;
	int32 M_NumMarks = 0;

	void BeginPlay_SetupPods();
	void OnPodLaunched(const AProjectile& Pod);
	bool GetIsValidTubeMesh() const;
};
