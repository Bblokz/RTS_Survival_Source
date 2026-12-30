// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "ShieldRailRoundhouseYard.h"

#include "ShieldRailTrainSettings.generated.h"

class ACPPTurretsMaster;
class AShieldRailTrain;
class UNiagaraSystem;
class UMaterialInterface;
class UStaticMesh;

/** @brief A kind of wagon: how it looks, what it carries and what it costs. */
USTRUCT(BlueprintType)
struct FShieldRailWagonDesign
{
	GENERATED_BODY()

	UPROPERTY(Config, EditAnywhere, Category = "Wagon")
	TSoftObjectPtr<UStaticMesh> Hull;

	UPROPERTY(Config, EditAnywhere, Category = "Wagon")
	TSoftObjectPtr<UStaticMesh> BurntHull;

	// Turrets that are in the game already, with their own weapons.
	UPROPERTY(Config, EditAnywhere, Category = "Wagon")
	TSoftClassPtr<ACPPTurretsMaster> Turret;

	// Goes on the turrets of the train only, which keep their own look on tanks; empty leaves them as they are.
	UPROPERTY(Config, EditAnywhere, Category = "Wagon")
	TSoftObjectPtr<UMaterialInterface> TurretPaint;

	// For a gun whose stand is part of its own vehicle and hidden in its Blueprint; without it the gun floats above the roof.
	UPROPERTY(Config, EditAnywhere, Category = "Wagon")
	bool bShowGunStand = false;

	// One turret on each, in the axes of the hull.
	UPROPERTY(Config, EditAnywhere, Category = "Wagon")
	TArray<FVector> Mounts;

	UPROPERTY(Config, EditAnywhere, Category = "Wagon", meta = (ClampMin = "1"))
	float Health = 1500.f;

	UPROPERTY(Config, EditAnywhere, Category = "Wagon", meta = (ClampMin = "0"))
	int32 Radixite = 120;

	UPROPERTY(Config, EditAnywhere, Category = "Wagon", meta = (ClampMin = "0"))
	int32 Metal = 250;

	UPROPERTY(Config, EditAnywhere, Category = "Wagon", meta = (ClampMin = "1"))
	float BuildSeconds = 25.f;
};

/**
 * @brief The armoured train of a Shield rail base and its roundhouse. First values that the owner has not looked at yet.
 * Project Settings > RTS Shield Rail Train.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "RTS Shield Rail Train"))
class RTS_SURVIVAL_API UShieldRailTrainSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UShieldRailTrainSettings();

	/** @return Every asset of the train and the roundhouse, so that it is cooked and loaded before a match. */
	TArray<FSoftObjectPath> GetAssets() const;
	const FShieldRailWagonDesign& GetDesign(EShieldRailWagonKind Kind) const;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftClassPtr<AShieldRailTrain> TrainClass;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> Bogie;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> Table;

	// The edge of the pit under the turntable.
	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> Rim;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> DoorPanel;

	// On a wagon that burnt out.
	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UNiagaraSystem> WagonSmoke;

	UPROPERTY(Config, EditAnywhere, Category = "Wagons (unreviewed)")
	FShieldRailWagonDesign Motor;

	UPROPERTY(Config, EditAnywhere, Category = "Wagons (unreviewed)")
	FShieldRailWagonDesign Rocket;

	UPROPERTY(Config, EditAnywhere, Category = "Wagons (unreviewed)")
	FShieldRailWagonDesign Flak;

	UPROPERTY(Config, EditAnywhere, Category = "Wagons (unreviewed)")
	FShieldRailWagonDesign Troop;

	// Of the price of a new one.
	UPROPERTY(Config, EditAnywhere, Category = "Wagons (unreviewed)", meta = (ClampMin = "0", ClampMax = "1"))
	float BurntWagonPriceShare = 0.5f;

	// It goes home by itself below this health.
	UPROPERTY(Config, EditAnywhere, Category = "Train (unreviewed)", meta = (ClampMin = "0", ClampMax = "1"))
	float GoesHomeAtHealth = 0.35f;

	UPROPERTY(Config, EditAnywhere, Category = "Train (unreviewed)", meta = (ClampMin = "0"))
	float WreckSeconds = 20.f;

	// In the roundhouse, one wagon after the other.
	UPROPERTY(Config, EditAnywhere, Category = "Repair (unreviewed)", meta = (ClampMin = "1"))
	float RepairSecondsPerWagon = 30.f;

	UPROPERTY(Config, EditAnywhere, Category = "Repair (unreviewed)", meta = (ClampMin = "0"))
	int32 RepairMetalPerWagon = 60;

	UPROPERTY(Config, EditAnywhere, Category = "Roundhouse (unreviewed)", meta = (ClampMin = "5"))
	float TableDegreesPerSecond = 45.f;

	UPROPERTY(Config, EditAnywhere, Category = "Roundhouse (unreviewed)", meta = (ClampMin = "50"))
	float CouplingSpeed = 350.f;

	UPROPERTY(Config, EditAnywhere, Category = "Roundhouse (unreviewed)", meta = (ClampMin = "0.2"))
	float DoorSeconds = 1.6f;
};
