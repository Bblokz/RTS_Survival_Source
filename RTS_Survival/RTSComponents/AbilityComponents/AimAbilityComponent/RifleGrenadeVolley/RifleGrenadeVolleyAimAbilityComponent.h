// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/AimAbilityComponent/AimAbilityComponent.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/GrenadeComponent/GrenadeComponent.h"
#include "RifleGrenadeVolleyAimAbilityComponent.generated.h"

class AEmbeddedGrenadeLauncherTurret;
class AGrenadeActor;
class ATankMaster;
class UNiagaraSystem;
class USoundBase;
class UStaticMesh;

/**
 * @brief The Rifle-grenade volley card of a vehicle carrying the Rifle-Grenade Gunner kit: the player aims it, the
 * vehicle drives into range and the rifleman on its deck raises his Schiessbecher and lobs a few grenades at the spot.
 * They are the squad volley's grenades (AGrenadeActor with RifleGrenadeBalance numbers): an anti-personnel burst, or a
 * shaped charge that sticks to an enemy vehicle under the aimed spot. Their lob rises over walls like squad grenades.
 * Added at runtime by AEmbeddedGrenadeLauncherTurret::OnMountedOnHost (AddToHost); not placed in Blueprints.
 */
UCLASS(ClassGroup=(Custom))
class URifleGrenadeVolleyAimAbilityComponent : public UAimAbilityComponent
{
	GENERATED_BODY()

public:
	static void NetCopy_Launch(const struct FRTSNetCuePlayArgs& Args);
	URifleGrenadeVolleyAimAbilityComponent();

	/**
	 * @brief Gives the host the volley card, fired from this gunner's rifle; a host that has it keeps its card and
	 * fires from the new gunner.
	 * @param Host Vehicle the gunner stands on.
	 * @param Gunner The Rifle-Grenade Gunner.
	 * @return The new or existing card component; null when the host is not a vehicle.
	 */
	static URifleGrenadeVolleyAimAbilityComponent* AddToHost(AActor& Host, AEmbeddedGrenadeLauncherTurret& Gunner);

	// The aim preview shows the anti-personnel burst.
	virtual float GetAimAbilityRadius() const override;

	// Grenades this component launched since the level started, per kind; read by the field kit test.
	int32 GetAntiPersonnelLaunched() const { return M_AntiPersonnelLaunched; }
	int32 GetShapedChargesLaunched() const { return M_ShapedChargesLaunched; }
	// Largest yaw between the rifle's muzzle and the grenade's landing spot at launch, in degrees; -1 before the gunner
	// fired. Read by the field kit test: the gunner must face the spot he fires at.
	float GetMaxLaunchYawErrorDegrees() const { return M_MaxLaunchYawErrorDegrees; }
	// The same for the gunner's body (his turret root), which the volley turns toward the spot.
	float GetMaxGunnerYawErrorDegrees() const { return M_MaxGunnerYawErrorDegrees; }

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	virtual bool GetUsesWeaponBehaviour() const override;
	virtual bool GetAbilityMaxRange(float& OutMaxRange) const override;
	virtual void ExecuteAbilityInRange(const FVector& TargetLocation) override;
	virtual void OnAbilityInRangeFinished() override;
	virtual void RequestMoveToLocation(const FVector& MoveToLocation) override;
	virtual void StopMovementForAbility() override;
	virtual void ClearDerivedTimers() override;

private:
	UPROPERTY()
	TWeakObjectPtr<ATankMaster> M_TankMaster;

	// The rifleman the grenades leave from; when he is gone they leave from above the vehicle.
	UPROPERTY()
	TWeakObjectPtr<AEmbeddedGrenadeLauncherTurret> M_Gunner;

	// Grenades owned by this card; reused once they have exploded.
	UPROPERTY()
	TArray<TObjectPtr<AGrenadeActor>> M_GrenadePool;

	UPROPERTY()
	TObjectPtr<UStaticMesh> M_AntiPersonnelMesh;

	UPROPERTY()
	TObjectPtr<UStaticMesh> M_ShapedChargeMesh;

	UPROPERTY()
	TObjectPtr<UNiagaraSystem> M_ExplosionEffect;

	UPROPERTY()
	TObjectPtr<USoundBase> M_ExplosionSound;

	UPROPERTY()
	TObjectPtr<UNiagaraSystem> M_MuzzleFlash;

	UPROPERTY()
	TObjectPtr<USoundBase> M_LaunchSound;

	// The spot of the running volley and the vehicle under it (shaped charges), held for the whole volley.
	FVector M_VolleyTargetLocation = FVector::ZeroVector;
	TWeakObjectPtr<AActor> M_VolleyTargetVehicle;
	FVector M_VolleyTargetLocalOffset = FVector::ZeroVector;
	int32 M_GrenadesLeftInVolley = 0;
	// Seconds this volley has waited for the gunner to turn toward the spot.
	float M_FacingWaitSeconds = 0.f;
	FTimerHandle M_VolleyTimerHandle;

	int32 M_AntiPersonnelLaunched = 0;
	int32 M_ShapedChargesLaunched = 0;
	float M_MaxLaunchYawErrorDegrees = -1.f;
	float M_MaxGunnerYawErrorDegrees = -1.f;

	void LaunchNextGrenade();
	void HoldGunnerOnVolley() const;
	// True while the gunner still turns toward the spot and the volley may wait for him; counts the wait.
	bool GetShouldWaitForGunnerToFace();
	void LaunchGrenade(const FVector& LaunchLocation, const FRotator& MuzzleRotation);
	FGrenadeComponentSettings MakeLaunchSettings(const bool bShapedCharge) const;
	bool GetLaunchTransform(FVector& OutLocation, FRotator& OutRotation) const;
	AGrenadeActor* AcquireGrenade();
	void PlayLaunchEffects(UWorld* World, const FVector& LaunchLocation, const FRotator& MuzzleRotation) const;
	int32 GetOwningPlayer() const;

	bool GetIsValidTankMaster() const;
};
