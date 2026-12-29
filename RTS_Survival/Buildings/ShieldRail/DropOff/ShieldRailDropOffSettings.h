// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailCar.h"
#include "ShieldRailDropOffSettings.generated.h"

class UStaticMesh;

/**
 * @brief The drop-off cart and the crane yard of a Shield rail base. First values that the owner has not looked at yet.
 * Project Settings > RTS Shield Rail Drop-off.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "RTS Shield Rail Drop-off"))
class RTS_SURVIVAL_API UShieldRailDropOffSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UShieldRailDropOffSettings();

	/** @return Every asset of the cart and the yard, so that it is cooked and loaded before a match. */
	TArray<FSoftObjectPath> GetAssets() const;

	UPROPERTY(Config, EditAnywhere, Category = "Cart (unreviewed)")
	FShieldRailCarDesign CartCar;

	UPROPERTY(Config, EditAnywhere, Category = "Cart (unreviewed)", meta = (ClampMin = "0"))
	int32 CartRadixite = 100;

	UPROPERTY(Config, EditAnywhere, Category = "Cart (unreviewed)", meta = (ClampMin = "0"))
	int32 CartMetal = 250;

	UPROPERTY(Config, EditAnywhere, Category = "Cart (unreviewed)", meta = (ClampMin = "0"))
	int32 LargestCartCount = 2;

	// What fits in one bin: the full hold of a T-34 Breaker.
	UPROPERTY(Config, EditAnywhere, Category = "Cart (unreviewed)", meta = (ClampMin = "1"))
	int32 RadixiteLoad = 900;

	UPROPERTY(Config, EditAnywhere, Category = "Cart (unreviewed)", meta = (ClampMin = "1"))
	int32 MetalLoad = 450;

	// A cart with one load leaves after this long when no harvester is on its way to it.
	UPROPERTY(Config, EditAnywhere, Category = "Cart (unreviewed)", meta = (ClampMin = "0"))
	float LongestWaitSeconds = 20.f;

	// In the hall of the HQ.
	UPROPERTY(Config, EditAnywhere, Category = "Cart (unreviewed)", meta = (ClampMin = "0.5"))
	float EmptySecondsAtHQ = 4.f;

	// Each of the four bays; together one full cart.
	UPROPERTY(Config, EditAnywhere, Category = "Crane yard (unreviewed)", meta = (ClampMin = "1"))
	int32 BayCapacity = 450;

	// How many bites empty the hold of a harvester.
	UPROPERTY(Config, EditAnywhere, Category = "Crane yard (unreviewed)", meta = (ClampMin = "1"))
	int32 HarvesterBites = 2;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> CartPortal;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> CartBeam;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> CartWeight;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> CartRadixitePile;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> CartMetalPile;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> GrabLoad;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> LampRadixite;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> LampMetal;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> YardPortal;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> YardGirder;

	// For a yard beside the loop, whose track lies outside its plate.
	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> YardGirderLong;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> YardCrabBig;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> YardCrabSmall;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> YardClamHead;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> YardClamShell;

	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UStaticMesh> YardPile;
};
