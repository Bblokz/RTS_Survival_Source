// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"

#include "HEShellKnockdownSettings.generated.h"

/**
 * @brief High explosive shells of 75 mm and up knock over the soldiers around their impact (Project Settings > Game >
 * HE Shell Knockdown). Read by FHEShellKnockdown; the C++ defaults are the shipped values, so no ini edit is needed.
 * The knockdown radius grows linearly with the calibre from the smallest to the largest calibre and stays at the
 * largest radius above it. The shell's own splash still does the damage: this only throws soldiers flat.
 * For comparison, HE splash reaches 3 cm per mm of calibre (225 cm at 75 mm, 450 cm at 150 mm; artillery x1.5).
 */
UCLASS(Config=Game, DefaultConfig, meta=(DisplayName="HE Shell Knockdown"))
class RTS_SURVIVAL_API UHEShellKnockdownSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	static const UHEShellKnockdownSettings* Get() { return GetDefault<UHEShellKnockdownSettings>(); }

	UPROPERTY(Config, EditAnywhere, Category="General")
	bool bEnabled = true;

	// HE shells below this calibre knock nobody over.
	UPROPERTY(Config, EditAnywhere, Category="Calibre", meta=(ClampMin="1", Units="Millimeters"))
	int32 MinCalibreMm = 75;

	// From this calibre on the knockdown radius is at its largest; the Sturmtiger's 380 mm is the largest gun.
	UPROPERTY(Config, EditAnywhere, Category="Calibre", meta=(ClampMin="1", Units="Millimeters"))
	int32 MaxCalibreMm = 380;

	// Knockdown radius around the impact at the smallest calibre.
	UPROPERTY(Config, EditAnywhere, Category="Radius", meta=(ClampMin="0", Units="Centimeters"))
	float MinCalibreRadiusCm = 200.f;

	// Knockdown radius around the impact at the largest calibre.
	UPROPERTY(Config, EditAnywhere, Category="Radius", meta=(ClampMin="0", Units="Centimeters"))
	float MaxCalibreRadiusCm = 900.f;

	// Soldiers further above or below the impact (a roof, a cellar, a shell bursting in the air) are not knocked over.
	UPROPERTY(Config, EditAnywhere, Category="Radius", meta=(ClampMin="0", Units="Centimeters"))
	float MaxHeightDifferenceCm = 300.f;

	// Soldiers of every player are knocked over, the shooter's side too; off (default) only those hostile to the
	// shooter, matching the shell's splash damage.
	UPROPERTY(Config, EditAnywhere, Category="General")
	bool bHitsFriendlyInfantry = false;

	/**
	 * @param CalibreMm The shell's calibre in mm.
	 * @return Knockdown radius in cm; 0 below the smallest calibre.
	 */
	float GetRadiusForCalibre(const int32 CalibreMm) const
	{
		if (CalibreMm < MinCalibreMm)
		{
			return 0.f;
		}
		const float Range = static_cast<float>(FMath::Max(MaxCalibreMm - MinCalibreMm, 1));
		const float Alpha = FMath::Clamp(static_cast<float>(CalibreMm - MinCalibreMm) / Range, 0.f, 1.f);
		return FMath::Lerp(MinCalibreRadiusCm, MaxCalibreRadiusCm, Alpha);
	}
};
