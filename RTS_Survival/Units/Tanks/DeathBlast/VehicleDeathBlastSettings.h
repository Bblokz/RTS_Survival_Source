// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"

#include "VehicleDeathBlastSettings.generated.h"

/**
 * @brief The blast of a destroyed vehicle against the infantry around it (Project Settings > Game > Vehicle Death
 * Blast). Read by FVehicleDeathBlast; the C++ defaults are the shipped values, so no ini edit is needed.
 * A vehicle's size is the mean of its hull footprint's length and width; between the small and the large size the
 * reach and the damage are interpolated. Reach and damage are measured from the hull's edge, not its centre.
 */
UCLASS(Config=Game, DefaultConfig, meta=(DisplayName="Vehicle Death Blast"))
class RTS_SURVIVAL_API UVehicleDeathBlastSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	static const UVehicleDeathBlastSettings* Get() { return GetDefault<UVehicleDeathBlastSettings>(); }

	UPROPERTY(Config, EditAnywhere, Category="General")
	bool bEnabled = true;

	// Soldiers of every player are hit, the vehicle's own side too; off hits only those hostile to its owner.
	UPROPERTY(Config, EditAnywhere, Category="General")
	bool bHitsFriendlyInfantry = true;

	// Mean hull footprint (length + width) / 2 in cm of the smallest vehicles; the Kubelwagen measures 273.
	UPROPERTY(Config, EditAnywhere, Category="Size", meta=(ClampMin="50", Units="Centimeters"))
	float SmallVehicleSizeCm = 270.f;

	// Mean hull footprint in cm from which on a vehicle counts as the largest; the Maus measures 480 (607 x 353).
	UPROPERTY(Config, EditAnywhere, Category="Size", meta=(ClampMin="50", Units="Centimeters"))
	float LargeVehicleSizeCm = 480.f;

	// How far beyond the hull's edge the blast knocks soldiers over and damages them, for the smallest vehicle.
	UPROPERTY(Config, EditAnywhere, Category="Reach", meta=(ClampMin="0", Units="Centimeters"))
	float SmallVehicleReachCm = 300.f;

	// The same for the largest vehicle.
	UPROPERTY(Config, EditAnywhere, Category="Reach", meta=(ClampMin="0", Units="Centimeters"))
	float LargeVehicleReachCm = 900.f;

	// Damage at the hull's edge for the smallest vehicle; basic infantry has 160 health.
	UPROPERTY(Config, EditAnywhere, Category="Damage", meta=(ClampMin="0"))
	float SmallVehicleDamage = 15.f;

	// Damage at the hull's edge for the largest vehicle.
	UPROPERTY(Config, EditAnywhere, Category="Damage", meta=(ClampMin="0"))
	float LargeVehicleDamage = 50.f;

	// 1 = damage falls off linearly to zero at the reach; higher keeps it near the hull.
	UPROPERTY(Config, EditAnywhere, Category="Damage", meta=(ClampMin="0.1"))
	float DamageFalloffExponent = 1.f;

	// Ammunition cook-offs and fuel explosions reach this much further and hit this much harder.
	UPROPERTY(Config, EditAnywhere, Category="Damage", meta=(ClampMin="1"))
	float ExplosiveDeathMultiplier = 1.25f;

	// Soldiers further above or below the vehicle (a roof, a cellar, a bridge) are out of the blast.
	UPROPERTY(Config, EditAnywhere, Category="Reach", meta=(ClampMin="0", Units="Centimeters"))
	float MaxHeightDifferenceCm = 400.f;

	// Off: the blast only damages; nobody is knocked over.
	UPROPERTY(Config, EditAnywhere, Category="Knock down")
	bool bKnockDownSoldiers = true;

	/**
	 * @return Linear 0-1 position of a vehicle between the small and the large size.
	 * @param VehicleSizeCm Mean hull footprint in cm.
	 */
	float GetSizeAlpha(const float VehicleSizeCm) const
	{
		const float Range = FMath::Max(LargeVehicleSizeCm - SmallVehicleSizeCm, 1.f);
		return FMath::Clamp((VehicleSizeCm - SmallVehicleSizeCm) / Range, 0.f, 1.f);
	}
};
