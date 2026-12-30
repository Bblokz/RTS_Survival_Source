// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"
#include "ShieldRailSupplyTrainSettings.generated.h"

class USoundBase;
class UStaticMesh;

/** @brief One wagon of the supply train, with its goods and without them. */
USTRUCT(BlueprintType)
struct FShieldRailSupplyWagonDesign
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Wagon")
	TSoftObjectPtr<UStaticMesh> Full;

	UPROPERTY(EditAnywhere, Category = "Wagon")
	TSoftObjectPtr<UStaticMesh> Empty;
};

/**
 * @brief The train that brings goods from outside the map to the research centre of a Shield rail base. First values that the
 * owner has not looked at yet. Project Settings > RTS Shield Supply Train.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "RTS Shield Supply Train"))
class RTS_SURVIVAL_API UShieldRailSupplyTrainSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UShieldRailSupplyTrainSettings();

	/** @return Every asset of the train, so that it is cooked and loaded before a match. */
	TArray<FSoftObjectPath> GetAssets() const;

	// What one train brings.
	UPROPERTY(Config, EditAnywhere, Category = "Delivery (unreviewed)")
	TMap<ERTSResourceType, int32> Goods;

	// Out of sight between two trains, as with the German shuttle.
	UPROPERTY(Config, EditAnywhere, Category = "Delivery (unreviewed)", meta = (ClampMin = "0"))
	float WaitSeconds = 10.f;

	// As long as the loop of the building's crane.
	UPROPERTY(Config, EditAnywhere, Category = "Delivery (unreviewed)", meta = (ClampMin = "1"))
	float UnloadSeconds = 12.f;

	// Centimetres per second.
	UPROPERTY(Config, EditAnywhere, Category = "Delivery (unreviewed)", meta = (ClampMin = "100"))
	float TopSpeed = 700.f;

	// The track is hidden in here where it comes from outside the map.
	UPROPERTY(Config, EditAnywhere, Category = "Look")
	TSoftObjectPtr<UStaticMesh> Tunnel;

	UPROPERTY(Config, EditAnywhere, Category = "Look")
	TSoftObjectPtr<UStaticMesh> Loco;

	UPROPERTY(Config, EditAnywhere, Category = "Look")
	TSoftObjectPtr<UStaticMesh> Bogie;

	UPROPERTY(Config, EditAnywhere, Category = "Look")
	TArray<FShieldRailSupplyWagonDesign> Wagons;

	UPROPERTY(Config, EditAnywhere, Category = "Sound (unreviewed)")
	TSoftObjectPtr<USoundBase> DriveSound;

	UPROPERTY(Config, EditAnywhere, Category = "Sound (unreviewed)")
	TSoftObjectPtr<USoundBase> Horn;

	UPROPERTY(Config, EditAnywhere, Category = "Sound (unreviewed)", meta = (ClampMin = "0"))
	float DriveVolume = 0.6f;

	UPROPERTY(Config, EditAnywhere, Category = "Sound (unreviewed)", meta = (ClampMin = "0"))
	float HornVolume = 0.6f;
};
