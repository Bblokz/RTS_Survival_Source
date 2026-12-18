// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/Barrage/BarrageProjectileMover.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbility.h"
#include "RTS_Survival/Weapons/Projectile/ProjectileVfxSettings/ProjectileVfxSettings.h"
#include "RTS_Survival/Weapons/WeaponData/WeaponData.h"
#include "GA_Barrage.generated.h"

class ASmallArmsProjectileManager;
class USoundBase;

USTRUCT(BlueprintType)
struct FBarrageSettings
{
	GENERATED_BODY()

	// Legacy: shells used to start this high above the area. The flight now comes from the projectile mover.
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	float MinHeightStart = 2500.0f;

	// Legacy: see MinHeightStart.
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	float MaxHeightStart = 3500.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	int32 AmountShells = 8;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	int32 BurstAmount = 2;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	float MinTimeBetweenBurst = 0.4f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	float MaxTimeBetweenBurst = 0.8f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	float Radius = 800.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	bool bVariationWeaponCalibre = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	float OnVariationMinMlt = 0.85f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	float OnVariationMaxMlt = 1.15f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FProjectileVfxSettings ProjectileVfxSettings;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	bool bUseOffMapLaunchSound = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	TObjectPtr<USoundBase> OffMapLaunchSound = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	float TimeBetweenOffMapSoundAndStart = 0.0f;
};

/**
 * @brief Template ability used by designers to fire pooled shells at a target area, as if from long-range (railway)
 * artillery far off the map: each run comes in on one bearing and every shell plunges along a ballistic arc.
 */
UCLASS(BlueprintType, Blueprintable, EditInlineNew, DefaultToInstanced)
class UGA_Barrage : public UGlobalAbility
{
	GENERATED_BODY()

public:
	void NetCopy_Shell(class AProjectile& Shell, const struct FRTSNetShellLaunch& Launch) const;
	void NetCopy_OffMapSound() const
	{
		PlayOffMapLaunchSoundIfRequested();
	}
	virtual void ExecuteAbilityAtLocation(const FVector& TargetLocation) override;

	virtual void BeginDestroy() override;
	
protected:
	virtual void OnInit(AActor* WorldContextActor) override;

private:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (AllowPrivateAccess = "true"))
	FBarrageSettings M_BarrageSettings;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (AllowPrivateAccess = "true"))
	FWeaponData M_WeaponData;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (AllowPrivateAccess = "true"))
	FWeaponVFX M_WeaponVfx;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (AllowPrivateAccess = "true"))
	FBarrageProjectileMover M_ProjectileMover;

	UPROPERTY(Transient)
	TWeakObjectPtr<ASmallArmsProjectileManager> M_ProjectileManager;

	UPROPERTY(Transient)
	FVector M_PendingTargetLocation = FVector::ZeroVector;

	UPROPERTY(Transient)
	int32 M_ShellsLaunched = 0;

	UPROPERTY(Transient)
	int32 M_ShellsActuallyLaunched = 0;

	UPROPERTY(Transient)
	FTimerHandle M_BurstTimerHandle;

	UPROPERTY(Transient)
	TArray<FTimerHandle> M_ShellLaunchTimerHandles;

	UPROPERTY(Transient)
	bool bM_IsWaitingForProjectileManager = false;

	// M_PendingTargetLocation, M_ShellsLaunched, M_ShellsActuallyLaunched, M_BurstTimerHandle and
	// M_ShellLaunchTimerHandles above are no longer used (the runs below hold that state); they stay so the reflected
	// layout of the cooked templates does not change.

	/** One execution: executions can overlap (enemy AI, missions, short cooldowns) and each fires all its shells. */
	struct FBarrageRun
	{
		int32 RunId = INDEX_NONE;
		FVector TargetLocation = FVector::ZeroVector;
		// Horizontal direction the shells of this run fly in.
		float FlightYawDegrees = 0.0f;
		int32 ShellsLaunched = 0;
		int32 ShellsActuallyLaunched = 0;
		FTimerHandle BurstTimerHandle;
		TArray<FTimerHandle> ShellLaunchTimerHandles;
	};

	TArray<FBarrageRun> M_Runs;
	int32 M_NextRunId = 0;
	// Executions that came before the projectile manager was ready; started when it is.
	TArray<FVector> M_TargetsWaitingForProjectileManager;

	void SetupCallbackToProjectileManager(const AActor* WorldContextObject);
	void OnProjectileManagerLoaded(const TObjectPtr<ASmallArmsProjectileManager>& ProjectileManager);
	bool GetIsValidProjectileManager() const;
	void StartBarrage(const FVector& TargetLocation);
	FBarrageRun* FindRun(int32 RunId);
	void FireNextBurst(int32 RunId);
	void FireSingleShell(int32 RunId);
	void LaunchSingleShell(int32 RunId);
	void NotifyShellLaunchFinished(int32 RunId);
	void FinishRun(int32 RunId);
	void BroadcastBarrageFinishedIfNeeded();
	bool GetShouldDelayShellLaunchForOffMapSound() const;
	void ScheduleDelayedShellLaunch(int32 RunId);
	FWeaponVFX BuildWeaponVfxForShellLaunch() const;
	void PlayOffMapLaunchSoundIfRequested() const;
	USoundBase* GetOffMapLaunchSound() const;
	FVector BuildRandomPointInRadius(const FVector& CenterLocation) const;
	/** @return A random point in the barrage radius, on the ground under it. */
	FVector BuildGroundAimPoint(const FVector& TargetLocation) const;
	/** @return The ballistic descent of one shell of the run onto a fresh aim point. */
	FBarrageShellFlight BuildShellFlight(const FBarrageRun& Run) const;
	FWeaponData BuildVariedWeaponData() const;
	void ScheduleNextBurst(int32 RunId);
	void ClearRunTimers(FBarrageRun& Run) const;
	void ClearAllRunTimers();
	bool HasCachedProjectileManager() const;
};
