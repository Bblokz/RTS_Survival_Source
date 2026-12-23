// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "CraneLoaderComponent.generated.h"

class ACPPTurretsMaster;
class UAnimSequence;
class USkeletalMeshComponent;
class UWeaponState;

/**
 * @brief Add to a turret whose gun is loaded by a crane: plays the loading drill over the weapon's magazine reload and
 * holds both while the vehicle drives, because the crane cannot lift a shell on the move.
 * @note The drill's first and last pose must be the ready pose. Turning on the spot does not hold the crane.
 */
UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class RTS_SURVIVAL_API UCraneLoaderComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UCraneLoaderComponent();

	/** @return Whether the crane is held because the vehicle moves. */
	bool GetIsHeldByMovement() const { return bM_IsHeldByMovement; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UPROPERTY(EditDefaultsOnly, Category = "Crane")
	TObjectPtr<UAnimSequence> M_LoadAnimation;

	// Skeletal mesh component of the turret Blueprint that shows the crane.
	UPROPERTY(EditDefaultsOnly, Category = "Crane")
	FName M_CraneComponentName = TEXT("Crane");

	UPROPERTY(EditDefaultsOnly, Category = "Crane", meta = (ClampMin = "0"))
	int32 M_WeaponIndex = 0;

	// Hull speed in cm/s above which the crane stops.
	UPROPERTY(EditDefaultsOnly, Category = "Crane", meta = (ClampMin = "0.0"))
	float M_MaxLoadingSpeed = 25.f;

	UPROPERTY(EditDefaultsOnly, Category = "Crane", meta = (ClampMin = "0.02"))
	float M_CheckIntervalSeconds = 0.1f;

	UPROPERTY()
	TWeakObjectPtr<USkeletalMeshComponent> M_Crane;

	UPROPERTY()
	TWeakObjectPtr<ACPPTurretsMaster> M_Turret;

	FTimerHandle M_CheckTimer;
	bool bM_IsHeldByMovement = false;

	void BeginPlay_FindCrane();
	bool GetIsValidCrane() const;
	bool GetIsValidTurret() const;
	bool GetIsValidLoadAnimation() const;
	bool GetIsVehicleMoving() const;
	UWeaponState* GetLoadedWeapon() const;
	void UpdateCrane();

	/**
	 * @brief Shows the drill at the reload's progress and lets it run on until the next check.
	 * @param Progress Progress of the reload, 0 while the gun is not reloading.
	 * @param RemainingSeconds Time until the reload ends; sets the play rate.
	 */
	void ShowDrill(float Progress, float RemainingSeconds);
};
