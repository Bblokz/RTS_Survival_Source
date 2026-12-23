// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "WeaponStateSniper.generated.h"

class ASquadUnit;
class USniperAimLaserComponent;

/** Where the sniper's next shot goes, resolved with the same query the shot uses. */
struct FSniperAimLine
{
	FVector Start = FVector::ZeroVector;
	FVector End = FVector::ZeroVector;

	// False when the shot hits nothing before the end of its trace; the laser then shows no dot.
	bool bHitsSomething = false;

	// The shot will kill this soldier outright.
	bool bHitsInfantry = false;
};

/**
 * @brief Trace weapon of the infantry sniper rifles. AInfantryWeaponMaster::SetupTraceWeapon creates it instead of a
 * plain trace weapon for the names in GetIsSniperWeaponName, so the weapon Blueprints need no changes.
 * Fires without spread along the aim laser it shows; infantry hit by the shot die, anything else takes small arms damage.
 */
UCLASS()
class UWeaponStateSniper : public UWeaponStateTrace
{
	GENERATED_BODY()

public:
	/** @return Whether an infantry weapon with this name fires as a sniper (instant infantry kill, aim laser). */
	static bool GetIsSniperWeaponName(const EWeaponName WeaponName);

	/** Adds the aim laser to the actor of the weapon mesh; call once after InitTraceWeapon. */
	void InitSniperAimLaser();

	/** @return Whether the owner still asks this weapon to fire at a living target, so the laser should show. */
	bool GetIsEngagingTarget() const;

	/**
	 * @brief Resolves the line of the next shot with the shot's own trace channel and ignores, so the laser shows
	 * exactly what the shot will hit.
	 * @param OutAimLine [out] Muzzle, end point and what is hit there.
	 * @return False when there is no world, mesh or target to aim at.
	 */
	bool ResolveAimLine(FSniperAimLine& OutAimLine) const;

	/** @brief Guest: the host's sniper aims at this point; without another call the laser goes out. */
	void NetCopy_Aim(const FVector& AimPoint);

protected:
	virtual void FireWeaponSystem() override;

	virtual void OnAsyncTraceHitValidActor(const FHitResult& TraceHit, FVector& OutEndLocation,
	                                       const FRotator& ImpactRotation,
	                                       const ERTSSurfaceType SurfaceTypeHit) override;

	virtual void OnFireRequested() override;
	virtual void OnDisableWeapon() override;

private:
	/**
	 * @brief The shot has no spread: it flies from the fire socket straight through the owner's aim point.
	 * @param OutStart [out] Fire socket location.
	 * @param OutEnd [out] End of the shot's trace.
	 * @return False when the weapon has no mesh or owner to aim with.
	 */
	bool GetShotTraceEndpoints(FVector& OutStart, FVector& OutEnd) const;

	void FireAccurateTrace(const FVector& LaunchLocation, const FVector& TraceEnd);

	/** @return The living soldier that owns the hit component (also through its weapon child actors), else null. */
	static ASquadUnit* GetHitInfantry(const FHitResult& Hit);

	/**
	 * @brief Kills the soldier through the regular damage chain, so squad health, ragdoll and kill credit still run.
	 * @param Infantry The soldier the shot hit.
	 * @param TraceHit The shot's blocking hit.
	 * @param ImpactRotation Impact orientation aligned with the surface normal.
	 * @param SurfaceTypeHit Picks the impact effect and sound.
	 */
	void KillHitInfantry(ASquadUnit* Infantry, const FHitResult& TraceHit, const FRotator& ImpactRotation,
	                     const ERTSSurfaceType SurfaceTypeHit);

	bool GetIsValidAimLaser() const;

	/** @brief Host: tell a guest where this rifle aims, no more often than the guest needs to keep the laser. */
	void NoteAim();
	float M_LastAimNoteTime = -1.f;
	FVector M_LastAimNotePoint = FVector::ZeroVector;

	// The aim laser lives on the weapon actor; that actor owns it, not this state.
	UPROPERTY()
	TWeakObjectPtr<USniperAimLaserComponent> M_AimLaser;

	// World time of the owner's last fire request; the owner asks every 0.3 s while it engages a target.
	float M_LastFireRequestTime = -1.f;
};
