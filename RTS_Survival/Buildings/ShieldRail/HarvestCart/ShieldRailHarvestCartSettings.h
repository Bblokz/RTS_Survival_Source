// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailCar.h"
#include "ShieldRailHarvestCartSettings.generated.h"

class UMaterialInterface;
class UStaticMesh;

/**
 * @brief The bucket wheel cart of a Shield rail base, which digs radixite beside the track. First values that the owner has not
 * looked at yet. Project Settings > RTS Shield Rail Harvest Cart.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "RTS Shield Rail Harvest Cart"))
class RTS_SURVIVAL_API UShieldRailHarvestCartSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UShieldRailHarvestCartSettings();

	/** @return Every asset of the cart, so that it is cooked and loaded before a match. */
	TArray<FSoftObjectPath> GetAssets() const;

	UPROPERTY(Config, EditAnywhere, Category = "Cart (unreviewed)")
	FShieldRailCarDesign Car;

	UPROPERTY(Config, EditAnywhere, Category = "Cart (unreviewed)", meta = (ClampMin = "0"))
	int32 PriceRadixite = 200;

	UPROPERTY(Config, EditAnywhere, Category = "Cart (unreviewed)", meta = (ClampMin = "0"))
	int32 PriceMetal = 150;

	UPROPERTY(Config, EditAnywhere, Category = "Cart (unreviewed)", meta = (ClampMin = "0"))
	int32 LargestCartCount = 2;

	// What fits in the hopper: two full holds of a T-34 Breaker. A cart with its track has to earn more than harvesters of the same
	// price; -WheelIncomePart measures it.
	UPROPERTY(Config, EditAnywhere, Category = "Cart (unreviewed)", meta = (ClampMin = "2"))
	int32 HopperLoad = 1800;

	// While the wheel turns in the ore. A T-34 Breaker cuts 30 to 45 per second.
	UPROPERTY(Config, EditAnywhere, Category = "Cart (unreviewed)", meta = (ClampMin = "0.1"))
	float DigPerSecond = 120.f;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> House;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> BoomRoot;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> BoomMid;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> BoomTip;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> Wheel;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> Belt;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> Stay;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> JackBeam;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> JackFoot;

	// In the hopper; the one of the drop-off cart.
	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> Pile;

	// On the belt and in the buckets.
	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> Lump;

	// The decal that marks where the cart can dig while track is laid. Colours and widths are its parameters.
	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UMaterialInterface> ReachMaterial;
};
