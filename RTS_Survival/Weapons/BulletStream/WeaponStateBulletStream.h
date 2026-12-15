// Copyright (c) Bas Blokzijl. All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "WeaponStateBulletStream.generated.h"

class UBulletStreamComponent;

/** @brief Use for sustained bursts whose entire presentation lives on one mount. */
UCLASS()
class RTS_SURVIVAL_API UWeaponStateBulletStream : public UWeaponState
{
	GENERATED_BODY()

public:
	/** @brief Keep the owner's ammo, upgrades and scheduling while replacing all launch presentation.
	 * @param Parameters Common turret setup pins.
	 * @param Index Slot on the owning turret.
	 * @param InWorld World that schedules the burst.
	 */
	void InitStream(const FInitWeaponStateDirectHit& Parameters, int32 Index, UWorld& InWorld);

protected:
	virtual void FireWeaponSystem() override;
	virtual void OnStopFire() override;
	virtual void CreateLaunchVfx(const FVector& LaunchLocation, const FVector& ForwardVector,
	                             bool bCreateShellCase) override;

private:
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
