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

	/** @brief Command tanks (Pz III J / Pz IV F1 Befehlspanzer and their child Blueprints) swap their hull MG 34 for an
	 * MG 42 that streams in the commander overload style. Hull only: the coaxial MG 34s keep their trace weapon.
	 * @param Parameters Hull setup pins; the weapon name is rewritten to Ger_TankMG_42 when the swap applies.
	 * @param Vehicle Owner of the hull weapon component.
	 * @return True when the hull MG became the commander MG 42. */
	static bool TryResolveCommanderHullMG42(FInitWeaponStateDirectHit& Parameters, const UObject* Vehicle);

	/** @brief Keep the owner's ammo, upgrades and scheduling while replacing all launch presentation.
	 * @param Parameters Common turret setup pins.
	 * @param Index Slot on the owning turret.
	 * @param InWorld World that schedules the burst.
	 * @param bCommanderOverload Blue flash/tracer and the overload loop of the command tank hull MG 42.
	 */
	void InitStream(const FInitWeaponStateDirectHit& Parameters, int32 Index, UWorld& InWorld,
	                bool bCommanderOverload = false);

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
	/** @brief Roll where one pulse goes. A guest rolls its own spread around the host's aim point. */
	FVector RollStreamEnd(const FVector& Start);
	void ApplyContact(const FHitResult& Hit);
	bool GetIsValidEmitter() const;

	UPROPERTY(Transient)
	TWeakObjectPtr<UBulletStreamComponent> M_Emitter;
};
