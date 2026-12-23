// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.
#pragma once

#include "EmbeddedInfantryTurret.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponSystems.h"
#include "EmbeddedShrapnelTurret.generated.h"

class UInstancedStaticMeshComponent;
class UNiagaraComponent;
class UPointLightComponent;
class UShrapnelWeaponState;

/** One firing barrel: its mesh (with the RoofOutlet socket), rest position, muzzle light and smoke. */
USTRUCT()
struct FEmbeddedRoofBarrel
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Mesh = nullptr;

	UPROPERTY()
	TObjectPtr<UPointLightComponent> Flash = nullptr;

	UPROPERTY()
	TObjectPtr<UNiagaraComponent> Smoke = nullptr;

	UPROPERTY()
	FVector Rest = FVector::ZeroVector;
};

/** @brief Research-only Scavenger station. The host supplies ownership, visibility and lifetime. */
UCLASS()
class AEmbeddedShrapnelTurret : public AEmbeddedInfantryTurret
{
	GENERATED_BODY()
public:
	AEmbeddedShrapnelTurret();
	void Launch(UShrapnelWeaponState& State);
	/** @brief Guest: the same shot without damage, at the point the host aimed for. */
	void NetCopy_Launch(UShrapnelWeaponState& State, const FVector& Target);
	void RecordImpact(const FVector& End, bool bHit, bool bMetal);

protected:
	virtual void BeginPlay() override;
	virtual void UpdateTargetPitchCPP(float NewPitch) override;
	virtual FTransform GetTurretTransform() const override;

	/** @return The barrel that fires the next volley; the single station always fires WeaponMesh. */
	virtual FEmbeddedRoofBarrel GetNextBarrel();
	/** @return The balance entry of this station's gun. */
	virtual EWeaponName GetRoofWeaponName() const { return EWeaponName::RoofShrapnel; }
	/** Creates the muzzle light and smoke on a barrel's outlet socket. */
	void CreateMuzzleEffects(UStaticMeshComponent& Barrel, const TCHAR* FlashName, const TCHAR* SmokeName,
	                         UPointLightComponent*& OutFlash, UNiagaraComponent*& OutSmoke);
	bool GetIsValidStation() const;

	// Gun pivot in actor space; the actor origin is the gunner's feet.
	FVector M_Pivot;

	// WeaponMesh's resting position (recoil returns here), read at BeginPlay.
	FVector M_WeaponRest = FVector::ZeroVector;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> M_Shield;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> M_Ring;

	UPROPERTY()
	TObjectPtr<UPointLightComponent> M_Flash;

	UPROPERTY()
	TObjectPtr<UNiagaraComponent> M_Smoke;

private:
	void ShowLaunch(UShrapnelWeaponState& State, const FVector& Target);
	void FinishFlash();

	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> M_Trails;

	FTimerHandle M_FlashTimer;
	FVector M_Start = FVector::ZeroVector;

	UPROPERTY(Transient)
	FEmbeddedRoofBarrel M_Fired;
};

/**
 * @brief Twin-barrel roof shrapnel cannon for heavy German vehicles (King Tiger, Jagdpanther; concept RH_B).
 * Two slides on one widened swivel at 0.55 scale; the barrels fire in turn. A cradle plate ties the barrels and two
 * ready canisters stand behind the breech. Not exported: the game module is at the DLL export limit.
 */
UCLASS()
class AEmbeddedTwinShrapnelTurret : public AEmbeddedShrapnelTurret
{
	GENERATED_BODY()
public:
	AEmbeddedTwinShrapnelTurret();

protected:
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void UpdateTargetPitchCPP(float NewPitch) override;
	virtual FEmbeddedRoofBarrel GetNextBarrel() override;
	virtual EWeaponName GetRoofWeaponName() const override { return EWeaponName::HeavyRoofShrapnel; }

private:
	/** The second barrel copies WeaponMesh's static mesh (set in the Blueprint). */
	void CopyBarrelMesh();
	bool GetIsValidSecondBarrel() const;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> M_SecondBarrel;

	UPROPERTY()
	TObjectPtr<UPointLightComponent> M_SecondFlash;

	UPROPERTY()
	TObjectPtr<UNiagaraComponent> M_SecondSmoke;

	FVector M_SecondRest = FVector::ZeroVector;
	bool bM_FireSecond = false;
};
