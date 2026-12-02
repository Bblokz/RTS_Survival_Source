// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "SniperAimLaserComponent.generated.h"

struct FSniperAimLine;
struct FSniperAimLaserSettings;
class UWeaponStateSniper;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;

/**
 * @brief Draws the aim laser of a sniper rifle from its muzzle to what the next shot will hit.
 * UWeaponStateSniper adds it to the weapon actor at runtime; it ticks only while the sniper engages a target.
 * Looks come from Project Settings > RTS Weapon VFX > Sniper Aim Laser.
 */
UCLASS(ClassGroup=(Weapons))
class RTS_SURVIVAL_API USniperAimLaserComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	USniperAimLaserComponent();

	/** Creates the beam and dot meshes on the owning weapon actor; call once right after registering. */
	void InitAimLaser(UWeaponStateSniper* SniperWeapon);

	// The sniper is engaging again: tick until it stops.
	void WakeAimLaser();

	// Flashes the laser bright for a moment.
	void OnShotFired();

	void HideAimLaser();

	bool GetIsLaserVisible() const { return bM_IsLaserVisible; }

	// Whether the laser, when last drawn, rested on a soldier the shot will kill.
	bool GetLastAimHitsInfantry() const { return bM_LastAimHitsInfantry; }

	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
	                           FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UStaticMeshComponent* CreateLaserMeshComponent(UStaticMesh* Mesh, const FName ComponentName);

	/** @return Whether the weapon, or the soldier carrying it, is hidden (fog of war, training hold, holstered). */
	bool GetIsCarrierHidden() const;

	void ShowAimLine(const FSniperAimLine& AimLine);
	void UpdateLaserIntensity(const FSniperAimLaserSettings& Settings);
	void SetLaserMeshesVisible(const bool bVisible);
	void StopTicking();

	bool GetIsValidSniperWeapon() const;

	// The weapon state is owned by the infantry weapon actor that also owns this component.
	UPROPERTY()
	TWeakObjectPtr<UWeaponStateSniper> M_SniperWeapon;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> M_BeamMesh;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> M_DotMesh;

	// Shared by beam and dot so one intensity update drives both.
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> M_LaserMaterial;

	// World time of the last shot; drives the muzzle flash of the laser.
	float M_LastShotTime = -1000.f;

	bool bM_IsLaserVisible = false;
	bool bM_LastAimHitsInfantry = false;
};
