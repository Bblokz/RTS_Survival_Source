// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "EmbeddedInfantryTurret.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "EmbeddedGrenadeLauncherTurret.generated.h"

class UStaticMesh;
class UStaticMeshComponent;

/**
 * @brief An embedded infantry gunner whose weapon lobs arcing (pooled) projectiles, set up from class defaults instead
 * of an EventGraph Setup call: the Roof Grenade Launcher field kit's gunner (Puma, Sd.Kfz. 234/3). Mounted at runtime
 * by UEmbeddedTurretMountComponent like every embedded infantry turret.
 * @note Set GrenadeWeapon (weapon name, fire socket on WeaponMesh, VFX, arch settings) in the Blueprint class
 * defaults; owning player, weapon owner and mesh are filled in at BeginPlay.
 */
UCLASS()
class RTS_SURVIVAL_API AEmbeddedGrenadeLauncherTurret : public AEmbeddedInfantryTurret
{
	GENERATED_BODY()

public:
	AEmbeddedGrenadeLauncherTurret();

	/**
	 * @brief Called by UEmbeddedTurretMountComponent once the gunner stands on his host: places HostSandbagsMesh at
	 * the host mesh's HostSandbagsSocketName (hosts without that socket get none), and with
	 * bGivesHostRifleGrenadeVolley set the host gets the Rifle-grenade volley card.
	 * @param Host The vehicle the gunner is mounted on.
	 */
	void OnMountedOnHost(AActor& Host);

	/**
	 * @brief Turns the gunner to the volley's spot and raises the weapon to HighAngleAimPitch, for a volley ordered on
	 * the host's card. He holds that facing for HoldSeconds; the weapon is lowered LowerWeaponDelaySeconds after the
	 * last call, as after engaging.
	 * @param AimLocation The ordered spot.
	 * @param HoldSeconds How long he keeps facing it.
	 */
	void AimVolleyAt(const FVector& AimLocation, float HoldSeconds);

	/**
	 * @brief Where a grenade leaves the gunner's weapon: GrenadeWeapon's fire socket on WeaponMesh.
	 * @param OutLocation Socket location.
	 * @param OutRotation Socket rotation (+X along the barrel).
	 * @return False when the weapon mesh or its socket is missing.
	 */
	bool GetMuzzleTransform(FVector& OutLocation, FRotator& OutRotation) const;

protected:
	virtual void BeginPlay() override;

	/** @brief With HighAngleAimPitch set, holds the weapon raised to it while engaging instead of pointing at the target. */
	virtual void UpdateTargetPitchCPP(float NewPitch) override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Grenade Launcher")
	FInitWeaponStateArchProjectile GrenadeWeapon;

	// Degrees the gunner raises his weapon to while he has a target (the rifle-grenade gunner's lob pose); match it to
	// the launch angle that GrenadeWeapon's arch settings give. 0 aims at the target, as the Puma's launcher does.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Grenade Launcher", meta = (ClampMin = "0", ClampMax = "90"))
	float HighAngleAimPitch = 0.f;

	// The Rifle-Grenade Gunner: his host gets the hand-aimed Rifle-grenade volley card (fired from his rifle).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Grenade Launcher")
	bool bGivesHostRifleGrenadeVolley = false;

	// A ring of sandbags around the gunner's feet, fixed to the host (it does not turn with him) and removed with him.
	// Placed at HostSandbagsSocketName on the mesh he is mounted on; hosts whose mesh lacks that socket get none.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Grenade Launcher|Sandbags")
	TObjectPtr<UStaticMesh> HostSandbagsMesh;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Grenade Launcher|Sandbags")
	FName HostSandbagsSocketName = TEXT("KitRifleGrenadeGunnerSandbags");

	// Seconds without a target after which a raised weapon is lowered again.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Grenade Launcher", meta = (ClampMin = "0.1"))
	float LowerWeaponDelaySeconds = 2.5f;

private:
	void BeginPlay_SetupGrenadeWeapon();

	// Spawns HostSandbagsMesh at HostSandbagsSocketName on the component this gunner is attached to.
	void PlaceHostSandbags();

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> M_HostSandbags;

	// Restarted on every aim update while engaging; when it runs out the weapon is lowered to level.
	FTimerHandle M_LowerWeaponTimer;

	// The card's volley: the spot to face and the game time until which he faces it.
	FVector M_VolleyAimLocation = FVector::ZeroVector;
	float M_VolleyFacingEndSeconds = -1.f;
	FTimerHandle M_VolleyFacingTimer;

	// Re-applies the volley facing over his own targeting and idling until M_VolleyFacingEndSeconds.
	void HoldVolleyFacing();
	void LowerRaisedWeapon();
};
