// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"

#include "FieldTrenchShellProtectionSettings.generated.h"

/**
 * @brief How well a trench protects against shells (Project Settings > Game > Field Trench Shell Protection). Read by
 * FTrenchBlastShield (walls against splash) and AProjectile (earth bank); the C++ defaults are the shipped values.
 */
UCLASS(Config=Game, DefaultConfig, meta=(DisplayName="Field Trench Shell Protection"))
class UFieldTrenchShellProtectionSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	static const UFieldTrenchShellProtectionSettings* Get()
	{
		return GetDefault<UFieldTrenchShellProtectionSettings>();
	}

	// A soldier on a trench spot takes less shell splash when the trench wall is between him and the burst.
	UPROPERTY(Config, EditAnywhere, Category="Walls")
	bool bWallsShieldFromSplash = true;

	// Share of the splash a shielded soldier takes while he is ducked in the trench.
	UPROPERTY(Config, EditAnywhere, Category="Walls", meta=(ClampMin="0", ClampMax="1"))
	float DuckedSplashDamageMlt = 0.25f;

	// Share of the splash a shielded soldier takes while he stands up to fire.
	UPROPERTY(Config, EditAnywhere, Category="Walls", meta=(ClampMin="0", ClampMax="1"))
	float StandingSplashDamageMlt = 0.5f;

	// Shells burst on the earth heaped against a trench; off, they fly through it to the bags behind, as before.
	UPROPERTY(Config, EditAnywhere, Category="Earth Bank")
	bool bEarthBankStopsShells = true;

	// Smaller rounds pass the bank and hit the bags behind it. 45 mm is the smallest shell with splash.
	UPROPERTY(Config, EditAnywhere, Category="Earth Bank", meta=(ClampMin="1", Units="Millimeters"))
	int32 MinCalibreStoppedByBankMm = 45;
};
