// Copyright (c) Bas Blokzijl. All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "WeaponStateBulletStream.generated.h"

class UBulletStreamComponent;
struct FInitWeaponStateMultiProjectile;

/** @brief Use for sustained bursts whose entire presentation lives on one mount. */
UCLASS()
class UWeaponStateBulletStream : public UWeaponState
{
	GENERATED_BODY()

public:
	/** Resolve shared machine-gun mounts before choosing the weapon state and looking up its balance data. */
	static EWeaponName ResolveVehicleWeapon(FInitWeaponStateDirectHit& Parameters, const UObject* Vehicle);

	// Replace the legacy ten-round Blueprint timing while retaining the mount's socket, owner and casing setup.
	static void ApplyVehicleMG42Setup(FInitWeaponStateDirectHit& Parameters);

	/** @brief Keep the owner's ammo, upgrades and scheduling while replacing all launch presentation.
	 * @param Parameters Common turret setup pins.
	 * @param Index Slot on the owning turret.
	 * @param InWorld World that schedules the burst.
	 */
	void InitStream(const FInitWeaponStateDirectHit& Parameters, int32 Index, UWorld& InWorld);

	/** @brief Convert the turret's volley settings to staggered AP shells.
	 * @param Parameters Existing four-barrel Blueprint setup.
	 * @param Index Weapon slot.
	 * @param InWorld Burst timer world.
	 */
	void InitFlakvierling(FInitWeaponStateMultiProjectile& Parameters, int32 Index, UWorld& InWorld);

protected:
	virtual bool GetShouldPlayWeaponAnimationBeforeFire() const override;
	virtual void FireWeaponSystem() override;
	virtual void OnStopFire() override;
	virtual void CreateLaunchVfx(const FVector& LaunchLocation, const FVector& ForwardVector,
	                             bool bCreateShellCase) override;

private:
	TArray<FName> M_Barrels;
	int32 M_NextBarrel = 0;

	/** @brief Clip the stream at the first blocker, allowing shields to absorb or pass the pulse.
	 * @param Start Current socket position.
	 * @param End Maximum reach including aim dispersion.
	 * @param Hit Output contact if blocked.
	 * @return True for a damageable contact not consumed by a shield.
	 */
	bool ResolveContact(const FVector& Start, const FVector& End, FHitResult& Hit) const;
	void ApplyContact(const FHitResult& Hit);
	bool GetIsValidEmitter() const;

	UPROPERTY(Transient)
	TWeakObjectPtr<UBulletStreamComponent> M_Emitter;
};
