// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "ShieldRailRepairSettings.generated.h"

class UMaterialInterface;
class UNiagaraSystem;
class USoundAttenuation;
class USoundBase;
class UStaticMesh;

/**
 * @brief The repair bay of the HQ of a Shield rail base. First values that the owner has not looked at yet.
 * Project Settings > RTS Shield Rail Repair Bay.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "RTS Shield Rail Repair Bay"))
class RTS_SURVIVAL_API UShieldRailRepairSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UShieldRailRepairSettings();

	/** @return Every asset of the bay, so that it is cooked and loaded before a match. */
	TArray<FSoftObjectPath> GetAssets() const;

	// Health per second in the rings. For comparison: a repair squad does 10, the German crane truck 15.
	UPROPERTY(Config, EditAnywhere, Category = "Repair (unreviewed)", meta = (ClampMin = "1"))
	float RepairPerSecond = 30.f;

	// For a vehicle that is too large for the rings and stands before the bay.
	UPROPERTY(Config, EditAnywhere, Category = "Repair (unreviewed)", meta = (ClampMin = "1"))
	float RepairPerSecondOutside = 20.f;

	// It leaves the rings when it has not got any better for so long.
	UPROPERTY(Config, EditAnywhere, Category = "Repair (unreviewed)", meta = (ClampMin = "2"))
	float PatienceSeconds = 8.f;

	// Vehicles that stop so near to the way in go in by themselves.
	UPROPERTY(Config, EditAnywhere, Category = "Repair (unreviewed)", meta = (ClampMin = "0"))
	float ReachMetres = 16.f;

	// Of its health; with less damage it does not go in by itself.
	UPROPERTY(Config, EditAnywhere, Category = "Repair (unreviewed)", meta = (ClampMin = "0", ClampMax = "1"))
	float SmallestDamage = 0.05f;

	// After another order it does not go in by itself for so long.
	UPROPERTY(Config, EditAnywhere, Category = "Repair (unreviewed)", meta = (ClampMin = "0"))
	float LeaveAloneSeconds = 20.f;

	// How long the wreck of the bay lies there, unless something is built on it.
	UPROPERTY(Config, EditAnywhere, Category = "Wreck (unreviewed)", meta = (ClampMin = "5"))
	float WreckSeconds = 90.f;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> Base;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> Wreck;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> Hoops;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> Cradle;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> Clamp;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> Roller;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> Stand;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> Creeper;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> Beacon;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UNiagaraSystem> Sparks;

	// The glowing point where a torch touches the hull: a ball of 1 m, made small, and a lamp of the kit.
	UPROPERTY(Config, EditAnywhere, Category = "Effects")
	TSoftObjectPtr<UStaticMesh> WeldPoint;

	UPROPERTY(Config, EditAnywhere, Category = "Effects")
	TSoftObjectPtr<UMaterialInterface> WeldGlow;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<USoundBase> WeldSound;

	// While the rings turn.
	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<USoundBase> RollSound;

	// The clamps close or open.
	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<USoundBase> ClampSound;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<USoundAttenuation> Attenuation;
};
