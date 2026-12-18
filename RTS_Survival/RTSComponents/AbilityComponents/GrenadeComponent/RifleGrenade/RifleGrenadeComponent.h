// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/GrenadeComponent/GrenadeComponent.h"
#include "RifleGrenadeComponent.generated.h"

class UAnimSequenceBase;
class UNiagaraSystem;
class USoundBase;
class UStaticMeshComponent;

/**
 * @brief Schiessbecher field kit volley: every Kar98k rifleman of the squad fires one rifle grenade from the cup launcher
 * on his rifle (soldiers with other weapons hold fire). They raise the rifle to a high angle, so the grenades lob over
 * walls onto defenders behind them; an order on an enemy vehicle fires shaped charges. Added by UTE_RifleGrenadeKit.
 */
UCLASS()
class URifleGrenadeComponent : public UGrenadeComponent
{
	GENERATED_BODY()

public:
	URifleGrenadeComponent();

	/**
	 * @brief Gives a squad the volley card; squads of other classes and squads that have it already are left alone.
	 * @param Squad Squad that got the kit.
	 * @return The new or existing component; null when the squad is not eligible.
	 */
	static URifleGrenadeComponent* AddToEligibleSquad(ASquadController& Squad);

	static bool GetIsEligibleSquad(const ASquadController& Squad);

	// Seconds from the start of the firing clip until the grenade leaves the muzzle; the clip is authored to it.
	static float GetFireSecondsIntoClip();
	FGrenadeComponentSettings NetCopy_RifleSettings(bool bShaped) const;

	// The Kar98k mesh with the muzzle socket the grenade leaves from; null when the soldier carries another weapon.
	static UStaticMeshComponent* FindMuzzleMesh(const ASquadUnit& Thrower);

	static FName GetMuzzleSocketName();

	// Only Kar98k riflemen (the rifle with the cup) fire; the squad's other gunners hold fire.
	virtual bool GetCanUnitThrow(const ASquadUnit& SquadUnit) const override;

protected:
	virtual void PlayThrowAnimation(ASquadUnit& Thrower) const override;
	virtual bool GetHidesWeaponWhileThrowing() const override { return false; }
	virtual float GetReleaseDelaySeconds() const override;
	virtual float GetPostReleaseHoldSeconds() const override;
	virtual USceneComponent* GetGrenadeAttachParent(const ASquadUnit& Thrower, FName& OutSocketName) const override;
	virtual bool GetLaunchesFromAttachedPoint() const override { return true; }
	virtual FGrenadeComponentSettings GetLaunchSettings() const override;
	virtual void OnGrenadeLaunched(ASquadUnit& Thrower, const FVector& LaunchLocation) const override;

private:
	// High-angle firing pose: raise, fire at GetFireSecondsIntoClip, recoil, hold, lower.
	UPROPERTY()
	TObjectPtr<UAnimSequenceBase> M_FireAnimation;

	UPROPERTY()
	TObjectPtr<UNiagaraSystem> M_MuzzleFlash;

	UPROPERTY()
	TObjectPtr<USoundBase> M_LaunchSound;

	// Gewehr-Panzergranate fired when the order targets an enemy vehicle.
	UPROPERTY()
	TObjectPtr<UStaticMesh> M_ShapedChargeMesh;

	UPROPERTY()
	TObjectPtr<UNiagaraSystem> M_ShapedChargeEffect;

	void SetupAntiPersonnelSettings();
};
