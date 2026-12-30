// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "WeaponStateSting.generated.h"

class ASquadUnit;

/** Told on the host and on clients at the moment of a stab, with the place that is stabbed. */
DECLARE_DELEGATE_OneParam(FOnStingStab, const FVector& /*WorldTarget*/);

/**
 * @brief Trace weapon of a creature that has to touch its target: a short trace from inside its own body to the nearest
 * surface of the target, without a tracer. Armour, damage, kills and the co-op replay are those of any trace weapon.
 */
UCLASS()
class UWeaponStateSting : public UWeaponStateTrace
{
	GENERATED_BODY()

public:
	/**
	 * @brief Gives the sting a poison that keeps hurting soldiers after the stab. Vehicles do not feel it.
	 * @param DamagePerSecond Damage per second.
	 * @param Seconds How long one stab lasts.
	 */
	void SetPoison(float DamagePerSecond, float Seconds);

	/**
	 * @brief Host: hurts the target without a stab and without asking its armour, for a sting that is already through it.
	 * A kill counts as one of this weapon.
	 */
	void HurtThroughArmor(AActor& Target, float Damage);

	FOnStingStab OnStab;

protected:
	virtual void FireWeaponSystem() override;
	virtual bool GetFiresTracerOnTraceComplete() const override { return false; }
	virtual void OnAsyncTraceHitValidActor(const FHitResult& TraceHit, FVector& OutEndLocation,
	                                       const FRotator& ImpactRotation,
	                                       const ERTSSurfaceType SurfaceTypeHit) override;

	// The questions a sting asks its owner, also for the kinds of sting that derive from this one.
	/** @return What the owner has as target; null when it was ordered to attack the ground. */
	AActor* GetStabTarget() const;
	/** @return The place the owner aims at. */
	FVector GetOwnerAimPoint() const;

private:
	float M_PoisonDamagePerSecond = 0.f;
	float M_PoisonSeconds = 0.f;

	/** @return Middle of the creature. Its sting may already be inside the target, where a trace finds nothing. */
	FVector GetStabStart() const;

	/** @return Where to stab: the surface of the target, or on a client the point the host sent. */
	FVector GetStabGoal(const FVector& Start) const;

	/** A soldier who lies flat can be under the trace. The reach was measured, so the stab still hits him. */
	bool TryMakeHitOnSoldier(const FVector& Start, const FVector& Goal, FHitResult& OutHit) const;
};
