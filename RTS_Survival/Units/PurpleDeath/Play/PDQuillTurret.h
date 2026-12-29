// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Weapons/Turret/CPPTurretsMaster.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "PDQuillTurret.generated.h"

class USkeletalMeshComponent;
class UStaticMesh;

DECLARE_DELEGATE(FOnQuillShot);

/**
 * @brief The quill on the back of the Quill Walker: a turret that throws a spike of glass at armour. It sets itself up;
 * the numbers are in PDUnitNumbers.h.
 * @note Setup in Blueprint: mesh of QuillMesh with the muzzle socket, FlyingQuill and the effects.
 */
UCLASS(Blueprintable)
class RTS_SURVIVAL_API APDQuillTurret : public ACPPTurretsMaster
{
	GENERATED_BODY()

public:
	APDQuillTurret();

	/** Told at every shot, on clients too. */
	FOnQuillShot OnQuillShot;

	/** @return Where the quill points. */
	FVector GetQuillDirection() const;

	/**
	 * @brief The next quill grows while the Walker walks. Letting go of the ground stops the short pause after a shot,
	 * and with it the reload that would have followed.
	 */
	void GrowNextQuill();

protected:
	virtual void PostInitializeComponents() override;
	virtual void BeginPlay() override;

	/** Weak close by: it does not aim at what stands between its legs. */
	virtual float GetMinimumTargetRange() const override;
	/** A quill has no charge that goes off at the end of its flight, so it is thrown at a point behind the target. */
	virtual FVector& GetTargetLocation(const int32 WeaponIndex) override;
	virtual void PlayWeaponAnimation(const int32 WeaponIndex, const EWeaponFireMode FireMode,
	                                 const int32 WeaponCalibre) override;
	virtual void UpdateTargetPitchCPP(float NewPitch) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Purple Death")
	TObjectPtr<USkeletalMeshComponent> QuillMesh;

	// The spike that flies. Also drawn on the machine of a co-op guest.
	UPROPERTY(EditDefaultsOnly, Category = "Purple Death")
	TObjectPtr<UStaticMesh> FlyingQuill;

	UPROPERTY(EditDefaultsOnly, Category = "Purple Death")
	FName MuzzleSocket = TEXT("Muzzle");

	UPROPERTY(EditDefaultsOnly, Category = "Purple Death")
	FWeaponVFX QuillVfx;

private:
	FVector M_PointBehindTarget = FVector::ZeroVector;

	void BeginPlay_SetupQuill();
	bool GetIsValidQuillMesh() const;
};
