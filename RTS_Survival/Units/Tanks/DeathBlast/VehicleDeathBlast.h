// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

#include "VehicleDeathBlast.generated.h"

class ASquadUnit;
class ATankMaster;
class UNiagaraSystem;

DECLARE_LOG_CATEGORY_EXTERN(LogRTSDeathBlast, Log, All);

/** A vehicle that carries something explosive (the SU-122 "Seyatel" and its Radixite tanks) dies harder. */
USTRUCT(BlueprintType)
struct FVehicleDeathBlastVariant
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Death Blast", meta = (ClampMin = "0"))
	float ReachMultiplier = 1.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Death Blast", meta = (ClampMin = "0"))
	float DamageMultiplier = 1.f;

	// Spawned at the hull on top of the death Blueprint's own explosion.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Death Blast")
	TObjectPtr<UNiagaraSystem> ExtraExplosion = nullptr;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Death Blast", meta = (ClampMin = "0"))
	float ExtraExplosionScale = 1.f;
};

/** Reach and damage of one vehicle's death blast, worked out from its size. */
struct FVehicleDeathBlastParams
{
	// Mean hull footprint in cm the parameters were made from.
	float VehicleSizeCm = 0.f;
	// How far beyond the hull's edge soldiers are hit.
	float ReachCm = 0.f;
	// Damage at the hull's edge; it falls off to zero at the reach.
	float HullEdgeDamage = 0.f;
};

/** What one death blast did; tests read it. */
struct FVehicleDeathBlastResult
{
	FVehicleDeathBlastParams Params;
	int32 SoldiersHit = 0;
	int32 SoldiersKilled = 0;
	int32 SoldiersKnockedDown = 0;
	float TotalDamage = 0.f;
};

/**
 * @brief A destroyed vehicle's explosion against the infantry around it: soldiers within reach of the hull take a
 * little damage, falling off with distance, and the survivors are knocked over (UBehSquadKnockedDown). Bigger vehicles
 * reach further and hit harder (UVehicleDeathBlastSettings). Only soldiers are touched: other vehicles, wrecks and
 * walls are left to the vehicle's own Blueprint explosion. See Docs/Units/Vehicles/VehicleDeathBlast.md.
 */
struct FVehicleDeathBlast
{
	/**
	 * @brief Works out the blast's reach and damage for a vehicle of this size.
	 * @param VehicleSizeCm Mean hull footprint (length + width) / 2 in cm.
	 * @param bExplosiveDeath True for an ammunition cook-off or a fuel explosion, which blast harder.
	 */
	static FVehicleDeathBlastParams MakeParams(float VehicleSizeCm, bool bExplosiveDeath);

	/**
	 * @brief Blasts the soldiers around a vehicle that just died. Call it before the death Blueprint, which may destroy
	 * the vehicle at once.
	 * @param Vehicle The vehicle that died; still valid, its owner and hull are read from it.
	 * @param bExplosiveDeath True for an ammunition cook-off or a fuel explosion.
	 * @return What the blast did.
	 */
	static FVehicleDeathBlastResult Explode(ATankMaster& Vehicle, bool bExplosiveDeath);

	/**
	 * @brief The vehicle's hull outline, flat on the ground in its yaw-only frame.
	 * @param Vehicle The vehicle.
	 * @param OutYawFrame Actor location with only its yaw.
	 * @return The hull's box in that frame.
	 */
	static FBox GetHullFootprint(const ATankMaster& Vehicle, FTransform& OutYawFrame);

	/** @return Ground distance from a point to the edge of a footprint; zero inside it. */
	static float GetDistanceOutsideFootprint(const FBox& Footprint, const FTransform& YawFrame, const FVector& Point);
};
