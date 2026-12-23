// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/AimAbilityComponent/TankAimAbilityComponent.h"
#include "RTS_Survival/Weapons/Projectile/ProjectileVfxSettings/ProjectileVfxSettings.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "RocketFramesAimAbilityComponent.generated.h"

class ACPPTurretsMaster;
class AProjectile;
class ASmallArmsProjectileManager;
class UAddOnArmorPanelsComponent;
class UNiagaraSystem;
class URTSHidableInstancedStaticMeshComponent;
class USoundBase;
class UStaticMesh;
struct FRTSNetShellLaunch;

/** @brief One salvo's balance; the values are untested proposals. */
USTRUCT()
struct FRocketFramesSettings
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly)
	float Range = 6000.f;

	UPROPERTY(EditDefaultsOnly)
	float Damage = 300.f;

	UPROPERTY(EditDefaultsOnly)
	float ArmorPen = 140.f;

	UPROPERTY(EditDefaultsOnly)
	float BlastRadius = 250.f;

	UPROPERTY(EditDefaultsOnly)
	float BlastDamage = 80.f;

	UPROPERTY(EditDefaultsOnly)
	float ProjectileSpeed = 4000.f;

	UPROPERTY(EditDefaultsOnly)
	int32 WeaponCalibre = 132;

	UPROPERTY(EditDefaultsOnly)
	float SecondsBetweenRockets = 0.25f;
};

/**
 * @brief Aimed salvo of a turret with rocket frames (Forge KV-2 Molot): the turret turns to the spot and every loaded
 * rocket flies at the aimed area. Fired rockets stay hidden until the cooldown ends. A frame that is shot off (its
 * panel on the turret's UAddOnArmorPanelsComponent) takes its loaded rockets along.
 */
UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class URocketFramesAimAbilityComponent : public UTankAimAbilityComponent
{
	GENERATED_BODY()

public:
	URocketFramesAimAbilityComponent();

	int32 GetLoadedRockets() const;

	/**
	 * @brief Gives a replayed rocket on a guest its mesh, trail, impact effects and launch effects.
	 * @param Shell The pooled projectile that replays the host's flight.
	 * @param Launch Where and how the host launched it.
	 */
	void NetCopy_Shell(AProjectile& Shell, const FRTSNetShellLaunch& Launch) const;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	virtual bool GetUsesWeaponBehaviour() const override;
	virtual bool GetAbilityMaxRange(float& OutMaxRange) const override;
	virtual void ExecuteAbilityInRange(const FVector& TargetLocation) override;
	virtual void ClearDerivedTimers() override;

private:
	UPROPERTY(EditDefaultsOnly, Category="Rockets")
	FRocketFramesSettings M_RocketSettings;

	UPROPERTY(EditDefaultsOnly, Category="Rockets")
	TObjectPtr<UStaticMesh> M_RocketMesh;

	// Rocket places in the turret's space, rotation included; left ones have a negative Y.
	UPROPERTY(EditDefaultsOnly, Category="Rockets")
	TArray<FTransform> M_RocketSlots;

	UPROPERTY(EditDefaultsOnly, Category="Rockets")
	TObjectPtr<UNiagaraSystem> M_LaunchEffect;

	UPROPERTY(EditDefaultsOnly, Category="Rockets")
	TObjectPtr<USoundBase> M_LaunchSound;

	UPROPERTY(EditDefaultsOnly, Category="Rockets")
	FWeaponVFX M_ImpactVfx;

	UPROPERTY(EditDefaultsOnly, Category="Rockets")
	FArchProjectileSettings M_ArcSettings;

	// Trail of a flying rocket.
	UPROPERTY(EditDefaultsOnly, Category="Rockets")
	FProjectileVfxSettings M_ProjectileVfxSettings;

	UPROPERTY()
	TWeakObjectPtr<ACPPTurretsMaster> M_Turret;

	UPROPERTY()
	TWeakObjectPtr<ASmallArmsProjectileManager> M_ProjectileManager;

	// Rockets on the frames, one instance per slot.
	UPROPERTY()
	TObjectPtr<URTSHidableInstancedStaticMeshComponent> M_Rockets;

	UPROPERTY()
	TWeakObjectPtr<UAddOnArmorPanelsComponent> M_FramePanels;

	// Slots fired since the last reload.
	TSet<int32> M_FiredSlots;
	FVector M_SalvoTarget = FVector::ZeroVector;
	float M_TurnWaitSeconds = 0.f;
	FTimerHandle M_SetupTimerHandle;
	FTimerHandle M_SalvoTimerHandle;
	FTimerHandle M_ReloadTimerHandle;
	FDelegateHandle M_PanelsChangedHandle;

	void SetupOnTurret();
	void SetupProjectileManager();
	void BindFramePanels();
	void CreateRockets(ACPPTurretsMaster& Turret);

	void OnSalvoTimer();
	bool GetShouldWaitForTurret();
	void LaunchRocket(int32 SlotIndex);
	void SetupRocketFlight(AProjectile& Projectile, const FTransform& LaunchTransform) const;
	void PlayLaunchEffects(const FVector& LaunchLocation, const FRotator& LaunchRotation) const;
	void StartReloadTimer();
	void ReloadRockets();
	int32 FindNextLoadedSlot() const;
	bool GetIsSlotOnIntactFrame(int32 SlotIndex) const;
	void OnFramePanelsChanged(int32 HiddenPanelMask, bool bThrowsDebris);
	// Only on the host; guests get the hidden rockets through RTSRackReplay.
	void RefreshVisibleRockets();
	int32 GetOwningPlayer() const;

	bool GetIsValidTurret() const;
	bool GetIsValidRockets() const;
	bool GetIsValidProjectileManager() const;
};
