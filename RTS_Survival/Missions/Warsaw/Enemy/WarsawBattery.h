// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
// First: the project headers below use engine types they do not include.
#include "RTS_Survival/Missions/Warsaw/WarsawEngine.h"
#include "RTS_Survival/Enemy/ArtilleryBattery/EnemyArtilleryBattery.h"
#include "RTS_Survival/Missions/Warsaw/Enemy/WarsawEnemyRules.h"

#include "WarsawBattery.generated.h"

class ACPPTurretsMaster;
class AWarsawDirector;
class UWarsawShellMarks;
struct FEnemyPlacementUnit;

/**
 * @brief The fire control of the Citadel battery. Spawned by UWarsawBatteryCrew once a gun stands. It never lets a gun
 * aim outside its reach or near a living pocket yard, and holds all fire for good once the ammo dump is gone.
 */
UCLASS(NotPlaceable, NotBlueprintable)
class RTS_SURVIVAL_API AWarsawBattery : public AEnemyArtilleryBattery
{
	GENERATED_BODY()

public:
	/** @brief Call before BeginPlay (deferred spawn). */
	void SetUp(const AWarsawDirector& Director);

	/** @param bMayFire False: the guns wait for their first salvo, although they have shells. */
	void StepBattery(const TArray<AActor*>& Guns, const TArray<FVector>& LivingYards, bool bHasAmmo, bool bMayFire);
	/** @return True when the Harvest sees a unit of the player where the battery may fire. */
	bool GetHasTarget() const;
	int32 GetGunCount() const { return M_GunCount; }

private:
	/** @brief What is far away gets only the scattered shells of the barrage: a gun's own aim would hit it with the first one. */
	bool GetMayTurretFireAt(const FVector& Target, TWeakObjectPtr<ACPPTurretsMaster> Turret) const;
	bool GetIsInReach(const FVector& Target) const;
	void WatchGuns(const TArray<AActor*>& Guns);
	void WatchTurret(ACPPTurretsMaster& Turret);

	TArray<FVector> M_Yards;
	// Turrets that ask this battery already; the parent only binds turrets nobody of this battery has bound.
	TSet<TWeakObjectPtr<ACPPTurretsMaster>> M_WatchedTurrets;
	int32 M_GunCount = 0;
	float M_RangeCm = 0.f;
	float M_YardRadiusCm = 0.f;
	bool bM_HasAmmo = true;
	bool bM_MayFire = false;
};

/** @brief Puts the guns of the Citadel battery on their places and runs their fire control. Owned by the enemy part. */
UCLASS()
class RTS_SURVIVAL_API UWarsawBatteryCrew : public UObject
{
	GENERATED_BODY()

public:
	void Begin(const AWarsawDirector& Director);
	void Step(const AWarsawDirector& Director);

private:
	void SpawnGuns(const AWarsawDirector& Director, const TArray<FTransform>& Places);
	void OnGunArrived(AActor* Gun);
	void SpawnFireControl(const AWarsawDirector& Director);
	/** @brief Before the first salvo the advisor says where the shells come from. */
	bool StepWarning(const AWarsawDirector& Director);
	void StepMarks(const AWarsawDirector& Director, bool bHasAmmo);
	TArray<AActor*> GetLivingGuns() const;

	UPROPERTY()
	TArray<TWeakObjectPtr<AActor>> M_Guns;

	UPROPERTY()
	TWeakObjectPtr<AWarsawBattery> M_FireControl;

	UPROPERTY()
	TObjectPtr<UWarsawShellMarks> M_Marks = nullptr;

	FWarsawBatteryWarning M_Warning;

	int32 M_GunsComing = 0;
};
